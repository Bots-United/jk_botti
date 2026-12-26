//
// JK_Botti - be more human!
//
// bot_camp.cpp
//
// Sniping from places with a long view and waiting for enemies near strong weapons.
//

#include <string.h>
#include <math.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "waypoint.h"
#include "bot_weapons.h"
#include "bot_skill.h"
#include "bot_trace.h"
#include "bot_camp.h"

extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int num_waypoints;
extern bot_skill_settings_t skill_settings[5];
extern bot_weapon_t weapon_defs[MAX_WEAPONS];
extern bot_weapon_select_t weapon_select[NUM_OF_WEAPON_SELECTS];
extern bot_t bots[32];

#define MAX_SNIPE_SPOTS        32
#define SNIPE_SPOT_SEPARATION  300.0f
#define SNIPE_MIN_VIEW         800.0f   // nearer places do not make a spot better for sniping
#define SNIPE_MAX_VIEW         4000.0f
#define SNIPE_MIN_SCORE        0.04f
#define VIEW_SAMPLES           96
#define VIEW_SECTORS           8

#define CAMP_MIN_DISTANCE      150.0f   // from the weapon
#define CAMP_MAX_DISTANCE      700.0f
#define CAMP_PLACE_TRIES       64
#define CAMP_MAX_ROUTE         2000.0f   // enemies are met on a longer way
#define CAMP_MAX_MOVED         100.0f   // pushed away from the spot
#define CAMP_LOOK_TRIES        10
#define CAMP_MAX_HEIGHT        60.0f    // from the spot, bot is on another level or fell over an edge
#define CAMP_ARRIVE_TIME       2.5f
#define CAMP_ARRIVE_DISTANCE   24.0f

#define DUCKED_VIEW_HEIGHT     -6.0f    // from origin of standing player, 18 lower + 12 view offset

typedef struct
{
   int waypoint;
   float score;
} snipe_spot_t;

static snipe_spot_t snipe_spots[MAX_SNIPE_SPOTS];  // best first
static int num_snipe_spots = 0;
static byte waypoint_exposure[MAX_WAYPOINTS];      // how many of the sampled places see the waypoint
static int camp_next_waypoint = 0;


void CampSpotsReset(void)
{
   num_snipe_spots = 0;
   camp_next_waypoint = 0;
}


static qboolean CampWaypointIsUsable(int index)
{
   return !(waypoints[index].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_LADDER | W_FL_LIFT_START | W_FL_LIFT_END | W_FL_TELEPORT)) &&
      POINT_CONTENTS(waypoints[index].origin) == CONTENTS_EMPTY;
}


static qboolean CampSees(const Vector &v_eyes, const Vector &v_target, edict_t *pSkip)
{
   TraceResult tr;

   UTIL_TraceLine(v_eyes, v_target, ignore_monsters, pSkip, &tr);

   return tr.flFraction > 0.999999f;
}


static void CampAddSnipeSpot(int waypoint, float score)
{
   // only the best spot in the same area
   for (int i = 0; i < num_snipe_spots; i++)
   {
      if ((waypoints[snipe_spots[i].waypoint].origin - waypoints[waypoint].origin).Length() > SNIPE_SPOT_SEPARATION)
         continue;

      if (snipe_spots[i].score >= score)
         return;

      num_snipe_spots--;
      memmove(&snipe_spots[i], &snipe_spots[i + 1], (num_snipe_spots - i) * sizeof(snipe_spots[0]));
      i--;
   }

   int place = num_snipe_spots;
   while (place > 0 && snipe_spots[place - 1].score < score)
      place--;

   if (place >= MAX_SNIPE_SPOTS)
      return;

   if (num_snipe_spots < MAX_SNIPE_SPOTS)
      num_snipe_spots++;

   memmove(&snipe_spots[place + 1], &snipe_spots[place], (num_snipe_spots - place - 1) * sizeof(snipe_spots[0]));
   snipe_spots[place].waypoint = waypoint;
   snipe_spots[place].score = score;
}


// Good spot has a long view to one direction and is not seen from other directions.
static void CampRateWaypoint(int index)
{
   float view[VIEW_SECTORS];
   float total = 0;
   int samples = 0;
   Vector v_eyes = waypoints[index].origin + Vector(0, 0, DUCKED_VIEW_HEIGHT);
   int step = num_waypoints / VIEW_SAMPLES + 1;

   memset(view, 0, sizeof(view));
   waypoint_exposure[index] = 0;

   for (int i = index % step; i < num_waypoints; i += step)
   {
      if (i == index || (waypoints[i].flags & (W_FL_DELETED | W_FL_AIMING)))
         continue;

      samples++;

      Vector v_view = waypoints[i].origin - v_eyes;
      float distance = v_view.Length();

      if (distance > SNIPE_MAX_VIEW || !CampSees(v_eyes, waypoints[i].origin, NULL))
         continue;

      waypoint_exposure[index]++;

      if (distance > SNIPE_MIN_VIEW)
      {
         int sector = (int)((UTIL_VecToAngles(v_view).y + 360.0f) * (VIEW_SECTORS / 360.0f)) % VIEW_SECTORS;

         view[sector] += distance / 1000.0f;
         total += distance / 1000.0f;
      }
   }

   float best = 0;
   for (int i = 0; i < VIEW_SECTORS; i++)
   {
      float sum = view[i] + view[(i + 1) % VIEW_SECTORS];
      if (sum > best)
         best = sum;
   }

   if (samples == 0)
      return;

   float score = (best - 0.5f * (total - best)) / samples;

   if (score >= SNIPE_MIN_SCORE)
      CampAddSnipeSpot(index, score);
}


void CampSpotsThink(double end_time)
{
   while (camp_next_waypoint < num_waypoints && UTIL_GetSecs() < end_time)
   {
      if (CampWaypointIsUsable(camp_next_waypoint))
         CampRateWaypoint(camp_next_waypoint);

      camp_next_waypoint++;
   }
}


// Bot starts sniping with at least one spare clip and stops when there is no ammo left for reloading.
static qboolean BotHasSniperAmmo(const bot_t &pBot, const bot_weapon_select_t &select)
{
   int index = weapon_defs[select.iId].iAmmo1;
   int ammo = (index >= 0 && index < MAX_AMMO_SLOTS) ? pBot.m_rgAmmo[index] : 0;

   return ammo >= (BotIsCamping(pBot) ? 1 : MAX(select.low_ammo_primary, 1));
}


// Sniper rifle or crossbow with enough ammo, as index of weapon_select[]
static int BotFindSniperWeapon(bot_t &pBot)
{
   for (int i = 0; weapon_select[i].iId; i++)
   {
      const bot_weapon_select_t &select = weapon_select[i];

      if ((select.type & WEAPON_FIRE_ZOOM) == WEAPON_FIRE_ZOOM && !select.avoid_this_gun &&
          IsValidWeaponChoose(pBot, select) && BotIsCarryingWeapon(pBot, select.iId) &&
          BotSkilledEnoughForPrimaryAttack(pBot, select) && BotHasSniperAmmo(pBot, select))
         return i;
   }

   return -1;
}


int BotSnipingWeaponIndex(bot_t &pBot)
{
   return pBot.camp_type == WPT_GOAL_SNIPE ? BotFindSniperWeapon(pBot) : -1;
}


static qboolean BotCampSpotIsFree(const bot_t &pBot, int waypoint)
{
   for (int i = 0; i < 32; i++)
   {
      const bot_t &other = bots[i];

      if (&other == &pBot || !other.is_used)
         continue;

      if ((BotIsCamping(other) && other.camp_waypoint == waypoint) ||
          ((other.wpt_goal_type == WPT_GOAL_SNIPE || other.wpt_goal_type == WPT_GOAL_CAMP) && other.waypoint_goal == waypoint))
         return FALSE;
   }

   return waypoint != pBot.camp_waypoint;  // not the same place again
}


// Skilled bot compares more places.
static int BotCampChoices(const bot_t &pBot)
{
   return 5 - pBot.bot_skill;
}


static int BotFindSnipeSpot(bot_t &pBot)
{
   int spots[MAX_SNIPE_SPOTS];
   int count = 0;
   int best = -1;
   float best_rating = 0;

   for (int i = 0; i < num_snipe_spots; i++)
      if (CampWaypointIsUsable(snipe_spots[i].waypoint) &&
          WaypointDistanceFromTo(pBot.curr_waypoint_index, snipe_spots[i].waypoint) <= CAMP_MAX_ROUTE &&
          BotCampSpotIsFree(pBot, snipe_spots[i].waypoint))
         spots[count++] = i;

   for (int i = BotCampChoices(pBot); i > 0 && count > 0; i--)
   {
      const snipe_spot_t &spot = snipe_spots[spots[RANDOM_LONG2(0, count - 1)]];
      float rating = spot.score / (500.0f + WaypointDistanceFromTo(pBot.curr_waypoint_index, spot.waypoint));

      if (rating > best_rating)
      {
         best = spot.waypoint;
         best_rating = rating;
      }
   }

   return best;
}


// Place that sees a strong weapon but is seen from as few directions as possible
static int BotFindCampSpot(bot_t &pBot)
{
   int weapon = WaypointFindRandomGoal(pBot.pEdict, W_FL_WEAPON, W_IFL_GAUSS | W_IFL_EGON, NULL);
   int best = -1;
   int choices = BotCampChoices(pBot);

   if (weapon == -1)
      return -1;

   for (int i = 0; i < CAMP_PLACE_TRIES && choices > 0; i++)
   {
      int index = RANDOM_LONG2(0, num_waypoints - 1);
      float distance = (waypoints[index].origin - waypoints[weapon].origin).Length();

      if (distance < CAMP_MIN_DISTANCE || distance > CAMP_MAX_DISTANCE || !CampWaypointIsUsable(index) ||
          WaypointDistanceFromTo(pBot.curr_waypoint_index, index) > CAMP_MAX_ROUTE || !BotCampSpotIsFree(pBot, index) ||
          !CampSees(waypoints[index].origin + Vector(0, 0, DUCKED_VIEW_HEIGHT), waypoints[weapon].origin, NULL))
         continue;

      if (best == -1 || waypoint_exposure[index] < waypoint_exposure[best])
         best = index;
      choices--;
   }

   if (best != -1)
      pBot.v_camp_watch = waypoints[weapon].origin;

   return best;
}


// Skilled bot leaves early enough. Weak bot does not look for enemies, no use to stay.
static qboolean BotIsTooWeakToCamp(const bot_t &pBot)
{
   return pBot.b_low_health || pBot.pEdict->v.health <= 60.0f - 10.0f * pBot.bot_skill;
}


qboolean BotFindCampGoal(bot_t &pBot)
{
   const bot_skill_settings_t &skill = skill_settings[pBot.bot_skill];

   if (pBot.f_next_camp_time > gpGlobals->time || camp_next_waypoint < num_waypoints || pBot.curr_waypoint_index == -1 ||
       pBot.b_in_water || BotIsTooWeakToCamp(pBot))
      return FALSE;

   int type = WPT_GOAL_NONE;
   int index = -1;

   if (BotFindSniperWeapon(pBot) != -1)
   {
      if (RANDOM_LONG2(1, 100) <= skill.snipe_frequency)
      {
         type = WPT_GOAL_SNIPE;
         index = BotFindSnipeSpot(pBot);
      }
   }
   else if (pBot.b_camper && pBot.b_has_enough_ammo_for_good_weapon && !pBot.b_only_has_weak_weapons &&
            RANDOM_LONG2(1, 100) <= skill.camp_frequency)
   {
      type = WPT_GOAL_CAMP;
      index = BotFindCampSpot(pBot);
   }

   if (index == -1)
      return FALSE;

   pBot.wpt_goal_type = type;
   pBot.waypoint_goal = index;
   pBot.pTrackSoundEdict = NULL;
   pBot.f_track_sound_time = -1;

   BotTrace(pBot, "goal set: %s wpt=%d", BotTraceGoalTypeName(type), index);

   return TRUE;
}


void BotStartCamping(bot_t &pBot)
{
   const bot_skill_settings_t &skill = skill_settings[pBot.bot_skill];
   float max_time = (pBot.wpt_goal_type == WPT_GOAL_SNIPE) ? skill.snipe_time : skill.camp_time;

   pBot.camp_type = pBot.wpt_goal_type;
   pBot.camp_waypoint = pBot.waypoint_goal;
   pBot.f_camp_end = gpGlobals->time + RANDOM_FLOAT2(0.5f, 1.0f) * max_time;
   pBot.f_camp_look_time = 0;
   pBot.b_camp_in_place = FALSE;
   pBot.f_camp_arrive_time = gpGlobals->time + CAMP_ARRIVE_TIME;
}


void BotStopCamping(bot_t &pBot, const char *reason)
{
   BotTrace(pBot, "camping: %s wpt=%d", reason, pBot.camp_waypoint);

   pBot.camp_type = WPT_GOAL_NONE;
   pBot.f_next_camp_time = gpGlobals->time + RANDOM_FLOAT2(15.0f, 45.0f);
   pBot.f_waypoint_time = gpGlobals->time;
   pBot.f_waypoint_goal_time = 0;
}


static const char *BotReasonToStopCamping(bot_t &pBot, qboolean did_shoot)
{
   edict_t *pEdict = pBot.pEdict;
   qboolean sniping = pBot.camp_type == WPT_GOAL_SNIPE;

   // waypoints can be changed with commands
   if (pBot.camp_waypoint >= num_waypoints || (waypoints[pBot.camp_waypoint].flags & W_FL_DELETED))
      return "no waypoint";

   if (pBot.f_camp_end <= gpGlobals->time)
      return "time";

   if (BotIsTooWeakToCamp(pBot))
      return "health";

   if (sniping && BotFindSniperWeapon(pBot) == -1)
      return "ammo";

   if (pBot.pBotEnemy != NULL)
   {
      // skilled bot notices earlier that place is lost
      float close = 600.0f - 80.0f * pBot.bot_skill;

      if ((pBot.pBotEnemy->v.origin - pEdict->v.origin).Length() < close)
         return "close enemy";
      if (!sniping && did_shoot)
         return "attack";
   }
   // hit by an enemy that bot does not see
   else if (pBot.bot_skill <= 2 && pBot.f_last_time_attacked > gpGlobals->time - 0.5f)
      return "attacked";

   if (pBot.f_grenade_found_time + 1.0f > gpGlobals->time)
      return "grenade";

   Vector v_from_place = pEdict->v.origin - waypoints[pBot.camp_waypoint].origin;
   float distance = v_from_place.Make2D().Length();

   if (!pBot.b_camp_in_place)
   {
      if (fabs(v_from_place.z) > CAMP_MAX_HEIGHT || distance > 2.0f * CAMP_MAX_MOVED)
         return "missed";
   }
   else if (!pBot.b_on_ground || pBot.b_on_ladder || pBot.b_in_water || distance > CAMP_MAX_MOVED)
      return "moved";

   return NULL;
}


// Look at places where enemy could come from
static void BotCampLookAround(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_eyes = GetGunPosition(pEdict);
   Vector v_look = pBot.v_camp_watch;
   float best_distance = 0;
   qboolean sniping = pBot.camp_type == WPT_GOAL_SNIPE;

   pBot.f_camp_look_time = gpGlobals->time + RANDOM_FLOAT2(1.0f, 2.5f);

   if (sniping || RANDOM_LONG2(1, 100) <= 50)
   {
      // farthest of the visible places
      for (int i = 0; i < CAMP_LOOK_TRIES; i++)
      {
         const WAYPOINT &waypoint = waypoints[RANDOM_LONG2(0, num_waypoints - 1)];
         float distance = (waypoint.origin - v_eyes).Length();

         if ((waypoint.flags & (W_FL_DELETED | W_FL_AIMING)) || distance <= best_distance || distance > SNIPE_MAX_VIEW ||
             distance < CAMP_MIN_DISTANCE || !CampSees(v_eyes, waypoint.origin, pEdict))
            continue;

         best_distance = distance;
         v_look = waypoint.origin;
      }

      if (best_distance == 0 && sniping)
         return;
   }

   Vector v_angles = UTIL_VecToAngles(v_look - v_eyes);

   pEdict->v.idealpitch = -UTIL_WrapAngle(v_angles.x);
   pEdict->v.ideal_yaw = v_angles.y;
   BotFixIdealPitch(pEdict);
   BotFixIdealYaw(pEdict);
}


// Waypoint is reached before bot is exactly there. Returns TRUE when bot can stop.
static qboolean BotCampArrive(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_to_place = waypoints[pBot.camp_waypoint].origin - pEdict->v.origin;
   float distance = v_to_place.Make2D().Length();

   if (pBot.pBotEnemy != NULL || pBot.f_camp_arrive_time <= gpGlobals->time ||
       (distance < CAMP_ARRIVE_DISTANCE && pBot.b_on_ground))
      return TRUE;

   pEdict->v.idealpitch = 0;
   pEdict->v.ideal_yaw = UTIL_VecToAngles(v_to_place).y;
   BotFixIdealYaw(pEdict);

   pBot.f_move_speed = MIN(pBot.f_max_speed, 50.0f + 3.0f * distance);
   pBot.b_not_maxspeed = TRUE;

   return FALSE;
}


// Returns TRUE when bot stays at its place.
qboolean BotCamp(bot_t &pBot, qboolean did_shoot)
{
   if (!BotIsCamping(pBot))
      return FALSE;

   const char *reason = BotReasonToStopCamping(pBot, did_shoot);

   if (reason != NULL)
   {
      BotStopCamping(pBot, reason);
      return FALSE;
   }

   if (!pBot.b_camp_in_place)
   {
      pBot.b_camp_in_place = BotCampArrive(pBot);
      return TRUE;
   }

   if (pBot.pBotEnemy == NULL && pBot.f_camp_look_time <= gpGlobals->time)
   {
      int weapon = BotSnipingWeaponIndex(pBot);

      if (weapon != -1 && pBot.current_weapon.iId != weapon_select[weapon].iId && !BotIsDetonatingSatchel(pBot))
      {
         UTIL_SelectItem(pBot.pEdict, weapon_select[weapon].weapon_name);
         pBot.current_weapon_index = weapon;
      }

      BotCampLookAround(pBot);
   }

   return TRUE;
}
