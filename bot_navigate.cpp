//
// JK_Botti - be more human!
//
// bot_navigate.cpp
//

#include <string.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "bot_weapons.h"
#include "waypoint.h"
#include "bot_skill.h"
#include "bot_weapons.h"
#include "bot_sound.h"
#include "bot_trace.h"
#include "bot_stats.h"
#include "bot_jump.h"
#include "bot_camp.h"
#include "bot_lift.h"
#include "bot_teleport.h"


extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int num_waypoints;  // number of waypoints currently in use
extern qboolean is_team_play;
extern qboolean checked_teamplay;
extern bot_weapon_t weapon_defs[MAX_WEAPONS];

// SET THIS UP BASED ON MOD!!!
const int max_drop_height = 800;

// how near bot has to get before running past counts as reaching the waypoint
#define PASS_WAYPOINT_DISTANCE 100.0f
#define PASS_GOAL_DISTANCE 50.0f
#define PASS_HEIGHT 72.0f

// how far from the ladder to look for floor
#define LADDER_STEP_DISTANCE 40.0f

// how much above the floor bot steps off the ladder
#define LADDER_STEP_HEIGHT 16.0f

// climbing at full speed
#define LADDER_CLIMB_SPEED 273.0f

// bot has to jump when target is farther away from the ladder surface
#define LADDER_JUMP_DISTANCE 16.0f

// how near duct bot has to be before ducking on ladder
#define LADDER_DUCK_DISTANCE 48.0f

// ladder waypoint this much below bot is not at the foot of ladder anymore
#define LADDER_FOOT_DEPTH 18.0f

// sine of the angle to ladder normal that still allows sliding to the center of ladder at floor
#define LADDER_ALIGN_MAX_TURN 0.3f

// how far from the ladder bot waits for others to get off it, and for how long
#define LADDER_WAIT_DISTANCE 100.0f
#define LADDER_PATIENCE 8.0f
#define LADDER_CLEAR_TIME 0.5f

// bot nearer than this is in the way of others that get off the ladder
#define LADDER_BLOCKING_DISTANCE 64.0f

// bot that is giving way keeps going when the other one is this near
#define LADDER_GIVE_WAY_DISTANCE 250.0f

// bots have room to pass each other on ladder that is wider than this
#define LADDER_NARROW_WIDTH 100.0f

// diameter of circle that bot runs when turning at full speed
#define TURN_CIRCLE_SIZE 150.0f


// returns the number of degrees left to turn toward ideal pitch...
float BotChangePitch( bot_t &pBot, float speed )
{
   edict_t *pEdict = pBot.pEdict;
   float ideal;
   float current;
   float current_180;  // current +/- 180 degrees
   float diff;

   // turn from the current v_angle pitch to the idealpitch by selecting
   // the quickest way to turn to face that direction

   current = pEdict->v.v_angle.x;

   ideal = pEdict->v.idealpitch;

   // find the difference in the current and ideal angle
   diff = fabs(current - ideal);

   speed = speed * pBot.f_frame_time;  // angles per second

   // check if difference is less than the max degrees per turn
   if (diff < speed)
      speed = diff;  // just need to turn a little bit (less than max)

   // here we have four cases, both angle positive, one positive and
   // the other negative, one negative and the other positive, or
   // both negative.  handle each case separately...

   if ((current >= 0) && (ideal >= 0))  // both positive
   {
      if (current > ideal)
         current -= speed;
      else
         current += speed;
   }
   else if ((current >= 0) && (ideal < 0))
   {
      current_180 = current - 180;

      if (current_180 > ideal)
         current += speed;
      else
         current -= speed;
   }
   else if ((current < 0) && (ideal >= 0))
   {
      current_180 = current + 180;
      if (current_180 > ideal)
         current += speed;
      else
         current -= speed;
   }
   else  // (current < 0) && (ideal < 0)  both negative
   {
      if (current > ideal)
         current -= speed;
      else
         current += speed;
   }

   // check for wrap around of angle...
   if (current > 180)
      current -= 360;
   if (current < -180)
      current += 360;

   pEdict->v.v_angle.x = current;

   return fabs(current - ideal);  // return number of degrees left to turn
}


// returns the number of degrees left to turn toward ideal yaw...
float BotChangeYaw( bot_t &pBot, float speed )
{
   edict_t *pEdict = pBot.pEdict;
   float ideal;
   float current;
   float current_180;  // current +/- 180 degrees
   float diff;

   // turn from the current v_angle yaw to the ideal_yaw by selecting
   // the quickest way to turn to face that direction

   current = pEdict->v.v_angle.y;

   ideal = pEdict->v.ideal_yaw;

   // find the difference in the current and ideal angle
   diff = fabs(current - ideal);

   // speed that we can turn during this frame...
   speed = speed * pBot.f_frame_time;

   // check if difference is less than the max degrees per turn
   if (diff < speed)
      speed = diff;  // just need to turn a little bit (less than max)

   // here we have four cases, both angle positive, one positive and
   // the other negative, one negative and the other positive, or
   // both negative.  handle each case separately...

   if ((current >= 0) && (ideal >= 0))  // both positive
   {
      if (current > ideal)
         current -= speed;
      else
         current += speed;
   }
   else if ((current >= 0) && (ideal < 0))
   {
      current_180 = current - 180;

      if (current_180 > ideal)
         current += speed;
      else
         current -= speed;
   }
   else if ((current < 0) && (ideal >= 0))
   {
      current_180 = current + 180;
      if (current_180 > ideal)
         current += speed;
      else
         current -= speed;
   }
   else  // (current < 0) && (ideal < 0)  both negative
   {
      if (current > ideal)
         current -= speed;
      else
         current += speed;
   }

   // check for wrap around of angle...
   if (current > 180)
      current -= 360;
   if (current < -180)
      current += 360;

   pEdict->v.v_angle.y = current;

   return fabs(current - ideal);  // return number of degrees left to turn
}


static void BotFindWaypoint_RankByDistance( bot_t &pBot, float *min_distance, int *min_index, qboolean is_hurting )
{
   int index;
   int path_index = -1;
   float distance;

   edict_t *pEdict = pBot.pEdict;
   const float gravity = MAX(CVAR_GET_FLOAT("sv_gravity"), 1.0f);

   index = WaypointFindPath(path_index, pBot.curr_waypoint_index);

   while (index != -1)
   {
      // find the distance from the bot to this waypoint
      distance = (pEdict->v.origin - waypoints[index].origin).Length();

      // if index is not a current or recent previous waypoint...
      if (distance < min_distance[2] && !BotIsAvoidingLift(pBot, index) && !BotIsAvoidingTeleport(pBot, index) &&
          (index != pBot.curr_waypoint_index) &&
          (index != pBot.prev_waypoint_index[0]) &&
          (index != pBot.prev_waypoint_index[1]) &&
          (index != pBot.prev_waypoint_index[2]) &&
          (index != pBot.prev_waypoint_index[3]) &&
          (index != pBot.prev_waypoint_index[4]) &&
          (WaypointPathHurts(pBot.curr_waypoint_index, index, gravity) || WaypointPathIsBlocked(pBot.curr_waypoint_index, index)) == is_hurting)
      {
         if (distance < min_distance[0])
         {
            min_distance[2] = min_distance[1];
            min_index[2] = min_index[1];

            min_distance[1] = min_distance[0];
            min_index[1] = min_index[0];

            min_distance[0] = distance;
            min_index[0] = index;
         }
         else if (distance < min_distance [1])
         {
            min_distance[2] = min_distance[1];
            min_index[2] = min_index[1];

            min_distance[1] = distance;
            min_index[1] = index;
         }
         else
         {
            min_distance[2] = distance;
            min_index[2] = index;
         }
      }

      // find the next path to a waypoint
      index = WaypointFindPath(path_index, pBot.curr_waypoint_index);
   }
}


static int BotFindWaypoint_SelectFromRanked( bot_t &pBot, const float *min_distance, const int *min_index )
{
   int index;
   int select_index = -1;

   // about 20% of the time choose a waypoint at random
   // (don't do this any more often than every 10 seconds)

   if ((RANDOM_LONG2(1, 100) <= 20) &&
       (pBot.f_random_waypoint_time <= gpGlobals->time))
   {
      pBot.f_random_waypoint_time = gpGlobals->time + 10.0;

      if (min_index[2] != -1)
         index = RANDOM_LONG2(0, 2);
      else if (min_index[1] != -1)
         index = RANDOM_LONG2(0, 1);
      else if (min_index[0] != -1)
         index = 0;
      else
         return -1;  // no waypoints found!

      select_index = min_index[index];
   }
   else
   {
      // use the closest waypoint that has been recently used
      select_index = min_index[0];
   }

   return select_index;
}


static void BotFindWaypoint_UpdateBotState( bot_t &pBot, int select_index )
{
   pBot.prev_waypoint_index[4] = pBot.prev_waypoint_index[3];
   pBot.prev_waypoint_index[3] = pBot.prev_waypoint_index[2];
   pBot.prev_waypoint_index[2] = pBot.prev_waypoint_index[1];
   pBot.prev_waypoint_index[1] = pBot.prev_waypoint_index[0];
   pBot.prev_waypoint_index[0] = pBot.curr_waypoint_index;

   // save current waypoint origin before switching (for narrow path steering)
   if (pBot.curr_waypoint_index >= 0)
      pBot.v_prev_waypoint_origin = waypoints[pBot.curr_waypoint_index].origin;

   pBot.curr_waypoint_index = select_index;

   pBot.f_waypoint_time = gpGlobals->time;
}


static qboolean BotFindWaypoint( bot_t &pBot )
{
   int select_index;
   float min_distance[3];
   int min_index[3];

   for (int index=0; index < 3; index++)
   {
      min_distance[index] = 99999.0;
      min_index[index] = -1;
   }

   BotFindWaypoint_RankByDistance(pBot, min_distance, min_index, FALSE);

   // go down a ledge that hurts only when there is no other way
   if (min_index[0] == -1)
      BotFindWaypoint_RankByDistance(pBot, min_distance, min_index, TRUE);

   select_index = BotFindWaypoint_SelectFromRanked(pBot, min_distance, min_index);

   if (select_index != -1)  // was a waypoint found?
   {
      BotFindWaypoint_UpdateBotState(pBot, select_index);

      return TRUE;
   }

   return FALSE;  // couldn't find a waypoint
}


// Goal type is cleared too, otherwise bot that tracks a sound would get the same goal again.
void BotClearGoal( bot_t &pBot )
{
   pBot.waypoint_goal = -1;
   pBot.wpt_goal_type = WPT_GOAL_NONE;

   pBot.pTrackSoundEdict = NULL;
   pBot.f_track_sound_time = -1;
}


static void BotEvaluateGoal( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   // we're dying!  Forget about our goal
   if (pBot.waypoint_goal != -1 && pEdict->v.health <= 25 && pBot.wpt_goal_type != WPT_GOAL_HEALTH &&
       pBot.wpt_goal_type != WPT_GOAL_LEAVE_WATER)
   {
      //if(pBot.waypoint_goal != -1)
      //   UTIL_ConsolePrintf("[%s] Dying, forget goal: %d -> %d", pBot.name, pBot.waypoint_goal, -1);

      pBot.f_waypoint_goal_time = 0;
      BotClearGoal(pBot);
   }
}


static qboolean BotCanTrackSound(const bot_t &pBot)
{
   return !pBot.b_low_health && pBot.b_has_enough_ammo_for_good_weapon && !pBot.b_only_has_weak_weapons;
}

void BotSetTrackSoundGoal(bot_t &pBot, int waypoint, edict_t *pTrackSoundEdict)
{
   float track_time = RANDOM_FLOAT2(skill_settings[pBot.bot_skill].track_sound_time_min, skill_settings[pBot.bot_skill].track_sound_time_max);

   pBot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   pBot.waypoint_goal = waypoint;
   pBot.pTrackSoundEdict = pTrackSoundEdict;
   pBot.f_track_sound_time = gpGlobals->time + track_time;
}

static qboolean BotIsOwnOrTeamSound(const bot_t &pBot, const CSound *pSound)
{
   if (pSound->m_iBotOwner == (&pBot - &bots[0]))
      return TRUE;

   edict_t *pOwner = !FNullEnt(pSound->m_pOwner) ? pSound->m_pOwner : pSound->m_pEdict;
   if (FNullEnt(pOwner))
      return FALSE;

   if (pOwner == pBot.pEdict)
      return TRUE;

   if (is_team_play)
   {
      int idx = ENTINDEX(pOwner) - 1;
      if (idx >= 0 && idx < gpGlobals->maxClients && AreTeamMates(pOwner, pBot.pEdict))
         return TRUE;
   }

   return FALSE;
}

static int BotGetSoundWaypointDistance(const bot_t &pBot, const CSound *pSound, int &temp_index, float &distance)
{
   temp_index = WaypointFindNearest(pSound->m_vecOrigin, pBot.pEdict, REACHABLE_RANGE, TRUE);
   if (temp_index <= -1 || temp_index >= num_waypoints)
      return FALSE;

   if (pBot.curr_waypoint_index == -1)
      distance = (pBot.pEdict->v.origin - waypoints[temp_index].origin).Length();
   else
   {
      distance = WaypointDistanceFromTo(pBot.curr_waypoint_index, temp_index);
      if (distance >= WAYPOINT_MAX_DISTANCE)
         return FALSE;
   }

   return TRUE;
}

static int BotGetTrackedSoundWaypoint(bot_t &pBot, edict_t *pTrackSoundEdict)
{
   edict_t *pEdict = pBot.pEdict;
   int index = -1;
   float mindistance = WAYPOINT_UNREACHABLE;
   CSound *pCurrentSound;

   for (int iSound = CSoundEnt::ActiveList(); iSound != SOUNDLIST_EMPTY; iSound = pCurrentSound->m_iNext)
   {
      pCurrentSound = CSoundEnt::SoundPointerForIndex(iSound);
      if (!pCurrentSound)
         break;

      if (pCurrentSound->m_iBotOwner == (&pBot - &bots[0]) || pCurrentSound->m_pEdict != pTrackSoundEdict)
         continue;

      float s_distance = (pCurrentSound->m_vecOrigin - pEdict->v.origin).Length();
      if (s_distance > BotSoundHearDistance(pCurrentSound, BotGetHearingSensitivity(pBot)))
         continue;

      int temp_index;
      float distance;
      if (BotGetSoundWaypointDistance(pBot, pCurrentSound, temp_index, distance) && distance < mindistance)
      {
         mindistance = distance;
         index = temp_index;
      }
   }

   return index;
}

static int BotFindBestSoundWaypoint(bot_t &pBot, edict_t **pNewTrackSoundEdict, qboolean combat_only)
{
   edict_t *pEdict = pBot.pEdict;
   int index = -1;
   float best_score = WAYPOINT_UNREACHABLE;
   edict_t *pBestEdict = NULL;
   qboolean skip_recent = pBot.last_sound_goal_waypoint != -1 && pBot.f_last_sound_goal_time + 6.0f > gpGlobals->time;
   CSound *pCurrentSound;

   for (int iSound = CSoundEnt::ActiveList(); iSound != SOUNDLIST_EMPTY; iSound = pCurrentSound->m_iNext)
   {
      pCurrentSound = CSoundEnt::SoundPointerForIndex(iSound);
      if (!pCurrentSound)
         break;

      if (combat_only && !IsCombatSoundType(pCurrentSound->m_iType))
         continue;

      // cheap distance check before team/waypoint lookups
      float s_distance = (pCurrentSound->m_vecOrigin - pEdict->v.origin).Length();
      if (s_distance > BotSoundHearDistance(pCurrentSound, BotGetHearingSensitivity(pBot)))
         continue;

      if (BotIsOwnOrTeamSound(pBot, pCurrentSound))
         continue;

      int temp_index;
      float distance;
      if (!BotGetSoundWaypointDistance(pBot, pCurrentSound, temp_index, distance))
         continue;

      if (skip_recent && temp_index == pBot.last_sound_goal_waypoint &&
          pCurrentSound->m_flStartTime <= pBot.f_last_sound_goal_time)
         continue;

      if (combat_only && temp_index == pBot.curr_waypoint_index)
         continue;

      float score = distance * BotSoundPriorityWeight(pCurrentSound->m_iType);
      if (score < best_score)
      {
         best_score = score;
         index = temp_index;
         pBestEdict = FNullEnt(pCurrentSound->m_pEdict) ? NULL : pCurrentSound->m_pEdict;
      }
   }

   if (pNewTrackSoundEdict)
      *pNewTrackSoundEdict = pBestEdict;

   return index;
}


//
qboolean BotUpdateTrackSoundGoal( bot_t &pBot )
{
   if(pBot.wpt_goal_type != WPT_GOAL_TRACK_SOUND)
      return FALSE;

   // check track-sound-time if we should stop tracking
   // check our state -> do we want to keep tracking
   if((pBot.f_track_sound_time > 0.0f && pBot.f_track_sound_time < gpGlobals->time) ||
      !BotCanTrackSound(pBot) ||
      (pBot.curr_waypoint_index != -1 && pBot.waypoint_goal != -1 &&
       WaypointRouteFromTo(pBot.curr_waypoint_index, pBot.waypoint_goal) == WAYPOINT_UNREACHABLE))
   {
      BotClearGoal(pBot);

      return FALSE;
   }

   // do not retarget or break an active jump launch approach
   if (FNullEnt(pBot.pTrackSoundEdict) || BotIsGoingToJumpLaunch(pBot))
      return TRUE;

   // get waypoint close to sound of track-sound-edict
   int waypoint = BotGetTrackedSoundWaypoint(pBot, pBot.pTrackSoundEdict);

   // keep heading to the last heard waypoint when the sound expires
   if (waypoint != -1)
      pBot.waypoint_goal = waypoint;

   return TRUE;
}


static void BotCheckInterruptGoalForSound(bot_t &pBot)
{
   if (pBot.pBotEnemy != NULL || pBot.wpt_goal_type != WPT_GOAL_LOCATION || pBot.waypoint_goal == -1 || pBot.curr_waypoint_index == -1)
      return;

   if (!BotCanTrackSound(pBot))
      return;

   if (pBot.b_in_water || pBot.b_on_ladder || pBot.jump_state != JUMP_NONE || BotIsGoingToJumpLaunch(pBot) ||
       BotIsUsingLift(pBot) || BotIsUsingTeleport(pBot))
      return;

   if (pBot.f_sound_goal_check_time > gpGlobals->time)
      return;

   pBot.f_sound_goal_check_time = gpGlobals->time + 0.5f;

   edict_t *pTrackSoundEdict = NULL;
   int waypoint = BotFindBestSoundWaypoint(pBot, &pTrackSoundEdict, TRUE);
   if (waypoint == -1 || waypoint == pBot.curr_waypoint_index)
      return;

   BotSetTrackSoundGoal(pBot, waypoint, pTrackSoundEdict);

   BotTrace(pBot, "goal set: track_sound wpt=%d", waypoint);
}


static qboolean BotFindWaypointGoalCriticalHealth(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if (pEdict->v.health * RANDOM_FLOAT2(0.9f, 1.0f/0.9f) >= VALVE_MAX_NORMAL_HEALTH * 0.25f)
      return FALSE;

   int index = WaypointFindNearestGoal(pEdict, pBot.curr_waypoint_index, W_FL_HEALTH);

   if(index == -1)
      index = WaypointFindRandomGoal(pEdict, W_FL_HEALTH);

   if (index != -1)
   {
      pBot.wpt_goal_type = WPT_GOAL_HEALTH;
      pBot.waypoint_goal = index;
   }

   return TRUE;
}


static qboolean BotFindWaypointGoalTrackSound(bot_t &pBot, edict_t *&pTrackSoundEdict, int &index, float &mindistance, int &goal_type)
{
   int temp_index = BotFindBestSoundWaypoint(pBot, &pTrackSoundEdict, FALSE);

   if(temp_index == -1)
      return FALSE;

   if(RANDOM_FLOAT2(0.0, 1.0) < 0.5f)
   {
      // don't try get other objects
      BotSetTrackSoundGoal(pBot, temp_index, pTrackSoundEdict);
      index = temp_index;

      return TRUE;
   }

   float distance = WaypointDistanceFromTo(pBot.curr_waypoint_index, temp_index);

   if (distance < mindistance)
   {
      mindistance = distance;
      index = temp_index;
      goal_type = WPT_GOAL_TRACK_SOUND;
   }

   return FALSE;
}


static void BotFindWaypointGoalSearchHealthArmor(bot_t &pBot, int &index, float &mindistance, int &goal_type)
{
   edict_t *pEdict = pBot.pEdict;

   // want health?
   if (pEdict->v.health < VALVE_MAX_NORMAL_HEALTH * 0.95)
   {
      // find nearest health
      int temp_index = WaypointFindNearestGoal(pEdict, pBot.curr_waypoint_index, W_FL_HEALTH, pBot.exclude_points);

      if(temp_index == -1)
         temp_index = WaypointFindRandomGoal(pEdict, W_FL_HEALTH, pBot.exclude_points);

      // get distance
      if (temp_index > -1 && temp_index < num_waypoints)
      {
         float distance = WaypointDistanceFromTo(pBot.curr_waypoint_index, temp_index);

         if (distance < mindistance)
         {
            mindistance = distance;
            index = temp_index;
            goal_type = WPT_GOAL_HEALTH;
         }
      }
   }

   // want armor?
   if (pEdict->v.armorvalue < VALVE_MAX_NORMAL_BATTERY * 0.95)
   {
      // find nearest armor
      int temp_index = WaypointFindNearestGoal(pEdict, pBot.curr_waypoint_index, W_FL_ARMOR, pBot.exclude_points);

      if(temp_index == -1)
         temp_index = WaypointFindRandomGoal(pEdict, W_FL_ARMOR, pBot.exclude_points);

      // get distance
      if (temp_index > -1 && temp_index < num_waypoints)
      {
         float distance = WaypointDistanceFromTo(pBot.curr_waypoint_index, temp_index);

         if (distance < mindistance)
         {
            mindistance = distance;
            index = temp_index;
            goal_type = WPT_GOAL_ARMOR;
         }
      }
   }
}


static void BotFindWaypointGoalSearchWeaponAmmo(bot_t &pBot, int &index, float &mindistance, int &goal_type)
{
   edict_t *pEdict = pBot.pEdict;
   bot_weapon_select_t *pSelect = &weapon_select[0];

   if (!pBot.b_longjump && skill_settings[pBot.bot_skill].can_longjump)
   {
      // find a longjump module
      int temp_index = WaypointFindNearestGoal(pEdict, pBot.curr_waypoint_index, W_FL_LONGJUMP, pBot.exclude_points);

      if(temp_index == -1)
         temp_index = WaypointFindRandomGoal(pEdict, W_FL_LONGJUMP, pBot.exclude_points);

      // get distance
      if (temp_index > -1 && temp_index < num_waypoints)
      {
         float distance = WaypointDistanceFromTo(pBot.curr_waypoint_index, temp_index);

         if (distance < mindistance)
         {
            mindistance = distance;
            index = temp_index;
            goal_type = WPT_GOAL_ITEM;
         }
      }
   }

   // find new weapon if only have shitty weapons or running out of ammo on all weapons
   if (BotGetGoodWeaponCount(pBot, 1)==0 || !pBot.b_has_enough_ammo_for_good_weapon
       || pBot.b_only_has_weak_weapons)
   {
      // find weapons that bot can use
      int select_index = -1;
      int weaponflags = 0;

      // collect item flags of desired weapons
      while(pSelect[++select_index].iId)
      {
         if(pSelect[select_index].avoid_this_gun)
            continue;

         if(!BotCanUseWeapon(pBot, pSelect[select_index]))
            continue;

         weaponflags |= pSelect[select_index].waypoint_flag;
      }

      if(weaponflags)
      {
         int temp_index = WaypointFindNearestGoal(pEdict, pBot.curr_waypoint_index, W_FL_WEAPON, weaponflags, pBot.exclude_points);

         if(temp_index == -1)
            temp_index = WaypointFindRandomGoal(pEdict, W_FL_WEAPON, weaponflags, pBot.exclude_points);

         if (temp_index != -1)
         {
            float distance = WaypointDistanceFromTo(pBot.curr_waypoint_index, temp_index);

            if (distance < mindistance)
            {
               index = temp_index;
               mindistance = distance;
               goal_type = WPT_GOAL_WEAPON;
            }
         }
      }
   }

   // get flags for ammo that are low, primarily ammo that can we can use with current weapons
   else
   {
      int ammoflags;
      int weaponflags = 0;

      if (((ammoflags = BotGetLowAmmoFlags(pBot, &(weaponflags=0), TRUE)) != 0 && weaponflags != 0) ||
          ((ammoflags = BotGetLowAmmoFlags(pBot, &(weaponflags=0), FALSE)) != 0 && weaponflags != 0))
      {
         int flags = (ammoflags ? W_FL_AMMO : 0) | (weaponflags ? W_FL_WEAPON : 0);

         // find ammo for that we don't have enough yet
         int temp_index = WaypointFindNearestGoal(pEdict, pBot.curr_waypoint_index, flags, ammoflags|weaponflags, pBot.exclude_points);

         if(temp_index == -1)
            temp_index = WaypointFindRandomGoal(pEdict, flags, ammoflags|weaponflags, pBot.exclude_points);

         if (temp_index != -1)
         {
            float distance = WaypointDistanceFromTo(pBot.curr_waypoint_index, temp_index);

            if (distance < mindistance)
            {
               index = temp_index;
               mindistance = distance;
               goal_type = WPT_GOAL_AMMO;
            }
         }
      }
   }
}


static qboolean BotFindWaypointGoalEnemy(bot_t &pBot)
{
   if(FNullEnt(pBot.pBotEnemy))
      return FALSE;

   // find a waypoint near our enemy
   int index = WaypointFindNearest(pBot.pBotEnemy, 1024);

   if (index == -1)
      return FALSE;

   pBot.wpt_goal_type = WPT_GOAL_ENEMY;
   pBot.waypoint_goal = index;
   pBot.pTrackSoundEdict = NULL;
   pBot.f_track_sound_time = -1;

   BotTrace(pBot, "goal set: enemy wpt=%d", index);

   return TRUE;
}


static void BotFindWaypointGoal( bot_t &pBot )
{
   int index = -1;

   // look for health if we're pretty dead
   if (BotFindWaypointGoalCriticalHealth(pBot))
      return;

   if (pBot.pBotEnemy == NULL)
   {
      int goal_type = 0;
      float mindistance = WAYPOINT_MAX_DISTANCE;  // is also the distance when there is no route
      edict_t* pTrackSoundEdict = NULL;

      // only if not engaging

      if (BotFindCampGoal(pBot))
         return;

      // find these if have good weapon and no low health
      if(BotCanTrackSound(pBot))
      {
         // find nearest interesting sound that isn't visible
         if (BotFindWaypointGoalTrackSound(pBot, pTrackSoundEdict, index, mindistance, goal_type))
            return;

         BotFindWaypointGoalSearchHealthArmor(pBot, index, mindistance, goal_type);
      }

      BotFindWaypointGoalSearchWeaponAmmo(pBot, index, mindistance, goal_type);

      if(index != -1)
      {
         BotTrace(pBot, "goal set: %s wpt=%d", BotTraceGoalTypeName(goal_type), index);

         if(goal_type != WPT_GOAL_TRACK_SOUND)
         {
            pBot.wpt_goal_type = goal_type;
            pBot.waypoint_goal = index;
            pBot.pTrackSoundEdict = NULL;
            pBot.f_track_sound_time = -1;
         }
         else
         {
            BotSetTrackSoundGoal(pBot, index, pTrackSoundEdict);
         }

         return;
      }
   }
   else if (BotFindWaypointGoalEnemy(pBot))
   {
      return;
   }

   // we couldn't find ANYTHING, go somewhere random
   index = WaypointFindRandomGoal(pBot.pEdict, 0);

   if (index != -1)
   {
      pBot.wpt_goal_type = WPT_GOAL_LOCATION;
      pBot.waypoint_goal = index;
      pBot.pTrackSoundEdict = NULL;
      pBot.f_track_sound_time = -1;

      BotTrace(pBot, "goal set: random_location wpt=%d", index);
   }
}


// Is bot following route out of water?
qboolean BotIsLeavingWater(const bot_t &pBot)
{
   return pBot.wpt_goal_type == WPT_GOAL_LEAVE_WATER && pBot.waypoint_goal != -1;
}


// Has bot been swimming too long, or would it have to fight without ranged weapon that works in water?
static qboolean BotNeedsToLeaveWater(bot_t &pBot)
{
   if (pBot.f_enter_water_time + BOT_MAX_WATER_TIME <= gpGlobals->time)
      return TRUE;

   return pBot.b_in_water && !FNullEnt(pBot.pBotEnemy) && IsAlive(pBot.pBotEnemy) && !BotWeaponCanAttack(pBot, TRUE);
}


static void BotStopLeavingWater(bot_t &pBot)
{
   if (!BotIsLeavingWater(pBot))
      return;

   pBot.waypoint_goal = -1;
   pBot.wpt_goal_type = WPT_GOAL_NONE;
   pBot.f_waypoint_goal_time = 0.0f;
}


// Way out was not found or did not work, behave normally before next try.
static void BotDelayLeavingWater(bot_t &pBot, float delay)
{
   pBot.f_leave_water_time = 0.0f;
   pBot.f_leave_water_retry_time = gpGlobals->time + delay;
   BotStopLeavingWater(pBot);
}


static qboolean IsInLiquid(const Vector &v_origin)
{
   int contents = POINT_CONTENTS(v_origin);

   return contents == CONTENTS_WATER || contents == CONTENTS_SLIME || contents == CONTENTS_LAVA;
}


// Is waypoint on land too high to climb to from the water, such as one on a bridge that bot fell from?
static qboolean BotIsLandTooHigh(const bot_t &pBot, int index)
{
   Vector v_surface = pBot.pEdict->v.origin;

   for (int i = 0; i < 128 && IsInLiquid(v_surface); i++)
      v_surface.z += 8.0f;

   // under ceiling, surface is somewhere else
   if (POINT_CONTENTS(v_surface) != CONTENTS_EMPTY)
      return FALSE;

   return waypoints[index].origin.z > v_surface.z + MAX_CLIMB_FROM_WATER;
}


static int BotFindLandFrom(const bot_t &pBot, int src)
{
   int index = (src != -1) ? WaypointFindNearestLand(src) : -1;

   return (index != -1 && index == src && BotIsLandTooHigh(pBot, index)) ? -1 : index;
}


// Keep track of time spent in water and head to land when bot should not stay there.
void BotCheckWaterTime(bot_t &pBot)
{
   // IsAlive is FALSE also for players with spawn protection
   qboolean is_alive = pBot.pEdict->v.health >= 1 && pBot.pEdict->v.deadflag == DEAD_NO;

   if (pBot.b_in_water && is_alive)
   {
      if (pBot.f_enter_water_time <= 0.0f)
         pBot.f_enter_water_time = gpGlobals->time;

      pBot.f_last_water_time = gpGlobals->time;
   }
   // bobbing at the surface or climbing ladder does not end the swim yet
   else if (!is_alive || pBot.b_on_ground || (!pBot.b_on_ladder && pBot.f_last_water_time + 2.0f < gpGlobals->time))
      pBot.f_enter_water_time = 0.0f;

   if (pBot.f_enter_water_time <= 0.0f)
      pBot.f_leave_water_time = pBot.f_leave_water_retry_time = 0.0f;
   else if (pBot.f_leave_water_time > 0.0f && pBot.f_leave_water_time + BOT_LEAVE_WATER_TIME <= gpGlobals->time)
      BotDelayLeavingWater(pBot, BOT_MAX_WATER_TIME);
   else if (pBot.f_leave_water_retry_time <= gpGlobals->time && !BotIsLeavingWater(pBot))
   {
      if (!BotNeedsToLeaveWater(pBot))
         pBot.f_leave_water_time = 0.0f;
      else if (pBot.f_leave_water_time <= 0.0f)
         pBot.f_leave_water_time = gpGlobals->time;
   }

   if (pBot.f_leave_water_time <= 0.0f)
   {
      BotStopLeavingWater(pBot);
      return;
   }

   if (BotIsLeavingWater(pBot) || num_waypoints < 1)
      return;

   // current waypoint can be far away after moving in fight
   int src = (pBot.pBotEnemy == NULL) ? pBot.curr_waypoint_index : -1;
   int index = BotFindLandFrom(pBot, src);
   if (index == -1)
   {
      int nearest = WaypointFindNearest(pBot.pEdict, REACHABLE_RANGE);
      index = (nearest != src) ? BotFindLandFrom(pBot, nearest) : -1;
      src = nearest;
   }
   if (index == -1)
   {
      // searching is slow
      BotDelayLeavingWater(pBot, 1.0f);
      return;
   }

   if (pBot.pBotEnemy != NULL)
      BotRemoveEnemy(pBot, FALSE, "leave_water");

   // route to land was searched from this one
   BotSetWaypoint(pBot, src);
   pBot.waypoint_goal = index;
   pBot.wpt_goal_type = WPT_GOAL_LEAVE_WATER;
   pBot.f_waypoint_goal_time = gpGlobals->time + 120.0f;
   pBot.f_waypoint_time = gpGlobals->time;
   pBot.f_exit_water_time = 0.0f;
   pBot.pBotPickupItem = NULL;
   pBot.pTrackSoundEdict = NULL;
   pBot.f_track_sound_time = -1;

   BotTrace(pBot, "goal set: leave_water wpt=%d from=%d", index, src);
}


// Send bot to a waypoint that is not next on its route, state of the old waypoint is not used for it.
// Bot that is already heading there does not get more time.
void BotSetWaypoint(bot_t &pBot, int index)
{
   if (index == pBot.curr_waypoint_index)
      return;

   pBot.curr_waypoint_index = index;
   pBot.f_waypoint_time = gpGlobals->time;
   pBot.prev_distance_waypoint = -1;
   pBot.v_prev_waypoint_origin = Vector(0, 0, 0);
   pBot.waypoint_top_of_ladder = FALSE;
}


static qboolean BotHeadTowardWaypointFindInitial(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   int i;

   pBot.waypoint_top_of_ladder = FALSE;
   pBot.prev_distance_waypoint = -1;

   // did we just come off of a ladder or are we underwater?
   if (((pBot.f_end_use_ladder_time + 2.0) > gpGlobals->time) || pBot.b_in_water)
   {
      // find the nearest visible waypoint
      i = WaypointFindNearest(pEdict, REACHABLE_RANGE);
   }
   else
   {
      // find the nearest reachable waypoint
      i = WaypointFindReachable(pEdict, REACHABLE_RANGE);
   }

   if (i == -1)
   {
      pBot.curr_waypoint_index = -1;
      return FALSE;
   }

   BotSetWaypoint(pBot, i);

   pBot.f_waypoint_time = gpGlobals->time;

   return TRUE;
}


static void BotHeadTowardWaypointTryLongjump(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   TraceResult tr;

   if (BotIsGoingToJumpLaunch(pBot) || !BotWantsRouteLongjump(pBot))
      return;

   float gravity = CVAR_GET_FLOAT("sv_gravity");
   if (gravity <= 0.0f)
      return;

   Vector vecToWpt = waypoints[pBot.curr_waypoint_index].origin - pEdict->v.origin;
   float max_lj_distance = LONGJUMP_DISTANCE * (800 / gravity);

   // longjump toward the waypoint
   // we have to be out of water, on the ground, able to longjump, far enough away to longjump, and
   // facing pretty close to the waypoint
   if(!pBot.b_in_water && pBot.b_on_ground && !pBot.b_ducking && !pBot.b_on_ladder &&
      vecToWpt.Length() >= max_lj_distance * 0.6 &&
      pEdict->v.velocity.Length() > 50 &&
      DotProduct(UTIL_AnglesToForward(pEdict->v.v_angle), vecToWpt.Normalize()) > fcos(deg2rad(10)))
   {
      // trace a hull toward the current waypoint the distance of a longjump (depending on gravity)
      UTIL_TraceHull(
         UTIL_GetOrigin(pEdict),
         UTIL_GetOrigin(pEdict) + vecToWpt.Normalize() * max_lj_distance,
         dont_ignore_monsters, head_hull, pEdict, &tr
      );

      // make sure it's clear
      if (tr.flFraction > 0.999999f)
      {
         // trace another hull straight down so we can get ground level here
         UTIL_TraceHull(tr.vecEndPos, tr.vecEndPos - Vector(0,0,8192), dont_ignore_monsters, head_hull, pEdict, &tr);

         // make sure the point we found is about level with
         if (waypoints[pBot.curr_waypoint_index].origin.z - tr.vecEndPos.z < 52)
         {
            // actually do the longjump
            pEdict->v.button |= IN_DUCK;
            pBot.b_longjump_do_jump = TRUE;

            // recognize we'll be in the air for a second most likely
            pBot.f_longjump_time = gpGlobals->time + 1.0;

            //UTIL_ConsolePrintf("%s doing longjump! -- wp\n", STRING(pEdict->v.netname));
         }
      }
   }
}


// Is bot swimming or jumping from water toward higher waypoint on land?
static qboolean BotIsClimbingToLand(const bot_t &pBot)
{
   if (!BotIsLeavingWater(pBot) || pBot.b_on_ladder || pBot.b_on_ground || pBot.curr_waypoint_index == -1)
      return FALSE;

   const WAYPOINT &waypoint = waypoints[pBot.curr_waypoint_index];

   return !(waypoint.flags & W_FL_LADDER) && waypoint.origin.z > pBot.pEdict->v.origin.z &&
          !IsInLiquid(waypoint.origin);
}


// Climb over the edge of pool. Edge can be too high for standing hull, so duck in the air.
static void BotClimbOutOfWater(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if (!BotIsClimbingToLand(pBot))
      return;

   // is there wall in front of bot?
   TraceResult tr;
   Vector v_src = pEdict->v.origin - Vector(0, 0, 16);
   Vector v_forward = waypoints[pBot.curr_waypoint_index].origin - pEdict->v.origin;
   v_forward.z = 0;

   if (v_forward.Length() < 1.0f)
      return;

   UTIL_TraceMove(v_src, v_src + v_forward.Normalize() * 32.0f, ignore_monsters, pEdict->v.pContainingEntity, &tr);
   if (tr.flFraction >= 1.0f)
      return;

   // game throws standing player over the edge from water, ducked player only over lower edges
   if (pBot.b_in_water)
      pEdict->v.button |= IN_JUMP;
   else if (pEdict->v.waterlevel == 0)
      pEdict->v.button |= IN_DUCK;
}


// Turning circle of the bot, compared to one that turns at full speed.
static float BotTurnSlowness(const bot_t &pBot)
{
   return fmaxf(skill_settings[pBot.bot_skill].turn_slowness, 1.0f);
}


// Near target can be inside of the turning circle, slow down so that bot does not circle around it.
static void BotSlowDownInTurn(bot_t &pBot, const Vector &v_target)
{
   edict_t *pEdict = pBot.pEdict;

   if (!pBot.b_on_ground || pBot.b_on_ladder || pBot.jump_state != JUMP_NONE)
      return;

   Vector v_offset = v_target - pEdict->v.origin;
   v_offset.z = 0;
   float distance = v_offset.Length();

   float circle_size = TURN_CIRCLE_SIZE * BotTurnSlowness(pBot);

   Vector v_yaw(0, pEdict->v.v_angle.y, 0);
   qboolean is_ahead = DotProduct(v_offset, UTIL_AnglesToForward(v_yaw)) > 0;

   // going straight there?
   if (distance >= circle_size || (is_ahead && fabs(DotProduct(v_offset, UTIL_AnglesToRight(v_yaw))) <= 20.0f))
      return;

   pBot.f_move_speed = fminf(fmaxf(pBot.f_max_speed * distance / circle_size, 50.0f), pBot.f_max_speed);
   pBot.b_not_maxspeed = TRUE;
}


// Way to lift is often narrower than the turning circle, turn there before running.
static void BotSlowDownBeforeLift(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if (!pBot.b_on_ground || pBot.b_on_ladder || pBot.jump_state != JUMP_NONE)
      return;

   Vector v_offset = (waypoints[pBot.curr_waypoint_index].origin - pEdict->v.origin).Make2D();
   float distance = v_offset.Length();
   float ahead = DotProduct(v_offset, UTIL_AnglesToForward(Vector(0, pEdict->v.v_angle.y, 0)));

   // facing it, within 14 degrees?
   if (distance <= 40.0f || ahead >= 0.97f * distance)
      return;

   pBot.f_move_speed = fminf(pBot.f_move_speed, 80.0f);
   pBot.b_not_maxspeed = TRUE;
}


void BotTurnToItem(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   edict_t *pItem = pBot.pBotPickupItem;

   // ladder is not solid, but does not have origin either
   Vector v_item = (strncmp("func_", STRING(pItem->v.classname), 5) == 0) ? VecBModelOrigin(pItem) : UTIL_GetOriginWithExtent(pBot, pItem);

   pEdict->v.ideal_yaw = UTIL_VecToAngles(v_item - pEdict->v.origin).y;
   BotFixIdealYaw(pEdict);

   BotSlowDownInTurn(pBot, v_item);
}


// Swimming at full speed while turning makes bot circle around the waypoint.
static void BotSlowDownInWaterTurn(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if (!BotIsLeavingWater(pBot) || !pBot.b_in_water || pBot.b_on_ladder)
      return;

   if (fabs(UTIL_WrapAngle(pEdict->v.ideal_yaw - pEdict->v.v_angle.y)) > 30.0f)
   {
      pBot.f_move_speed = 50.0f;
      pBot.b_not_maxspeed = TRUE;
   }
}


static qboolean BotIsLeavingLadder(const bot_t &pBot)
{
   return pBot.curr_waypoint_index != -1 && pBot.f_end_use_ladder_time + 1.0f > gpGlobals->time &&
          !(waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER);
}


static qboolean BotIsGettingOffLadder(const bot_t &pBot)
{
   return BotIsLeavingLadder(pBot) && !pBot.b_on_ground && !pBot.b_in_water;
}


// Bot in air cannot get up to waypoint that is higher
static qboolean BotIsFallingToWaypoint(const bot_t &pBot)
{
   return BotIsGettingOffLadder(pBot) &&
          waypoints[pBot.curr_waypoint_index].origin.z - pBot.pEdict->v.origin.z <= SAME_FLOOR_HEIGHT;
}


// Did bot get off the ladder on the floor where it is going?
static qboolean BotIsDoneWithLadder(const bot_t &pBot)
{
   const WAYPOINT &waypoint = waypoints[pBot.curr_waypoint_index];

   return !pBot.b_on_ladder && !pBot.b_in_water && !(waypoint.flags & W_FL_LADDER) &&
          fabs(waypoint.origin.z - pBot.pEdict->v.origin.z) <= SAME_FLOOR_HEIGHT;
}


// Door that opens when player walks against it. Touching the leaf of an open door does nothing, or closes the door.
static qboolean BotOpensDoorByTouch(edict_t *pDoor)
{
   if (FNullEnt(pDoor) || !(FIsClassname(pDoor, "func_door") || FIsClassname(pDoor, "func_door_rotating")))
      return FALSE;

   if ((pDoor->v.spawnflags & SF_DOOR_USE_ONLY) || !FStringNull(pDoor->v.targetname) || LiftIsLift(pDoor))
      return FALSE;

   return !pDoor->v.velocity.is_zero_vector() || !pDoor->v.avelocity.is_zero_vector() || UTIL_IsDoorClosed(pDoor);
}


static qboolean BotHeadTowardWaypointCheckVisibility(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_dest;
   TraceResult tr;
   int i;

   // skip this part if bot is trying to get out of water...
   if (pBot.f_exit_water_time >= gpGlobals->time)
      return TRUE;

   // edge of the pool hides waypoint when bot is right below it
   if (BotIsClimbingToLand(pBot) && (waypoints[pBot.curr_waypoint_index].origin - pEdict->v.origin).Make2D().Length() < 128.0f)
      return TRUE;

   // check if we can still see our target waypoint...

   v_src = pEdict->v.origin + pEdict->v.view_ofs;
   v_dest = waypoints[pBot.curr_waypoint_index].origin;

   // trace a line from bot's eyes to destination...
   UTIL_TraceMove( v_src, v_dest, ignore_monsters,
                   pEdict->v.pContainingEntity, &tr );

   // check if line of sight to object is not blocked (i.e. visible)
   if (tr.flFraction >= 1.0f)
      return TRUE;

   // only side of a door is on the way, it opens when bot gets there. Line can cross both leaves of a double door.
   TraceResult tr_leaf = tr;

   for (int leaf = 0; leaf < 2 && fabs(tr_leaf.vecPlaneNormal.z) < 0.7f && BotOpensDoorByTouch(tr_leaf.pHit); leaf++)
   {
      const Vector v_leaf = tr_leaf.vecEndPos;

      UTIL_TraceMove( v_leaf, v_dest, ignore_monsters, tr_leaf.pHit, &tr_leaf );

      if (tr_leaf.flFraction >= 1.0f)
         return TRUE;
   }

   // ladder goes on behind a hatch that this bot shoots open
   if (pBot.b_on_ladder && (waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER) && BotShootsBreakable(pBot, tr.pHit))
      return TRUE;

   // wall of the ladder can hide where bot goes after getting off
   if (((pBot.b_on_ladder && !(waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER)) || BotIsFallingToWaypoint(pBot)) &&
       !BotCanShootBreakable(tr.pHit))
      return TRUE;

   // did we just come off of a ladder or are we under water?
   if (((pBot.f_end_use_ladder_time + 2.0) > gpGlobals->time) || pBot.b_in_water)
   {
      // route from the ladder that bot just got off could take it back there
      i = BotIsDoneWithLadder(pBot) ? WaypointFindNearestOffLadder(pEdict, REACHABLE_RANGE) : -1;

      // find the nearest visible waypoint
      if (i == -1)
         i = WaypointFindNearest(pEdict, REACHABLE_RANGE);
   }
   else
   {
      // find the nearest reachable waypoint
      i = WaypointFindReachable(pEdict, REACHABLE_RANGE);
   }

   if (i == -1)
   {
      pBot.curr_waypoint_index = -1;
      return FALSE;
   }

   BotSetWaypoint(pBot, i);

   pBot.f_waypoint_time = gpGlobals->time;

   return TRUE;
}


static qboolean BotIsSwimmingToLadder(const bot_t &pBot)
{
   return pBot.b_in_water && !pBot.b_on_ladder && pBot.curr_waypoint_index != -1 &&
          (waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER) != 0;
}


static qboolean BotIsAtLadderFoot(const bot_t &pBot)
{
   if (pBot.curr_waypoint_index == -1 || pBot.b_on_ladder)
      return FALSE;

   const WAYPOINT &wpt = waypoints[pBot.curr_waypoint_index];

   return (wpt.flags & W_FL_LADDER) && wpt.origin.z > pBot.pEdict->v.origin.z - LADDER_FOOT_DEPTH;
}


static qboolean BotHeadTowardWaypointCalcTouching(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // keep going until teleport moves the bot
   if (BotIsUsingTeleport(pBot))
      return FALSE;

   if (pBot.prev_distance_waypoint != pBot.curr_waypoint_index)
   {
      pBot.prev_distance_waypoint = pBot.curr_waypoint_index;
      pBot.prev_waypoint_distance = 0.0f;
   }

   // floor beside ladder is reached when bot stands on it, not when it is still above a shaft
   if (BotIsGettingOffLadder(pBot))
      return FALSE;

   // find the distance to the target waypoint
   float waypoint_distance = (pEdict->v.origin - waypoints[pBot.curr_waypoint_index].origin).Length();

   // set the minimum distance from waypoint to be considered "touching" it
   float min_distance = 50.0;

   // if this is a crouch waypoint, bot must be fairly close...
   if (waypoints[pBot.curr_waypoint_index].flags & W_FL_JUMP)
      min_distance = 25.0;

   if (waypoints[pBot.curr_waypoint_index].flags & W_FL_CROUCH)
      min_distance = 20.0;

   // if this is a ladder waypoint, bot must be fairly close to get on ladder
   if (waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER)
      min_distance = 20.0;

   // get off the ladder before heading further
   if (pBot.b_on_ladder)
      min_distance = 20.0;

   // if this is a lift-start waypoint
   if (waypoints[pBot.curr_waypoint_index].flags & W_FL_LIFT_START)
      min_distance = 32.0;

   // if this is a lift-end waypoint, bot must be very close
   if (waypoints[pBot.curr_waypoint_index].flags & W_FL_LIFT_END)
      min_distance = 20.0;

   // if item waypoint, go close
   if (waypoints[pBot.curr_waypoint_index].flags & (W_FL_LONGJUMP | W_FL_HEALTH | W_FL_ARMOR | W_FL_AMMO | W_FL_WEAPON))
      min_distance = 20.0;

   // if trying to get out of water, need to get very close to waypoint...
   if (pBot.f_exit_water_time >= gpGlobals->time)
      min_distance = 20.0;

   // narrow path: tighter touch distance to stay on the walkable surface
   if (pBot.b_narrow_path)
      min_distance = 30.0;

   qboolean touching = FALSE;

   // ladder is easy to miss when swimming, so running past it is not enough
   qboolean swim_to_ladder = BotIsSwimmingToLadder(pBot);

   if (swim_to_ladder)
      waypoint_distance = (pEdict->v.origin - waypoints[pBot.curr_waypoint_index].origin).Make2D().Length();

   // small moves on ladder, or when turning right after getting off, do not mean that waypoint was passed.
   // On the right floor they do, going back to waypoint at the edge of a narrow floor makes bot fall.
   qboolean leaving_ladder = (BotIsLeavingLadder(pBot) && !BotIsDoneWithLadder(pBot)) || (pBot.b_on_ladder && !(waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER));

   // bot has to get on the lift
   qboolean is_lift = (waypoints[pBot.curr_waypoint_index].flags & (W_FL_LIFT_START | W_FL_LIFT_END)) != 0;

   // distance grows also when bot is still turning towards a waypoint that is farther away
   Vector v_away = pEdict->v.origin - waypoints[pBot.curr_waypoint_index].origin;
   float pass_distance = (pBot.curr_waypoint_index == pBot.waypoint_goal) ? PASS_GOAL_DISTANCE : PASS_WAYPOINT_DISTANCE * BotTurnSlowness(pBot);
   qboolean is_near = v_away.Make2D().Length() <= pass_distance && fabs(v_away.z) <= PASS_HEIGHT;

   // did the bot run past the waypoint? (prevent the loop-the-loop problem)
   if (!is_lift && !swim_to_ladder && !leaving_ladder && !BotIsArrivingToCampPlace(pBot) && !BotIsClimbingToLand(pBot) && (pBot.prev_waypoint_distance > 1.0f) &&
       is_near && (waypoint_distance > pBot.prev_waypoint_distance))
      touching = TRUE;

   // are we close enough to a target waypoint...
   if (waypoint_distance <= min_distance || BotIsOnLiftAtWaypoint(pBot))
      touching = TRUE;

   // save current distance as previous
   pBot.prev_waypoint_distance = waypoint_distance;

   return touching;
}


static void BotHeadTowardWaypointHandleGoalReached(bot_t &pBot)
{
   // check if the bot has reached the goal waypoint...
   if (pBot.curr_waypoint_index != pBot.waypoint_goal)
      return;

   // waypoint on land can be reached before bot is out of water
   if (BotIsLeavingWater(pBot))
      return;

   // if this waypoint has an item, make sure we get it
   if (waypoints[pBot.waypoint_goal].flags & (W_FL_LONGJUMP| W_FL_HEALTH | W_FL_ARMOR | W_FL_AMMO | W_FL_WEAPON))
   {
      pBot.pBotPickupItem = WaypointFindItem(pBot.waypoint_goal);
      if (BotIsIgnoringItem(pBot, pBot.pBotPickupItem))
         pBot.pBotPickupItem = NULL;
      pBot.f_find_item = (pBot.pBotPickupItem != NULL) ? gpGlobals->time : gpGlobals->time + 0.2f;
      if (pBot.pBotPickupItem != NULL)
      {
         pBot.pickup_item_serial = pBot.pBotPickupItem->serialnumber;
         pBot.f_last_item_found = gpGlobals->time;
      }
   }

   if (pBot.pBotEnemy != NULL)
      pBot.f_waypoint_goal_time = gpGlobals->time + 0.25;
   else   // a little delay time, since we'll touch the waypoint before we actually get what it has
      pBot.f_waypoint_goal_time = gpGlobals->time + 0.5;

   // don't pick same object too often
   if(pBot.wpt_goal_type == WPT_GOAL_HEALTH ||
      pBot.wpt_goal_type == WPT_GOAL_ARMOR ||
      pBot.wpt_goal_type == WPT_GOAL_WEAPON ||
      pBot.wpt_goal_type == WPT_GOAL_AMMO ||
      pBot.wpt_goal_type == WPT_GOAL_ITEM)
   {
      for(int i = EXCLUDE_POINTS_COUNT - 1; i > 0; i--)
         pBot.exclude_points[i] = pBot.exclude_points[i-1];
      pBot.exclude_points[0] = pBot.waypoint_goal;
   }

   BotTrace(pBot, "goal reached: %s wpt=%d", BotTraceGoalTypeName(pBot.wpt_goal_type), pBot.waypoint_goal);

   if (pBot.wpt_goal_type == WPT_GOAL_SNIPE || pBot.wpt_goal_type == WPT_GOAL_CAMP)
      BotStartCamping(pBot);
   else if (pBot.wpt_goal_type == WPT_GOAL_TRACK_SOUND)
   {
      pBot.last_sound_goal_waypoint = pBot.waypoint_goal;
      pBot.f_last_sound_goal_time = gpGlobals->time;
   }

   pBot.waypoint_goal = -1;  // forget this goal waypoint
   pBot.wpt_goal_type = WPT_GOAL_NONE;
}


static qboolean BotHeadTowardWaypointCheckUnderwaterExit(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // test special case of bot underwater and close to surface...
   if (!pBot.b_in_water)
      return FALSE;

   // already following route out of water
   if (BotIsLeavingWater(pBot))
      return FALSE;

   Vector v_src, v_dest;
   TraceResult tr;
   int contents;

   // trace a line straight up 100 units...
   v_src = pEdict->v.origin;
   v_dest = v_src;
   v_dest.z = v_dest.z + 100.0;

   // trace a line to destination...
   UTIL_TraceMove( v_src, v_dest, ignore_monsters,
                   pEdict->v.pContainingEntity, &tr );

   if (tr.flFraction <= 0.999999f)
      return FALSE;

   // find out what the contents is of the end of the trace...
   contents = POINT_CONTENTS( tr.vecEndPos );

   // check if the trace endpoint is in open space...
   if (contents != CONTENTS_EMPTY)
      return FALSE;

   // find the nearest visible waypoint
   int i = WaypointFindNearest(tr.vecEndPos, pEdict, 100);

   if (i == -1)
      return FALSE;

   BotSetWaypoint(pBot, i);

   // keep trying to exit water for next 3 seconds
   pBot.f_exit_water_time = gpGlobals->time + 3.0;

   return TRUE;
}


static qboolean BotHeadTowardWaypointFindNextRoute(bot_t &pBot, qboolean waypoint_found)
{
   int i;

   // if the bot doesn't have a goal waypoint then pick one...
   if ((pBot.waypoint_goal == -1 || (pBot.pBotEnemy != NULL && !BotIsLeavingWater(pBot))) &&
       (pBot.f_waypoint_goal_time < gpGlobals->time))
   {
      // tracking something, pick goal much more often
      if (pBot.pBotEnemy != NULL)
         pBot.f_waypoint_goal_time = gpGlobals->time + 0.5;
      else // don't pick a goal more often than every 120 seconds...
         pBot.f_waypoint_goal_time = gpGlobals->time + 120.0;

      BotFindWaypointGoal(pBot);
   }

   // check if the bot has a goal waypoint...
   if (pBot.waypoint_goal != -1)
   {
      // get the next waypoint to reach goal...
      i = WaypointRouteFromTo(pBot.curr_waypoint_index, pBot.waypoint_goal);

      i = BotJumpSelectRoute(pBot, i);

      if (i != WAYPOINT_UNREACHABLE && (BotIsAvoidingLift(pBot, i) || BotIsAvoidingTeleport(pBot, i)))
      {
         if (BotIsLeavingWater(pBot))
            BotDelayLeavingWater(pBot, BOT_MAX_WATER_TIME);

         BotClearGoal(pBot);
         i = WAYPOINT_UNREACHABLE;
      }

      if (i != WAYPOINT_UNREACHABLE)  // can we get to the goal from here?
      {
         waypoint_found = TRUE;

         // bot that stays at the goal, trying to climb out of water, does not get more time
         if (i != pBot.curr_waypoint_index)
         {
            // save current waypoint origin before switching (for narrow path steering)
            if (pBot.curr_waypoint_index >= 0)
               pBot.v_prev_waypoint_origin = waypoints[pBot.curr_waypoint_index].origin;

            pBot.curr_waypoint_index = i;

            pBot.f_waypoint_time = gpGlobals->time;
         }
      }
   }

   if (waypoint_found == FALSE)
   {
      int index = 4;
      qboolean status;

      // try to find the next waypoint
      while (((status = BotFindWaypoint( pBot )) == FALSE) &&
             (index > 0))
      {
         // if waypoint not found, clear oldest prevous index and try again

         pBot.prev_waypoint_index[index] = -1;
         index--;
      }

      if (status == FALSE)
      {
         pBot.curr_waypoint_index = -1;  // indicate no waypoint found

         // clear all previous waypoints...
         for (index=0; index < 5; index++)
            pBot.prev_waypoint_index[index] = -1;

         return FALSE;
      }
   }

   return TRUE;
}


// Bot was shooting, getting an item or something else for a while. That time is not for getting to the waypoint.
static void BotHeadTowardWaypoint_SkipOtherTime( bot_t &pBot )
{
   float last_time = pBot.f_waypoint_heading_time;

   pBot.f_waypoint_heading_time = gpGlobals->time;

   if (gpGlobals->time - last_time < 0.2f)
      return;

   pBot.prev_waypoint_distance = 0.0f;

   // waypoints are not used either for a moment after getting stuck
   last_time = fmaxf(last_time, pBot.f_look_for_waypoint_time);
   if (last_time < gpGlobals->time)
      pBot.f_waypoint_time = fminf(pBot.f_waypoint_time + gpGlobals->time - last_time, gpGlobals->time);
}


static void BotHeadTowardWaypoint_CheckTimeout( bot_t &pBot )
{
   // check if the bot has been trying to get to this waypoint for a while...
   if ((pBot.f_waypoint_time + 5.0) < gpGlobals->time)
   {
      if (pBot.curr_waypoint_index != -1 || pBot.waypoint_goal != -1)
      {
         BotTrace(pBot, "nav timeout: wpt=%d goal=%d", pBot.curr_waypoint_index, pBot.waypoint_goal);
         BotStatsNavTimeout(pBot);
      }

      BotGiveUpTeleport(pBot);

      if (BotIsLeavingWater(pBot))
         BotDelayLeavingWater(pBot, BOT_MAX_WATER_TIME);

      pBot.curr_waypoint_index = -1;  // forget about this waypoint
      BotClearGoal(pBot);  // also forget about a goal
   }

   // no goal, no goal time
   if ((pBot.waypoint_goal == -1) && (pBot.f_waypoint_goal_time > gpGlobals->time + 2) &&
       (pBot.f_waypoint_goal_time != 0.0))
      pBot.f_waypoint_goal_time = 0.0;
}


static qboolean BotHeadTowardWaypoint_HandleTouchpoint( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;
   qboolean waypoint_found = FALSE;

   pBot.prev_waypoint_distance = 0.0;

   // reeval our goal
   BotEvaluateGoal( pBot );

   // check if the next waypoint is a jump waypoint...
   if (waypoints[pBot.curr_waypoint_index].flags & W_FL_JUMP)
   {
      pEdict->v.button |= IN_JUMP;  // jump here
   }

   BotHeadTowardWaypointHandleGoalReached(pBot);

   if (BotHeadTowardWaypointCheckUnderwaterExit(pBot))
      waypoint_found = TRUE;

   if (!BotHeadTowardWaypointFindNextRoute(pBot, waypoint_found))
      return FALSE;

   return TRUE;
}


static void BotHeadTowardWaypoint_DetectLadder( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   // check if the next waypoint is on a ladder AND
   // the bot it not currently on a ladder...
   // (swimming bot can reach ladder from any height)
   if ((waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER) && !pBot.b_on_ladder && !pBot.b_in_water)
   {
      // if it's origin is lower than the bot...
      if (waypoints[pBot.curr_waypoint_index].origin.z < pEdict->v.origin.z)
      {
         pBot.waypoint_top_of_ladder = TRUE;
      }
   }
   else
   {
      pBot.waypoint_top_of_ladder = FALSE;
   }
}


// Check if the bot is on narrow geometry by tracing laterally for drop-offs.
// Traces perpendicular to the path direction (toward current waypoint).
static void BotCheckNarrowPath( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   // skip if on ladder, in water, or no waypoint
   if (pBot.b_on_ladder || pBot.b_in_water || pBot.curr_waypoint_index == -1)
   {
      pBot.b_narrow_path = FALSE;
      return;
   }

   // path direction (2D)
   Vector v_path = waypoints[pBot.curr_waypoint_index].origin - pEdict->v.origin;
   v_path.z = 0;
   float path_len = v_path.Length();
   if (path_len < 1.0f)
   {
      pBot.b_narrow_path = FALSE;
      return;
   }
   v_path = v_path * (1.0f / path_len);

   // perpendicular (right vector in 2D)
   Vector v_right = Vector(v_path.y, -v_path.x, 0);

   // trace down to find ground
   TraceResult tr;
   Vector v_ground;

   UTIL_TraceDuck(pEdict->v.origin, pEdict->v.origin - Vector(0, 0, 36),
                  dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);
   v_ground = tr.vecEndPos;
   v_ground.z += 1.0f;

   // trace right 48 units from ground level
   Vector v_right_pos = v_ground + v_right * 48;
   UTIL_TraceDuck(v_ground, v_right_pos, dont_ignore_monsters,
                  pEdict->v.pContainingEntity, &tr);

   qboolean right_open = (tr.flFraction > 0.99f);
   qboolean right_drop = FALSE;

   if (right_open)
   {
      // check for drop-off on right
      UTIL_TraceDuck(v_right_pos, v_right_pos - Vector(0, 0, 47),
                     dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);
      right_drop = (tr.flFraction > 0.99f);
   }

   // trace left 48 units from ground level
   Vector v_left_pos = v_ground - v_right * 48;
   UTIL_TraceDuck(v_ground, v_left_pos, dont_ignore_monsters,
                  pEdict->v.pContainingEntity, &tr);

   qboolean left_open = (tr.flFraction > 0.99f);
   qboolean left_drop = FALSE;

   if (left_open)
   {
      // check for drop-off on left
      UTIL_TraceDuck(v_left_pos, v_left_pos - Vector(0, 0, 47),
                     dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);
      left_drop = (tr.flFraction > 0.99f);
   }

   qboolean was_narrow = pBot.b_narrow_path;
   pBot.b_narrow_path = (right_drop || left_drop);

   if (pBot.b_narrow_path && !was_narrow)
      BotTrace(pBot, "narrow: enter wpt=%d", pBot.curr_waypoint_index);
   else if (!pBot.b_narrow_path && was_narrow)
      BotTrace(pBot, "narrow: leave wpt=%d", pBot.curr_waypoint_index);
}


static void BotHeadTowardWaypoint_UpdateViewAngles( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   // keep turning towards the waypoint...

   Vector v_direction = waypoints[pBot.curr_waypoint_index].origin - pEdict->v.origin;

   // get below (or above) the ladder waypoint first, otherwise bot surfaces next to the ladder
   if (BotIsSwimmingToLadder(pBot) && v_direction.Make2D().Length() > 8.0f)
      v_direction.z = 0;

   // narrow path: follow the path line (prev_wpt -> curr_wpt) instead of aiming directly
   if (pBot.b_narrow_path && !pBot.v_prev_waypoint_origin.is_zero_vector())
   {
      Vector v_path = waypoints[pBot.curr_waypoint_index].origin - pBot.v_prev_waypoint_origin;
      float path_len = v_path.Length();

      if (path_len > 1.0f)
      {
         Vector v_path_dir = v_path * (1.0f / path_len);

         // project bot position onto the path line
         Vector v_bot_offset = pEdict->v.origin - pBot.v_prev_waypoint_origin;
         float along = DotProduct(v_bot_offset, v_path_dir);

         // aim at a point 64 units ahead on the path line
         float aim_along = along + 64.0f;
         if (aim_along > path_len)
            aim_along = path_len;

         Vector v_aim = pBot.v_prev_waypoint_origin + v_path_dir * aim_along;
         v_direction = v_aim - pEdict->v.origin;
      }
   }

   Vector v_angles = UTIL_VecToAngles(v_direction);

   // if the bot is NOT on a ladder, change the yaw...
   if (!pBot.b_on_ladder)
   {
      pEdict->v.idealpitch = -v_angles.x;
      BotFixIdealPitch(pEdict);

      pEdict->v.ideal_yaw = v_angles.y;
      BotFixIdealYaw(pEdict);
   }
}


qboolean BotHeadTowardWaypoint( bot_t &pBot )
{
   BotHeadTowardWaypoint_SkipOtherTime(pBot);
   BotHeadTowardWaypoint_CheckTimeout(pBot);

   // find new waypoint for sound we are tracking
   if(pBot.wpt_goal_type == WPT_GOAL_TRACK_SOUND)
   {
      BotUpdateTrackSoundGoal(pBot);
   }
   else
   {
      BotCheckInterruptGoalForSound(pBot);
   }

   // check if we need to find a waypoint...
   if (pBot.curr_waypoint_index == -1)
   {
      if (!BotHeadTowardWaypointFindInitial(pBot))
         return FALSE;
   }
   else
   {
      BotHeadTowardWaypointTryLongjump(pBot);

      if (!BotHeadTowardWaypointCheckVisibility(pBot))
         return FALSE;
   }

   qboolean touching = BotHeadTowardWaypointCalcTouching(pBot);

   if (touching)
   {
      if (!BotHeadTowardWaypoint_HandleTouchpoint(pBot))
         return FALSE;
   }

   BotHeadTowardWaypoint_DetectLadder(pBot);

   BotCheckNarrowPath(pBot);

   BotHeadTowardWaypoint_UpdateViewAngles(pBot);

   BotClimbOutOfWater(pBot);
   BotSlowDownInWaterTurn(pBot);

   // goal was just reached, get the item before going to the next waypoint
   if (pBot.pBotPickupItem != NULL && !pBot.b_in_water)
      BotTurnToItem(pBot);
   // there might be no room for wider turn before falling back
   else if (BotIsLeavingLadder(pBot))
   {
      const Vector &v_origin = pBot.pEdict->v.origin;
      Vector v_offset = waypoints[pBot.curr_waypoint_index].origin - v_origin;

      v_offset.z = 0;
      if (v_offset.Length() > LADDER_STEP_DISTANCE)
         v_offset = v_offset.Normalize() * LADDER_STEP_DISTANCE;
      BotSlowDownInTurn(pBot, v_origin + v_offset);
   }
   else if (waypoints[pBot.curr_waypoint_index].flags & W_FL_LIFT_START)
      BotSlowDownBeforeLift(pBot);
   else if (pBot.curr_waypoint_index == pBot.waypoint_goal || BotIsAtLadderFoot(pBot))
      BotSlowDownInTurn(pBot, waypoints[pBot.curr_waypoint_index].origin);

   return TRUE;
}


static qboolean BoxesTouch(const edict_t *pEntity, const Vector &v_min, const Vector &v_max)
{
   return pEntity->v.absmin.x <= v_max.x && pEntity->v.absmax.x >= v_min.x &&
          pEntity->v.absmin.y <= v_max.y && pEntity->v.absmax.y >= v_min.y &&
          pEntity->v.absmin.z <= v_max.z && pEntity->v.absmax.z >= v_min.z;
}


// Find ladder surface that bot is climbing, the same way as player movement code does.
static edict_t *BotOnLadderGetSurface(bot_t &pBot, Vector &v_normal, Vector &v_center)
{
   edict_t *pEdict = pBot.pEdict;
   edict_t *pLadder = NULL;

   while (!FNullEnt(pLadder = UTIL_FindEntityByClassname(pLadder, "func_ladder")))
   {
      if (!BoxesTouch(pLadder, pEdict->v.absmin, pEdict->v.absmax))
         continue;

      TraceResult tr;

      v_center = VecBModelOrigin(pLadder);
      g_engfuncs.pfnTraceModel(pEdict->v.origin, v_center, point_hull, pLadder, &tr);

      v_normal = tr.vecPlaneNormal;
      v_normal.z = 0;

      if (tr.flFraction < 1.0f && v_normal.Length() > 0.5f)
      {
         v_normal = v_normal.Normalize();
         return pLadder;
      }
   }

   return NULL;
}


// Direction where player on ladder is trying to go.
static int LadderPlayerDirection(const edict_t *pPlayer)
{
   int index = UTIL_GetBotIndex(pPlayer);

   if (index != -1)
      return bots[index].ladder_dir;

   if (fabs(pPlayer->v.velocity.z) < 20.0f)
      return LADDER_UNKNOWN;

   return (pPlayer->v.velocity.z > 0.0f) ? LADDER_UP : LADDER_DOWN;
}


static qboolean LadderIsNarrow(const edict_t *pLadder)
{
   return pLadder == NULL || fmaxf(pLadder->v.absmax.x - pLadder->v.absmin.x, pLadder->v.absmax.y - pLadder->v.absmin.y) <= LADDER_NARROW_WIDTH;
}


// Is someone on the ladder coming towards bot that goes to this direction?
static qboolean LadderHasOncoming(const bot_t &pBot, const edict_t *pLadder, int direction, float distance)
{
   if (FNullEnt(pLadder) || !LadderIsNarrow(pLadder))
      return FALSE;

   for (int i = 1; i <= gpGlobals->maxClients; i++)
   {
      edict_t *pPlayer = INDEXENT(i);

      if (FNullEnt(pPlayer) || pPlayer->free || pPlayer == pBot.pEdict || !IsAlive(pPlayer) || pPlayer->v.movetype != MOVETYPE_FLY)
         continue;

      const float height = pPlayer->v.origin.z - pBot.pEdict->v.origin.z;

      if (height * (direction == LADDER_UP ? 1.0f : -1.0f) <= 0.0f || fabs(height) > distance ||
          LadderPlayerDirection(pPlayer) != (direction == LADDER_UP ? LADDER_DOWN : LADDER_UP))
         continue;

      if (BoxesTouch(pLadder, pPlayer->v.absmin, pPlayer->v.absmax))
         return TRUE;
   }

   return FALSE;
}


static qboolean BotOnLadderIsBlocked(bot_t &pBot, float moved_distance)
{
   return (moved_distance <= 1.0f) && (fabs(pBot.f_prev_speed) >= 1.0f);
}


static qboolean BotOnLadderIsLeavingToDuct(const bot_t &pBot)
{
   return pBot.curr_waypoint_index != -1 && (waypoints[pBot.curr_waypoint_index].flags & (W_FL_CROUCH | W_FL_LADDER)) == W_FL_CROUCH;
}


// Where bot is heading, returns FALSE when bot does not have any target.
static qboolean BotOnLadderGetTarget(bot_t &pBot, Vector &v_target, qboolean &on_ladder)
{
   // item in duct can be reached only after getting there ducked
   if (!BotOnLadderIsLeavingToDuct(pBot) && !FNullEnt(pBot.pBotPickupItem) && !(pBot.pBotPickupItem->v.effects & EF_NODRAW))
   {
      // item is on the floor, use origin of bot standing next to it
      v_target = UTIL_GetOrigin(pBot.pBotPickupItem) + Vector(0, 0, 36);
      on_ladder = FALSE;
      return TRUE;
   }

   if (pBot.curr_waypoint_index == -1)
      return FALSE;

   v_target = waypoints[pBot.curr_waypoint_index].origin;
   on_ladder = (waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER) != 0;
   return TRUE;
}


// Duct at the end of ladder has room only for ducked bot. Climbing ducked is slow, so duck only near the duct.
static qboolean BotOnLadderNeedsToDuck(const bot_t &pBot, const Vector &v_target)
{
   return BotOnLadderIsLeavingToDuct(pBot) && fabs(v_target.z - pBot.pEdict->v.origin.z) < LADDER_DUCK_DISTANCE;
}


static int BotOnLadderHull(const bot_t &pBot)
{
   const edict_t *pEdict = pBot.pEdict;

   return (FBitSet(pEdict->v.flags, FL_DUCKING) || FBitSet(pEdict->v.button, IN_DUCK)) ? head_hull : human_hull;
}


// Is there floor for bot that moves this way from the ladder?
static qboolean BotOnLadderHasFloor(const bot_t &pBot, const Vector &v_origin, const Vector &v_dir, float distance)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_dest = v_origin + v_dir * distance;
   const int hull = BotOnLadderHull(pBot);
   TraceResult tr;

   UTIL_TraceHull(v_origin, v_dest, ignore_monsters, hull, pEdict->v.pContainingEntity, &tr);
   if (tr.fStartSolid || tr.flFraction < 1.0f)
      return FALSE;

   UTIL_TraceHull(v_dest, v_dest - Vector(0, 0, 48), ignore_monsters, hull, pEdict->v.pContainingEntity, &tr);
   return !tr.fStartSolid && tr.flFraction < 1.0f && tr.vecPlaneNormal.z >= 0.7f;
}


// Walking straight away from ladder only moves bot down along it.
static qboolean BotOnLadderNeedsToJump(const Vector &v_dir, const Vector &v_normal)
{
   const float away = DotProduct(v_dir, v_normal);

   return away > LADDER_JUMP_DISTANCE || away > 0.7f * v_dir.Length();
}


// Direction to step off the ladder, returns FALSE when there is no floor near the ladder on the way to target.
// Bot can move freely along the ladder, but jump takes it straight away from it.
static qboolean BotOnLadderFindStepDirection(const bot_t &pBot, edict_t *pLadder, const Vector &v_origin, const Vector &v_normal, const Vector &v_target, Vector &v_step)
{
   Vector v_dir = v_target - v_origin;
   v_dir.z = 0;
   v_step = v_dir;

   if (pLadder == NULL || v_dir.Length() < 1.0f)
      return FALSE;

   if (!BotOnLadderNeedsToJump(v_dir, v_normal) && BotOnLadderHasFloor(pBot, v_origin, v_dir.Normalize(), fminf(v_dir.Length(), LADDER_STEP_DISTANCE)))
      return TRUE;

   const Vector v_side(-v_normal.y, v_normal.x, 0);
   const Vector dirs[4] = { v_side, -v_side, v_normal, -v_normal };
   const Vector v_size = pLadder->v.absmax - pLadder->v.absmin;
   const float half_width = (fabs(v_side.x) * v_size.x + fabs(v_side.y) * v_size.y) / 2.0f;
   float best = 0.0f;

   // floor on the opposite side from target does not help
   for (int i = 0; i < 4; i++)
   {
      float score = DotProduct(dirs[i], v_dir);

      if (score <= best)
         continue;

      qboolean has_floor = BotOnLadderHasFloor(pBot, v_origin, dirs[i], LADDER_STEP_DISTANCE);

      // beside a wide ladder
      if (!has_floor && i < 2)
      {
         float to_edge = half_width - DotProduct(v_origin - VecBModelOrigin(pLadder), dirs[i]);

         has_floor = to_edge > 0.0f && BotOnLadderHasFloor(pBot, v_origin, dirs[i], to_edge + LADDER_STEP_DISTANCE);
      }

      if (has_floor)
      {
         best = score;
         v_step = dirs[i] * LADDER_STEP_DISTANCE;
      }
   }

   return best > 0.0f;
}


enum { LADDER_WAY_BLOCKED, LADDER_WAY_OVER_GAP, LADDER_WAY_TO_FLOOR };

// What bot finds when it leaves the ladder at this height, and direction to go there.
static int BotOnLadderFindWayOff(const bot_t &pBot, edict_t *pLadder, const Vector &v_origin, const Vector &v_normal, const Vector &v_floor, Vector &v_dir)
{
   // over the end of the ladder?
   const float half_height = (BotOnLadderHull(pBot) == head_hull) ? 18.0f : 36.0f;

   if (v_origin.z - half_height > pLadder->v.absmax.z)
      return LADDER_WAY_BLOCKED;

   if (BotOnLadderFindStepDirection(pBot, pLadder, v_origin, v_normal, v_floor, v_dir))
      return LADDER_WAY_TO_FLOOR;

   if (v_dir.Length() < 1.0f)
      return LADDER_WAY_BLOCKED;

   // floor might be behind a wide gap
   const Vector v_move = BotOnLadderNeedsToJump(v_dir, v_normal) ? v_normal : v_dir.Normalize();
   TraceResult tr;

   UTIL_TraceHull(v_origin, v_origin + v_move * LADDER_STEP_DISTANCE, ignore_monsters, BotOnLadderHull(pBot), pBot.pEdict->v.pContainingEntity, &tr);
   return (!tr.fStartSolid && tr.flFraction >= 1.0f) ? LADDER_WAY_OVER_GAP : LADDER_WAY_BLOCKED;
}


struct ladder_exit_t
{
   float climb;    // how much to climb up first (or down when negative), zero when bot can leave the ladder here
   Vector v_dir;   // where to go from the ladder
};

// Wall of the ladder is between bot and the target. Way there starts from the foot, straight away from ladder.
static void BotOnLadderFindWayAround(const bot_t &pBot, const edict_t *pLadder, const Vector &v_normal, const Vector &v_floor, ladder_exit_t &way_off)
{
   const edict_t *pEdict = pBot.pEdict;
   const Vector &v_origin = pEdict->v.origin;
   const float depth = fmaxf(0.0f, v_origin.z - pLadder->v.absmin.z) + 48.0f;
   TraceResult tr;

   if (BotOnLadderIsLeavingToDuct(pBot))
      return;

   // bot shoots its way through
   const Vector v_exit(v_origin.x, v_origin.y, v_floor.z);

   UTIL_TraceHull(v_exit, v_floor, ignore_monsters, BotOnLadderHull(pBot), pEdict->v.pContainingEntity, &tr);
   if (tr.flFraction < 1.0f && BotCanShootBreakable(tr.pHit))
      return;

   // from the upper floor there is no way around at the foot
   UTIL_TraceHull(v_origin, v_origin - Vector(0, 0, depth), ignore_monsters, BotOnLadderHull(pBot), pEdict->v.pContainingEntity, &tr);
   if (tr.fStartSolid || tr.flFraction >= 1.0f || fabs(v_floor.z - tr.vecEndPos.z) > SAME_FLOOR_HEIGHT ||
       !BotOnLadderHasFloor(pBot, tr.vecEndPos, v_normal, LADDER_STEP_DISTANCE))
      return;

   const float below = v_origin.z - tr.vecEndPos.z;

   way_off.climb = (below > 8.0f) ? -below : 0.0f;
   way_off.v_dir = v_normal * LADDER_STEP_DISTANCE;
}


// How bot gets from the ladder to the floor.
static ladder_exit_t BotOnLadderFindExit(const bot_t &pBot, edict_t *pLadder, const Vector &v_normal, const Vector &v_floor)
{
   const Vector &v_origin = pBot.pEdict->v.origin;
   const float height = v_floor.z - v_origin.z;
   ladder_exit_t way_off;

   way_off.climb = height;
   way_off.v_dir = v_floor - v_origin;
   way_off.v_dir.z = 0;

   // bot cannot step up from the ladder, but in water it can swim down
   if (height > 8.0f || (height < -32.0f && !pBot.b_in_water))
      return way_off;

   way_off.climb = (height > 4.0f) ? height : 0.0f;

   if (pLadder == NULL || pBot.b_in_water)
      return way_off;

   if (pBot.b_on_ground)
   {
      if (way_off.v_dir.Length() >= 1.0f && !BotOnLadderHasFloor(pBot, v_origin, way_off.v_dir.Normalize(), fminf(way_off.v_dir.Length(), LADDER_STEP_DISTANCE)))
         BotOnLadderFindWayAround(pBot, pLadder, v_normal, v_floor, way_off);
      return way_off;
   }

   BotOnLadderFindStepDirection(pBot, pLadder, v_origin, v_normal, v_floor, way_off.v_dir);

   // how much bot climbs before it can decide again
   const float step = LADDER_CLIMB_SPEED * pBot.f_frame_time;
   int best = LADDER_WAY_BLOCKED;

   // Bot falls before it is over the edge, so leave as much above the floor as ladder and ceiling of the way off allow.
   for (float above = LADDER_STEP_HEIGHT; above >= 0.0f && best != LADDER_WAY_TO_FLOOR; above -= 4.0f)
   {
      const Vector v_exit(v_origin.x, v_origin.y, v_floor.z + above);
      const float climb = v_exit.z - v_origin.z;
      Vector v_dir;
      int way = BotOnLadderFindWayOff(pBot, pLadder, v_exit, v_normal, v_floor, v_dir);

      if (way <= best)
         continue;

      best = way;
      way_off.climb = climb;
      way_off.v_dir = v_dir;

      // leave here when bot is high enough, or would climb past the way off
      if ((climb <= 2.0f || (height <= 0.0f && climb < step && BotOnLadderFindWayOff(pBot, pLadder, v_origin + Vector(0, 0, step), v_normal, v_floor, v_dir) != way)) &&
          BotOnLadderFindWayOff(pBot, pLadder, v_origin, v_normal, v_floor, v_dir) == way)
      {
         way_off.climb = 0.0f;
         way_off.v_dir = v_dir;
      }
   }

   if (best == LADDER_WAY_BLOCKED)
      BotOnLadderFindWayAround(pBot, pLadder, v_normal, v_floor, way_off);

   return way_off;
}


void BotJumpOffLadder(bot_t &pBot)
{
   pBot.pEdict->v.button |= IN_JUMP;
   pBot.f_ladder_jump_time = gpGlobals->time;
}


static void BotOnLadderLeave(bot_t &pBot, edict_t *pLadder, const Vector &v_normal, Vector v_dir)
{
   edict_t *pEdict = pBot.pEdict;

   // target is right above or below the bot, any way out of there will do
   if (v_dir.Length() < 1.0f)
      v_dir = v_normal * LADDER_STEP_DISTANCE;

   pEdict->v.ideal_yaw = UTIL_VecToAngles(v_dir).y;
   BotFixIdealYaw(pEdict);
   pEdict->v.idealpitch = 0;
   pEdict->v.v_angle.x = 0;

   if (BotOnLadderNeedsToJump(v_dir, v_normal))
      BotJumpOffLadder(pBot);
   // moving forward would still climb the ladder when facing it
   else if (pLadder != NULL && !pBot.b_on_ground && DotProduct(UTIL_AnglesToForward(Vector(0, pEdict->v.v_angle.y, 0)), v_dir.Normalize()) < 0.7f)
      return;
   else
      pEdict->v.button |= IN_FORWARD;
}


// Openings are centered on ladders, bot hanging at the side gets caught by the edges.
static void BotOnLadderAlign(bot_t &pBot, const Vector &v_normal, const Vector &v_center)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_right = UTIL_AnglesToRight(Vector(0, pEdict->v.v_angle.y, 0));

   // at floor, sliding before facing the ladder (or having back to it) can move bot off the ladder.
   if (pBot.b_on_ground && fabs(DotProduct(v_right, v_normal)) > LADDER_ALIGN_MAX_TURN)
      return;

   Vector v_side = v_center - pEdict->v.origin;

   v_side.z = 0;
   v_side = v_side - v_normal * DotProduct(v_side, v_normal);

   const float side = DotProduct(v_side, v_right);

   // moves 200 units in a second, more than half of the step would go back and forth
   const float tolerance = fmaxf(4.0f, 100.0f * pBot.f_frame_time);

   if (side > tolerance)
      pEdict->v.button |= IN_MOVERIGHT;
   else if (side < -tolerance)
      pEdict->v.button |= IN_MOVELEFT;
}


// Bot cannot move. When others are in the way, the one coming down goes first.
static void BotOnLadderBlocked(bot_t &pBot, const edict_t *pLadder)
{
   edict_t *pEdict = pBot.pEdict;
   const qboolean up = (pBot.ladder_dir == LADDER_UP);
   TraceResult tr;

   // at the foot of ladder, waiting for a way out
   if (!up && LadderHasOncoming(pBot, pLadder, LADDER_UP, LADDER_GIVE_WAY_DISTANCE))
      return;

   UTIL_TraceHull(pEdict->v.origin, pEdict->v.origin + Vector(0, 0, up ? 16 : -16), dont_ignore_monsters, BotOnLadderHull(pBot), pEdict, &tr);

   if (LadderIsNarrow(pLadder) && tr.flFraction < 1.0f && !FNullEnt(tr.pHit) && FBitSet(tr.pHit->v.flags, FL_CLIENT) && tr.pHit->v.movetype == MOVETYPE_FLY)
   {
      const int direction = LadderPlayerDirection(tr.pHit);

      // going to the same direction, or giving way soon
      if (direction == pBot.ladder_dir || (direction == LADDER_UP && !up))
         return;
   }

   // go the other way for a while
   BotTrace(pBot, "ladder: stuck, %s wpt=%d", up ? "up->down" : "down->up", pBot.curr_waypoint_index);

   pBot.ladder_dir = up ? LADDER_DOWN : LADDER_UP;
   pBot.f_ladder_blocked_time = gpGlobals->time + RANDOM_FLOAT2(0.5, 1.5);
}


// Is bot standing on the upper floor, with the ladder between it and the way down?
static qboolean BotIsBehindLadderTop(const bot_t &pBot, const edict_t *pLadder, const Vector &v_normal)
{
   edict_t *pEdict = pBot.pEdict;
   const int hull = BotOnLadderHull(pBot);
   const float half_height = (hull == head_hull) ? 18.0f : 36.0f;
   const Vector &v_origin = pEdict->v.origin;
   const float rise = pLadder->v.absmax.z + half_height + 2.0f - v_origin.z;
   TraceResult tr;

   if (rise > 48.0f || !BotOnLadderHasFloor(pBot, v_origin, v_normal, LADDER_STEP_DISTANCE))
      return FALSE;

   const Vector v_above = v_origin + Vector(0, 0, rise);
   const Vector v_over = v_above - v_normal * 48.0f;

   UTIL_TraceHull(v_above, v_over, ignore_monsters, hull, pEdict->v.pContainingEntity, &tr);
   if (tr.fStartSolid || tr.flFraction < 1.0f)
      return FALSE;

   UTIL_TraceHull(v_over, v_over - Vector(0, 0, rise + 48.0f), ignore_monsters, hull, pEdict->v.pContainingEntity, &tr);
   return tr.flFraction >= 1.0f;
}


static void BotOnLadderMove(bot_t &pBot, edict_t *pLadder, float climb, const Vector &v_normal, const Vector &v_center, float moved_distance)
{
   edict_t *pEdict = pBot.pEdict;

   // stay out of the way until the other one is off the ladder
   if (pBot.f_ladder_blocked_time > gpGlobals->time && pBot.ladder_dir == LADDER_DOWN &&
       LadderHasOncoming(pBot, pLadder, LADDER_UP, LADDER_GIVE_WAY_DISTANCE))
      pBot.f_ladder_blocked_time = fmaxf(pBot.f_ladder_blocked_time, gpGlobals->time + 0.3f);

   if (pBot.f_ladder_blocked_time <= gpGlobals->time && climb != 0.0f)
      pBot.ladder_dir = (climb > 0.0f) ? LADDER_UP : LADDER_DOWN;

   // the bot hasn't picked a direction yet, try going up...
   if (pBot.ladder_dir == LADDER_UNKNOWN)
      pBot.ladder_dir = LADDER_UP;
   else if (BotOnLadderIsBlocked(pBot, moved_distance))
      BotOnLadderBlocked(pBot, pLadder);

   // game pushes player who walks away from ladder on floor off from it, climb over the top instead
   const qboolean face_ladder = pBot.ladder_dir == LADDER_UP ||
      (!v_normal.is_zero_vector() && BotIsBehindLadderTop(pBot, pLadder, v_normal));

   pEdict->v.v_angle.x = face_ladder ? -60 : 60;
   pEdict->v.idealpitch = pEdict->v.v_angle.x;

   // facing away from the ladder is faster way down and gets bot off the ladder at the bottom
   if (!v_normal.is_zero_vector())
   {
      pEdict->v.ideal_yaw = UTIL_VecToAngles(face_ladder ? -v_normal : v_normal).y;
      BotFixIdealYaw(pEdict);

      BotOnLadderAlign(pBot, v_normal, v_center);
   }
   else
      pEdict->v.ideal_yaw = pEdict->v.v_angle.y;

   // move forward (i.e. in the direction the bot is looking, up or down)
   pEdict->v.button |= IN_FORWARD;
}


// Which way the route goes from the ladder waypoint where bot is heading?
static int BotLadderRouteDirection(const bot_t &pBot)
{
   int last = pBot.curr_waypoint_index;  // on the ladder, or next to it when there is only one on the ladder

   for (int i = 0; i < 16 && pBot.waypoint_goal != -1 && last != pBot.waypoint_goal; i++)
   {
      const int next = WaypointRouteFromTo(last, pBot.waypoint_goal);

      if (next == WAYPOINT_UNREACHABLE || (last != pBot.curr_waypoint_index && !(waypoints[next].flags & W_FL_LADDER)))
         break;

      last = next;

      if (!(waypoints[last].flags & W_FL_LADDER))
         break;
   }

   return (waypoints[last].origin.z > pBot.pEdict->v.origin.z) ? LADDER_UP : LADDER_DOWN;
}


// Back off from the end of the ladder, straight away or to a side. Returns FALSE when there is no room.
static qboolean BotMakeRoomAtLadder(bot_t &pBot, const Vector &v_away)
{
   edict_t *pEdict = pBot.pEdict;
   const Vector v_side(-v_away.y, v_away.x, 0);
   const int hull = BotOnLadderHull(pBot);
   const Vector dirs[5] = { v_away, (v_away + v_side).Normalize(), (v_away - v_side).Normalize(), v_side, -v_side };

   for (int i = 0; i < 5; i++)
   {
      const Vector v_place = pEdict->v.origin + dirs[i] * 32.0f;
      TraceResult tr;

      UTIL_TraceHull(pEdict->v.origin, v_place, dont_ignore_monsters, hull, pEdict, &tr);
      if (tr.fStartSolid || tr.flFraction < 1.0f)
         continue;

      UTIL_TraceHull(v_place, v_place - Vector(0, 0, 20), ignore_monsters, hull, pEdict, &tr);
      if (tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f)
         continue;

      // walk there forwards or backwards, whichever needs less turning
      const float facing = DotProduct(UTIL_AnglesToForward(Vector(0, pEdict->v.v_angle.y, 0)), dirs[i]);

      pEdict->v.ideal_yaw = UTIL_VecToAngles((facing > 0.0f) ? dirs[i] : -dirs[i]).y;
      BotFixIdealYaw(pEdict);

      if (fabs(facing) >= 0.7f)
         pBot.f_move_speed = (facing > 0.0f) ? pBot.f_max_speed : -pBot.f_max_speed;
      pBot.b_not_maxspeed = FALSE;
      return TRUE;
   }

   return FALSE;
}


static edict_t *FindLadderAtWaypoint(int index)
{
   const Vector &v_waypoint = waypoints[index].origin;
   const Vector v_reach(24, 24, 36);
   edict_t *pLadder = NULL;

   while (!FNullEnt(pLadder = UTIL_FindEntityByClassname(pLadder, "func_ladder")))
      if (BoxesTouch(pLadder, v_waypoint - v_reach, v_waypoint + v_reach))
         break;

   return pLadder;
}


// Is bot over the end of the ladder where it is going?
qboolean BotIsAboveLadder(const bot_t &pBot)
{
   const edict_t *pLadder = FindLadderAtWaypoint(pBot.curr_waypoint_index);

   return !FNullEnt(pLadder) && pBot.pEdict->v.origin.z + pBot.pEdict->v.mins.z >= pLadder->v.absmax.z;
}


// Horizontal way to the nearest part of the ladder where bot is going, zero when there is none.
Vector BotOffsetToLadder(const bot_t &pBot)
{
   const edict_t *pLadder = FindLadderAtWaypoint(pBot.curr_waypoint_index);
   const Vector &v_origin = pBot.pEdict->v.origin;

   if (FNullEnt(pLadder))
      return Vector(0, 0, 0);

   return Vector(fminf(fmaxf(v_origin.x, pLadder->v.absmin.x), pLadder->v.absmax.x) - v_origin.x,
                 fminf(fmaxf(v_origin.y, pLadder->v.absmin.y), pLadder->v.absmax.y) - v_origin.y, 0);
}


// Let others off the ladder before getting on it, there is no room to pass.
qboolean BotWaitForLadder(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   const Vector &v_waypoint = waypoints[pBot.curr_waypoint_index].origin;
   Vector v_away = pEdict->v.origin - v_waypoint;

   v_away.z = 0;

   if (pBot.b_on_ladder || !pBot.b_on_ground || pBot.pBotEnemy != NULL || v_away.Length() > LADDER_WAIT_DISTANCE + 32.0f)
      return FALSE;

   edict_t *pLadder = FindLadderAtWaypoint(pBot.curr_waypoint_index);
   const int direction = BotLadderRouteDirection(pBot);

   if (LadderHasOncoming(pBot, pLadder, direction, 9999.0f))
   {
      if (pBot.f_ladder_wait_time + 1.0f < gpGlobals->time)
      {
         BotTrace(pBot, "ladder: wait wpt=%d", pBot.curr_waypoint_index);
         pBot.f_ladder_wait_start = gpGlobals->time;
      }
      pBot.f_ladder_wait_time = gpGlobals->time;
   }
   // the last one still needs room to step off
   else if (pBot.f_ladder_wait_time + LADDER_CLEAR_TIME < gpGlobals->time)
      return FALSE;

   if (pBot.f_ladder_wait_start + LADDER_PATIENCE < gpGlobals->time)
      return FALSE;

   const float old_speed = pBot.f_move_speed;
   const float distance = v_away.Length();

   // waypoint can be in front of the ladder, with bot between them
   const Vector v_ladder = BotOffsetToLadder(pBot);

   if (v_ladder.Length() >= 1.0f)
      v_away = -v_ladder;

   pBot.f_move_speed = 0;

   // staying in the way of others does not help, and the one going down goes first anyway
   if (distance < LADDER_WAIT_DISTANCE && v_away.Length() >= 1.0f && !BotMakeRoomAtLadder(pBot, v_away.Normalize()) &&
       direction == LADDER_DOWN && distance < LADDER_BLOCKING_DISTANCE)
   {
      pBot.f_move_speed = old_speed;
      return FALSE;
   }

   pBot.f_waypoint_time = gpGlobals->time;
   pBot.prev_waypoint_distance = 0;
   pBot.f_strafe_direction = 0;
   pBot.f_strafe_time = gpGlobals->time + 0.2f;

   return TRUE;
}


// Bot can keep moving on ladder without getting anywhere.
static qboolean BotOnLadderHasProgress(bot_t &pBot)
{
   float height = pBot.pEdict->v.origin.z;

   if (fabs(height - pBot.f_ladder_progress_height) > 64.0f)
   {
      pBot.f_ladder_progress_height = height;
      pBot.f_ladder_progress_time = gpGlobals->time;
   }

   return pBot.f_ladder_progress_time + 4.0f > gpGlobals->time;
}


void BotOnLadder( bot_t &pBot, float moved_distance )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_normal(0, 0, 0), v_center(0, 0, 0);

   // check if bot JUST got on the ladder...
   if (pBot.f_end_use_ladder_time + 1.0f < gpGlobals->time)
   {
      BotTrace(pBot, "ladder: enter wpt=%d p=%.0f,%.0f,%.0f", pBot.curr_waypoint_index,
         pEdict->v.origin.x, pEdict->v.origin.y, pEdict->v.origin.z);
      pBot.f_ladder_progress_height = pEdict->v.origin.z;
      pBot.f_ladder_progress_time = gpGlobals->time;
   }

   pBot.f_end_use_ladder_time = gpGlobals->time;
   pBot.f_dont_avoid_wall_time = gpGlobals->time + 2.0f;

   if (!BotOnLadderHasProgress(pBot))
   {
      BotTrace(pBot, "ladder: no progress, jump off wpt=%d p=%.0f,%.0f,%.0f", pBot.curr_waypoint_index,
         pEdict->v.origin.x, pEdict->v.origin.y, pEdict->v.origin.z);
      pBot.f_ladder_progress_time = gpGlobals->time;
      pBot.f_find_item = gpGlobals->time + 2.0f;
      pBot.pBotPickupItem = NULL;
      pBot.curr_waypoint_index = -1;
      BotClearGoal(pBot);
      BotJumpOffLadder(pBot);
      return;
   }

   edict_t *pLadder = BotOnLadderGetSurface(pBot, v_normal, v_center);
   if (pLadder == NULL)
      v_normal = Vector(0, 0, 0);

   Vector v_target;
   qboolean on_ladder;
   float climb = 0.0f;

   if (BotOnLadderGetTarget(pBot, v_target, on_ladder))
   {
      if (on_ladder)
      {
         climb = v_target.z - pEdict->v.origin.z;

         // keep direction near the waypoint
         if (fabs(climb) <= 8.0f)
            climb = 0.0f;
      }
      else
      {
         if (BotOnLadderNeedsToDuck(pBot, v_target))
            pEdict->v.button |= IN_DUCK;

         const ladder_exit_t way_off = BotOnLadderFindExit(pBot, pLadder, v_normal, v_target);

         climb = way_off.climb;

         if (climb == 0.0f && pBot.f_ladder_blocked_time <= gpGlobals->time && !BotOnLadderIsBlocked(pBot, moved_distance))
         {
            BotOnLadderLeave(pBot, pLadder, v_normal, way_off.v_dir);
            return;
         }
      }
   }

   BotOnLadderMove(pBot, pLadder, climb, v_normal, v_center, moved_distance);
}


void BotOffLadder( bot_t &pBot )
{
   // only when bot just got off the ladder
   if (pBot.f_end_use_ladder_time + 1.0f <= gpGlobals->time)
      return;

   if (pBot.ladder_dir != LADDER_UNKNOWN)
      BotTrace(pBot, "ladder: leave wpt=%d p=%.0f,%.0f,%.0f", pBot.curr_waypoint_index,
         pBot.pEdict->v.origin.x, pBot.pEdict->v.origin.y, pBot.pEdict->v.origin.z);

   pBot.ladder_dir = LADDER_UNKNOWN;
   pBot.f_ladder_blocked_time = 0.0f;
}


static void BotUnderWater_EscapeWater( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   // handle movements under water.  right now, just try to keep from
   // drowning by swimming up towards the surface and look to see if
   // there is a surface the bot can jump up onto to get out of the
   // water.  bots DON'T like water!

   Vector v_src, v_forward;
   TraceResult tr;
   int contents;

   // swim up towards the surface
   pEdict->v.v_angle.x = -60;  // look upwards

   // move forward (i.e. in the direction the bot is looking, up or down)
   pEdict->v.button |= IN_FORWARD;

   // look from eye position straight forward (remember: the bot is looking
   // upwards at a 60 degree angle so TraceLine will go out and up...

   v_src = pEdict->v.origin + pEdict->v.view_ofs;  // EyePosition()
   v_forward = v_src + UTIL_AnglesToForward(pEdict->v.v_angle) * 90;

   // trace from the bot's eyes straight forward...
   UTIL_TraceMove( v_src, v_forward, dont_ignore_monsters,
                   pEdict->v.pContainingEntity, &tr);

   // check if the trace didn't hit anything (i.e. nothing in the way)...
   if (tr.flFraction > 0.999999f)
   {
      // find out what the contents is of the end of the trace...
      contents = POINT_CONTENTS( tr.vecEndPos );

      // check if the trace endpoint is in open space...
      if (contents == CONTENTS_EMPTY)
      {
         // ok so far, we are at the surface of the water, continue...

         v_src = tr.vecEndPos;
         v_forward = v_src;
         v_forward.z -= 90;

         // trace from the previous end point straight down...
         UTIL_TraceMove( v_src, v_forward, dont_ignore_monsters,
                         pEdict->v.pContainingEntity, &tr);

         // check if the trace hit something...
         if (tr.flFraction < 1.0f)
         {
            contents = POINT_CONTENTS( tr.vecEndPos );

            // if contents isn't water then assume it's land, jump!
            if (contents != CONTENTS_WATER)
            {
               pEdict->v.button |= IN_JUMP;
            }
         }
      }
   }
}


void BotUnderWater( bot_t &pBot )
{
   qboolean found_waypoint = FALSE;

   // are there waypoints in this level (and not trying to exit water)?
   if (num_waypoints > 0 && pBot.f_exit_water_time < gpGlobals->time)
   {
      // head towards a waypoint
      found_waypoint = BotHeadTowardWaypoint(pBot);
   }

   if (found_waypoint == FALSE)
   {
      BotUnderWater_EscapeWater(pBot);
   }
}


static void BotUseLiftPressButton(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // just need to press the button once, when the flag gets set...
   if (pBot.f_use_button_time + 0.0 >= gpGlobals->time)
   {
      // aim at the button..
      Vector v_target = pBot.v_use_target - GetGunPosition( pEdict );
      Vector target_angle = UTIL_VecToAngles(v_target);

      pEdict->v.idealpitch = UTIL_WrapAngle(-target_angle.x);
      pEdict->v.ideal_yaw = UTIL_WrapAngle(target_angle.y);

      pBot.b_not_maxspeed = TRUE;
      pBot.f_move_speed = 120.0f;

      // block strafing before using hev
      pBot.f_strafe_time = gpGlobals->time + 1.0f;
      pBot.f_strafe_direction = 0.0f;

      BotFixIdealYaw(pEdict);
      BotFixIdealPitch(pEdict);

      if (pBot.f_use_button_time + 0.40 >= gpGlobals->time)
      {
         pEdict->v.button |= IN_USE;

         // find near by W_FL_LIFT_START and make it current waypoint
         int index = WaypointFindNearestGoal(pEdict->v.origin, pEdict, 150.0f, W_FL_LIFT_START);

         if(index != -1 && index != pBot.curr_waypoint_index)
         {
            pBot.prev_waypoint_index[4] = pBot.prev_waypoint_index[3];
            pBot.prev_waypoint_index[3] = pBot.prev_waypoint_index[2];
            pBot.prev_waypoint_index[2] = pBot.prev_waypoint_index[1];
            pBot.prev_waypoint_index[1] = pBot.prev_waypoint_index[0];
            pBot.prev_waypoint_index[0] = pBot.curr_waypoint_index;

            BotSetWaypoint(pBot, index);
         }
      }
   }

   // check if the bot has waited too long for the lift to move...
   else if (((pBot.f_use_button_time + 2.0) < gpGlobals->time) &&
       (!pBot.b_lift_moving))
   {
      // clear use button flag
      pBot.b_use_button = FALSE;

      // bot doesn't have to set f_find_item since the bot
      // should already be facing away from the button

      pBot.b_not_maxspeed = FALSE;
      pBot.f_move_speed = pBot.f_max_speed;
      pBot.f_strafe_time = gpGlobals->time;
      pBot.f_move_speed = pBot.f_max_speed;
   }
}


static void BotUseLiftFindExit_InitializeVectors( bot_t &pBot, Vector &v_src, Vector &v_forward, Vector &v_right, Vector &v_left, Vector &v_forward_down, Vector &v_right_down, Vector &v_left_down )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_down;
   Vector angle_v_forward, angle_v_right, angle_v_left;

   pBot.b_use_button = FALSE;

   pBot.b_not_maxspeed = FALSE;
   pBot.f_move_speed = pBot.f_max_speed;
   pBot.f_strafe_time = gpGlobals->time;
   pBot.f_move_speed = pBot.f_max_speed;

   // TraceLines in 4 directions to find which way to go...

   UTIL_MakeVectorsPrivate( pEdict->v.v_angle, angle_v_forward, angle_v_right, angle_v_left );

   v_src = pEdict->v.origin + pEdict->v.view_ofs;
   v_forward = v_src + angle_v_forward * 90;
   v_right = v_src + angle_v_right * 90;
   v_left = v_src + angle_v_right * -90;

   v_down = pEdict->v.v_angle;
   v_down.x = v_down.x + 45;  // look down at 45 degree angle

   UTIL_MakeVectorsPrivate( v_down, angle_v_forward, angle_v_right, angle_v_left );

   v_forward_down = v_src + angle_v_forward * 100;
   v_right_down = v_src + angle_v_right * 100;
   v_left_down = v_src + angle_v_right * -100;
}


static qboolean BotUseLiftFindExit_TestDirection( edict_t *pEdict, const Vector &v_src, const Vector &v_horiz, const Vector &v_down )
{
   TraceResult tr1, tr2;

   UTIL_TraceMove( v_src, v_horiz, dont_ignore_monsters,
                   pEdict->v.pContainingEntity, &tr1);
   UTIL_TraceMove( v_src, v_down, dont_ignore_monsters,
                   pEdict->v.pContainingEntity, &tr2);

   // check if we hit a wall or didn't find a floor...
   if ((tr1.flFraction < 1.0f) || (tr2.flFraction >= 1.0f))
      return FALSE;

   return TRUE;
}


static void BotUseLiftFindExit(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_forward, v_right, v_left;
   Vector v_forward_down, v_right_down, v_left_down;

   BotUseLiftFindExit_InitializeVectors(pBot, v_src, v_forward, v_right, v_left, v_forward_down, v_right_down, v_left_down);

   // try tracing forward first...
   if (!BotUseLiftFindExit_TestDirection(pEdict, v_src, v_forward, v_forward_down))
   {
      // try tracing to the RIGHT side next...
      if (!BotUseLiftFindExit_TestDirection(pEdict, v_src, v_right, v_right_down))
      {
         // try tracing to the LEFT side next...
         if (!BotUseLiftFindExit_TestDirection(pEdict, v_src, v_left, v_left_down))
         {
            // only thing to do is turn around...
            pEdict->v.ideal_yaw += 180;  // turn all the way around
         }
         else
         {
            pEdict->v.ideal_yaw += 90;  // turn to the LEFT
         }
      }
      else
      {
         pEdict->v.ideal_yaw -= 90;  // turn to the RIGHT
      }

      BotFixIdealYaw(pEdict);
   }

   BotChangeYaw( pBot, pEdict->v.yaw_speed );

   pBot.f_move_speed = pBot.f_max_speed;
}


void BotUseLift( bot_t &pBot, float moved_distance )
{
   BotUseLiftPressButton(pBot);

   // check if lift has started moving...
   if ((moved_distance > 1) && (!pBot.b_lift_moving))
   {
      pBot.b_lift_moving = TRUE;
   }

   // check if lift has stopped moving...
   if ((moved_distance <= 1) && (pBot.b_lift_moving))
   {
      BotUseLiftFindExit(pBot);
   }
}


qboolean BotStuckInCorner( bot_t &pBot )
{
   TraceResult tr;
   Vector v_src, v_dest;
   edict_t *pEdict = pBot.pEdict;
   const float offsets[1] = {0};
   int right_first = RANDOM_LONG2(0,1);
   Vector v_forward, v_right, v_up;

   UTIL_MakeVectorsPrivate(pEdict->v.v_angle, v_forward, v_right, v_up);

   for(int i = 0; i < 1; i++) {
     // trace 45 degrees to the right...
     v_src = pEdict->v.origin;
     v_src.z += offsets[i];
     v_dest = v_src + v_forward*20 + (v_right*20) * (right_first?1:-1);

     UTIL_TraceMove( v_src, v_dest, dont_ignore_monsters,  pEdict->v.pContainingEntity, &tr);

     if (tr.flFraction > 0.999999f)
        return FALSE;

     // trace 45 degrees to the left...
     v_dest = v_src + v_forward*20 - (v_right*20) * (right_first?1:-1);

     UTIL_TraceMove( v_src, v_dest, dont_ignore_monsters,  pEdict->v.pContainingEntity, &tr);

     if (tr.flFraction > 0.999999f)
        return FALSE;
   }

   return TRUE;  // bot is in a corner
}


static void BotTurnAtWall_CalcParallelAngles( float normal_y, float &Y1, float &Y2 )
{
   // Here we compare the bots view angle (Y) to the Normal - 90 degrees (Y1)
   // and the Normal + 90 degrees (Y2).  These two angles (Y1 & Y2) represent
   // angles that are parallel to the wall surface, but heading in opposite
   // directions.  We want the bot to choose the one that will require the
   // least amount of turning (saves time) and have the bot head off in that
   // direction.

   Y1 = normal_y - 90;
   if (RANDOM_LONG2(1, 100) <= 50)
   {
      Y1 = Y1 - RANDOM_FLOAT2(5.0, 20.0);
   }
   if (Y1 < 0) Y1 += 360;

   Y2 = normal_y + 90;
   if (RANDOM_LONG2(1, 100) <= 50)
   {
      Y2 = Y2 + RANDOM_FLOAT2(5.0, 20.0);
   }
   if (Y2 > 359) Y2 -= 360;
}


static float BotTurnAtWall_ChooseClosestAngle( float Y, float Y1, float Y2 )
{
   float D1, D2, Z;

   // D1 and D2 are the difference (in degrees) between the bot's current
   // angle and Y1 or Y2 (respectively).

   D1 = fabs(Y - Y1);
   if (D1 > 179) D1 = fabs(D1 - 360);
   D2 = fabs(Y - Y2);
   if (D2 > 179) D2 = fabs(D2 - 360);

   // If difference 1 (D1) is more than difference 2 (D2) then the bot will
   // have to turn LESS if it heads in direction Y1 otherwise, head in
   // direction Y2.  I know this seems backwards, but try some sample angles
   // out on some graph paper and go through these equations using a
   // calculator, you'll see what I mean.

   if (D1 > D2)
      Z = Y1;
   else
      Z = Y2;

   // convert from TraceResult 0 to 360 degree format back to bot's
   // -180 to 180 degree format.

   if (Z > 180)
      Z -= 360;

   return Z;
}


void BotTurnAtWall( bot_t &pBot, TraceResult *tr, qboolean negative )
{
   edict_t *pEdict = pBot.pEdict;
   Vector Normal;
   float Y, Y1, Y2;

   // Find the normal vector from the trace result.  The normal vector will
   // be a vector that is perpendicular to the surface from the TraceResult.

   Normal = UTIL_VecToAngles(tr->vecPlaneNormal);

   // Since the bot keeps it's view angle in -180 < x < 180 degrees format,
   // and since TraceResults are 0 < x < 360, we convert the bot's view
   // angle (yaw) to the same format at TraceResult.

   Y = pEdict->v.v_angle.y;
   Y = Y + 180;
   if (Y > 359) Y -= 360;

   if (negative)
   {
      // Turn the normal vector around 180 degrees (i.e. make it point towards
      // the wall not away from it.  That makes finding the angles that the
      // bot needs to turn a little easier.

      Normal.y = Normal.y - 180;
   }

   if (Normal.y < 0)
      Normal.y += 360;

   BotTurnAtWall_CalcParallelAngles(Normal.y, Y1, Y2);

   // set the direction to head off into...
   pEdict->v.ideal_yaw = BotTurnAtWall_ChooseClosestAngle(Y, Y1, Y2);

   BotFixIdealYaw(pEdict);
}


qboolean BotCantMoveForward( bot_t &pBot, TraceResult *tr )
{
   edict_t *pEdict = pBot.pEdict;

   // use some TraceLines to determine if anything is blocking the current
   // path of the bot.

   Vector v_src, v_forward, v_angle_forward;

   v_angle_forward = UTIL_AnglesToForward( pEdict->v.v_angle );

   // first do a trace from the bot's eyes forward...
   // bot's head is clear, check at waist level...
   const Vector offsets[2] = {pEdict->v.view_ofs, Vector(0,0,0)};

   for(int i = 0; i < 2; i++) {
      v_src = pEdict->v.origin + offsets[i];  // EyePosition()
      v_forward = v_src + v_angle_forward * 40;

      UTIL_TraceMove( v_src, v_forward, dont_ignore_monsters,  pEdict->v.pContainingEntity, tr);

      // check if the trace hit something...
      if (tr->flFraction < 1.0f)
      {
         return TRUE;  // bot's head will hit something
      }
   }

   return FALSE;  // bot can move forward, return false
}


// Trace 3 lines (center, right+16, left-16) horizontally at a given z_offset.
// Returns TRUE if all 3 traces are clear (nothing hit).
static qboolean BotTraceHorizontalClearance(edict_t *pEdict, const Vector &v_forward, const Vector &v_right, float z_offset, float forward_dist)
{
   TraceResult tr;
   const float right_offsets[3] = { 0, 16, -16 };

   for (int i = 0; i < 3; i++)
   {
      Vector v_source = pEdict->v.origin + v_right * right_offsets[i] + Vector(0, 0, z_offset);
      Vector v_dest = v_source + v_forward * forward_dist;

      UTIL_TraceMove( v_source, v_dest, dont_ignore_monsters,
                      pEdict->v.pContainingEntity, &tr);

      if (tr.flFraction < 1.0f)
         return FALSE;
   }

   return TRUE;
}


// Trace 3 lines (center, right+16, left-16) vertically from forward_dist ahead.
// Returns TRUE if all 3 traces are clear (nothing hit).
static qboolean BotTraceVerticalClearance(edict_t *pEdict, const Vector &v_forward, const Vector &v_right, float forward_dist, float z_offset, float z_delta)
{
   TraceResult tr;
   const float right_offsets[3] = { 0, 16, -16 };

   for (int i = 0; i < 3; i++)
   {
      Vector v_source = pEdict->v.origin + v_right * right_offsets[i] + v_forward * forward_dist;
      v_source.z = v_source.z + z_offset;
      Vector v_dest = v_source + Vector(0, 0, z_delta);

      UTIL_TraceMove( v_source, v_dest, dont_ignore_monsters,
                      pEdict->v.pContainingEntity, &tr);

      if (tr.flFraction < 1.0f)
         return FALSE;
   }

   return TRUE;
}


// Trace 3 lines (center, right+16, left-16) vertically from forward_dist ahead.
// Returns TRUE if all 3 traces are blocked (something hit). Opposite of BotTraceVerticalClearance.
static qboolean BotTraceVerticalBlocked(edict_t *pEdict, const Vector &v_forward, const Vector &v_right, float forward_dist, float z_offset, float z_delta)
{
   TraceResult tr;
   const float right_offsets[3] = { 0, 16, -16 };

   for (int i = 0; i < 3; i++)
   {
      Vector v_source = pEdict->v.origin + v_right * right_offsets[i] + v_forward * forward_dist;
      v_source.z = v_source.z + z_offset;
      Vector v_dest = v_source + Vector(0, 0, z_delta);

      UTIL_TraceMove( v_source, v_dest, dont_ignore_monsters,
                      pEdict->v.pContainingEntity, &tr);

      if (tr.flFraction > 0.999999f)
         return FALSE;
   }

   return TRUE;
}


qboolean BotCanJumpUp( bot_t &pBot, qboolean *bDuckJump)
{
   Vector v_jump, v_forward, v_right, v_up;
   edict_t *pEdict = pBot.pEdict;

   *bDuckJump = FALSE;

   // convert current view angle to vectors for TraceLine math...

   v_jump = pEdict->v.v_angle;
   v_jump.x = 0;  // reset pitch to 0 (level horizontally)
   v_jump.z = 0;  // reset roll to 0 (straight up and down)

   UTIL_MakeVectorsPrivate( v_jump, v_forward, v_right, v_up );

   // maximum normal jump height is 45, check one unit above that (46)
   // check horizontal clearance at normal jump height
   qboolean check_duck = !BotTraceHorizontalClearance(pEdict, v_forward, v_right, -36 + 46, 24);

   if (check_duck)
   {
      // maximum crouch jump height is 63, check one unit above that (64)
      if (!BotTraceHorizontalClearance(pEdict, v_forward, v_right, -36 + 64, 24))
         return FALSE;
   }

   // now trace from head level downward to check for obstructions...
   float z_offset, z_delta;
   if (check_duck)
   {
      z_offset = 72;   // 36 + 36 (crouch-jump head height)
      z_delta = -27;   // 72 - 45 (crouch-jump clearance check)
   }
   else
   {
      z_offset = 108;  // 72 + 36 (normal head height)
      z_delta = -99;   // 108 - 9 (normal jump clearance check)
   }

   if (!BotTraceVerticalClearance(pEdict, v_forward, v_right, 24, z_offset, z_delta))
      return FALSE;

   if (check_duck)
      *bDuckJump = TRUE;

   return TRUE;
}


qboolean BotCanDuckUnder( bot_t &pBot )
{
   Vector v_duck, v_forward, v_right, v_up;
   edict_t *pEdict = pBot.pEdict;

   // convert current view angle to vectors for TraceLine math...

   v_duck = pEdict->v.v_angle;
   v_duck.x = 0;  // reset pitch to 0 (level horizontally)
   v_duck.z = 0;  // reset roll to 0 (straight up and down)

   UTIL_MakeVectorsPrivate( v_duck, v_forward, v_right, v_up );

   // duck height is 36, check one unit above that (37)
   // check horizontal clearance at duck height
   if (!BotTraceHorizontalClearance(pEdict, v_forward, v_right, -36 + 37, 24))
      return FALSE;

   // check that there IS an obstruction above (want all traces to hit)
   if (!BotTraceVerticalBlocked(pEdict, v_forward, v_right, 24, -35, 72))
      return FALSE;

   return TRUE;
}


qboolean BotEdgeForward( bot_t &pBot, const Vector &v_move_dir )
{
   edict_t *pEdict = pBot.pEdict;

   // pre checks
   if (FBitSet(pEdict->v.button, IN_DUCK) || FBitSet(pEdict->v.button, IN_JUMP) ||
       !pBot.b_on_ground || pBot.b_on_ladder)
      return FALSE;

   // 1. Trace from origin 32 units forward
   //     then
   //      Trace for edge, 91 units down
   //       if hit ground -> no edge

   TraceResult tr;
   Vector v_source, v_dest, v_forward, v_ground;

   // convert current view angle to vectors for TraceLine math...

   v_forward = v_move_dir;
   v_forward.z = 0;
   if(v_forward.Length() <= 1)
      return(FALSE);

   v_forward = v_forward.Normalize();

   // trace down to ground
   v_source = pEdict->v.origin;
   v_dest = v_source - Vector(0, 0, 72/2);

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   v_ground = tr.vecEndPos;
   v_ground.z += 1.0f;

   // 32 units forward
   v_source = v_ground;
   v_dest = v_source + v_forward * 32;

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   // if trace hit something -> no edge
   if (tr.flFraction < 1.0f)
      return(FALSE);

   // 45+1+1 units down from 32 units forward
   v_source = v_ground + v_forward * 32;
   v_dest = v_source - Vector(0, 0, 45+1+1);

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   // if trace hit something -> no edge
   if (tr.flFraction < 1.0f)
      return(FALSE);

   //
   return(TRUE);
}


// Way goes down a ledge that is so high that jumping there makes the landing hurt. When floor below the edge is lower
// than the waypoint, there is a gap that bot has to jump over.
qboolean BotJumpHurtsAtEdge(const bot_t &pBot, const Vector &v_move_dir)
{
   if (pBot.curr_waypoint_index == -1)
      return FALSE;

   const edict_t *pEdict = pBot.pEdict;
   const WAYPOINT &waypoint = waypoints[pBot.curr_waypoint_index];
   const float half_height = (waypoint.flags & W_FL_CROUCH) ? 18.0f : 36.0f;
   float waypoint_floor = waypoint.origin.z - half_height;
   TraceResult tr;

   // waypoints of items can be high above the floor
   UTIL_TraceDuck(waypoint.origin, waypoint.origin - Vector(0, 0, 100), ignore_monsters, pEdict->v.pContainingEntity, &tr);
   if (!tr.fStartSolid && tr.flFraction < 1.0f)
      waypoint_floor = MIN(waypoint_floor, tr.vecEndPos.z - 18.0f);

   if (pEdict->v.origin.z - 36.0f - waypoint_floor <= JumpSafeHeight(MAX(CVAR_GET_FLOAT("sv_gravity"), 1.0f)))
      return FALSE;

   Vector v_ahead = pEdict->v.origin + Vector(v_move_dir.x, v_move_dir.y, 0).Normalize() * 32.0f;
   Vector v_floor = v_ahead;
   v_floor.z = waypoint_floor;  // center of the hull, bot can walk up from 18 units below the waypoint

   UTIL_TraceDuck(v_ahead, v_floor, ignore_monsters, pEdict->v.pContainingEntity, &tr);

   return !tr.fStartSolid && tr.flFraction < 1.0f;
}


// Is the floor missing this far away, so that bot gets hurt by falling there with this velocity?
qboolean BotFallHurtsAhead(const bot_t &pBot, const Vector &v_offset, const Vector &v_velocity)
{
   edict_t *pEdict = pBot.pEdict;
   const qboolean is_ducked = FBitSet(pEdict->v.flags, FL_DUCKING);
   const Vector v_ahead = pEdict->v.origin + v_offset;
   TraceResult tr;

   // floor one step lower is enough, edges can be sloped
   UTIL_TraceDuck(v_ahead, v_ahead - Vector(0, 0, is_ducked ? 18 : 18 + 18), ignore_monsters, pEdict->v.pContainingEntity, &tr);
   if (tr.fStartSolid || tr.flFraction < 1.0f)
      return FALSE;

   UTIL_TraceDuck(pEdict->v.origin, v_ahead, ignore_monsters, pEdict->v.pContainingEntity, &tr);

   return tr.flFraction >= 1.0f && JumpFallHurts(v_ahead, v_velocity, is_ducked ? head_hull : human_hull, pEdict);
}


qboolean BotEdgeRight( bot_t &pBot, const Vector &v_move_dir )
{
   edict_t *pEdict = pBot.pEdict;

   // pre checks
   if (FBitSet(pEdict->v.button, IN_DUCK) || FBitSet(pEdict->v.button, IN_JUMP) ||
       !pBot.b_on_ground || pBot.b_on_ladder)
      return FALSE;

   // 1. Trace from origin 32 units right
   //     then
   //      Trace for edge, 91 units down
   //       if hit ground -> no edge

   TraceResult tr;
   Vector v_source, v_dest, v_forward, v_right, v_ground;

   // convert current view angle to vectors for TraceLine math...

   v_forward = v_move_dir;
   v_forward.z = 0;
   if(v_forward.Length() <= 1)
      return(FALSE);

   v_right = UTIL_AnglesToRight(UTIL_VecToAngles(v_forward.Normalize()));

   // trace down to ground
   v_source = pEdict->v.origin;
   v_dest = v_source - Vector(0, 0, 72/2);

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   v_ground = tr.vecEndPos;
   v_ground.z += 1.0f;

   // 32 units right
   v_source = v_ground;
   v_dest = v_source + v_right * 32;

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   // if trace hit something -> no edge
   if (tr.flFraction < 1.0f)
      return(FALSE);

   // 45+1+1 units down from 32 units right
   v_source = v_ground + v_right * 32;
   v_dest = v_source - Vector(0, 0, 45+1+1);

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   // if trace hit something -> no edge
   if (tr.flFraction < 1.0f)
      return(FALSE);

   //
   return(TRUE);
}


qboolean BotEdgeLeft( bot_t &pBot, const Vector &v_move_dir )
{
   edict_t *pEdict = pBot.pEdict;

   // pre checks
   if (FBitSet(pEdict->v.button, IN_DUCK) || FBitSet(pEdict->v.button, IN_JUMP) ||
       !pBot.b_on_ground || pBot.b_on_ladder)
      return FALSE;

   // 1. Trace from origin 32 units left
   //     then
   //      Trace for edge, 91 units down
   //       if hit ground -> no edge

   TraceResult tr;
   Vector v_source, v_dest, v_forward, v_right, v_ground;

   // convert current view angle to vectors for TraceLine math...

   v_forward = v_move_dir;
   v_forward.z = 0;
   if(v_forward.Length() <= 1)
      return(FALSE);

   v_right = UTIL_AnglesToRight(UTIL_VecToAngles(v_forward.Normalize()));

   // trace down to ground
   v_source = pEdict->v.origin;
   v_dest = v_source - Vector(0, 0, 72/2);

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   v_ground = tr.vecEndPos;
   v_ground.z += 1.0f;

   // 32 units right
   v_source = v_ground;
   v_dest = v_source - v_right * 32;

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   // if trace hit something -> no edge
   if (tr.flFraction < 1.0f)
      return(FALSE);

   // 45+1+1 units down from 32 units right
   v_source = v_ground - v_right * 32;
   v_dest = v_source - Vector(0, 0, 45+1+1);

   UTIL_TraceDuck( v_source, v_dest, dont_ignore_monsters, pEdict->v.pContainingEntity, &tr);

   // if trace hit something -> no edge
   if (tr.flFraction < 1.0f)
      return(FALSE);

   //
   return(TRUE);
}


void BotRandomTurn( bot_t &pBot )
{
   pBot.f_move_speed = 0;  // don't move while turning

   if (RANDOM_LONG2(1, 100) <= 10)
   {
      // 10 percent of the time turn completely around...
      pBot.pEdict->v.ideal_yaw += 180;
   }
   else
   {
      // turn randomly between 30 and 60 degress
      if (pBot.wander_dir == WANDER_LEFT)
         pBot.pEdict->v.ideal_yaw += RANDOM_LONG2(30, 60);
      else
         pBot.pEdict->v.ideal_yaw -= RANDOM_LONG2(30, 60);
   }

   BotFixIdealYaw(pBot.pEdict);
}


qboolean BotCheckWallOnLeft( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_left;
   TraceResult tr;

   // do a trace to the left...

   v_src = pEdict->v.origin;
   v_left = v_src + UTIL_AnglesToRight(pEdict->v.v_angle) * -40;  // 40 units to the left

   UTIL_TraceMove( v_src, v_left, dont_ignore_monsters,  pEdict->v.pContainingEntity, &tr);

   // check if the trace hit something...
   if (tr.flFraction < 1.0f)
   {
      if (pBot.f_wall_on_left < 1.0)
         pBot.f_wall_on_left = gpGlobals->time;

      return TRUE;
   }

   return FALSE;
}


qboolean BotCheckWallOnRight( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_right;
   TraceResult tr;

   // do a trace to the right...

   v_src = pEdict->v.origin;
   v_right = v_src + UTIL_AnglesToRight(pEdict->v.v_angle) * 40;  // 40 units to the right

   UTIL_TraceMove( v_src, v_right, dont_ignore_monsters,  pEdict->v.pContainingEntity, &tr);

   // check if the trace hit something...
   if (tr.flFraction < 1.0f)
   {
      if (pBot.f_wall_on_right < 1.0)
         pBot.f_wall_on_right = gpGlobals->time;

      return TRUE;
   }

   return FALSE;
}


qboolean BotCheckWallOnForward( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_forward;
   TraceResult tr;

   // do a trace forward...

   v_src = pEdict->v.origin;
   v_forward = v_src + UTIL_AnglesToForward(pEdict->v.v_angle) * 40;  // 40 units to the forward

   UTIL_TraceMove( v_src, v_forward, dont_ignore_monsters,  pEdict->v.pContainingEntity, &tr);

   // check if the trace hit something...
   if (tr.flFraction < 1.0f)
   {
      return TRUE;
   }

   return FALSE;
}


qboolean BotCheckWallOnBack( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_back;
   TraceResult tr;

   // do a trace to the back...

   v_src = pEdict->v.origin;
   v_back = v_src + UTIL_AnglesToForward(pEdict->v.v_angle) * -40;  // 40 units to the back

   UTIL_TraceMove( v_src, v_back, dont_ignore_monsters,  pEdict->v.pContainingEntity, &tr);

   // check if the trace hit something...
   if (tr.flFraction < 1.0f)
   {
      return TRUE;
   }

   return FALSE;
}


static qboolean BotLookForDropCheckAhead(bot_t &pBot, float scale)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_dest;
   TraceResult tr;

   Vector v_ahead = pEdict->v.v_angle;
   v_ahead.x = 0;  // set pitch to level horizontally

   v_src = pEdict->v.origin;
   v_dest = v_src + UTIL_AnglesToForward(v_ahead) * scale;

   UTIL_TraceMove( v_src, v_dest, ignore_monsters,  pEdict->v.pContainingEntity, &tr );

   // check if area in front of bot was clear...
   if (tr.flFraction <= 0.999999f)
      return FALSE;

   v_src = v_dest;  // start downward trace from endpoint of open trace
   v_dest.z = v_dest.z - max_drop_height;

   UTIL_TraceMove( v_src, v_dest, ignore_monsters,  pEdict->v.pContainingEntity, &tr );

   // if trace did not hit anything then drop is TOO FAR...
   if (tr.flFraction > 0.999999f)
      return TRUE;

   // we've hit something, see if it's water or lava
   int contents = POINT_CONTENTS( tr.vecEndPos );

   if (contents == CONTENTS_LAVA)
      return TRUE;

   if (contents == CONTENTS_WATER)
   {
      // if you don't like water, set need_to_turn = TRUE here
   }

   return FALSE;
}


static qboolean BotLookForDropTurnAway_CheckForwardDrop( bot_t &pBot, float scale )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_dest;
   TraceResult tr;

   // change the bot's ideal yaw by finding surface normal
   // slightly below where the bot is standing

   Vector v_ahead = pEdict->v.v_angle;
   v_ahead.x = 0;  // set pitch to level horizontally

   v_src = pEdict->v.origin + UTIL_AnglesToForward(v_ahead) * scale;
   v_dest = pEdict->v.origin;

   if (pBot.b_ducking)
   {
      v_src.z = v_src.z - 22;  // (36/2) + 4 units
      v_dest.z = v_dest.z - 22;
   }
   else
   {
      v_src.z = v_src.z - 40;  // (72/2) + 4 units
      v_dest.z = v_dest.z - 40;
   }

   UTIL_TraceMove( v_src, v_dest, ignore_monsters,
                   pEdict->v.pContainingEntity, &tr );

   if (tr.flFraction < 1.0f)
   {
      // hit something the bot is standing on...
      BotTurnAtWall( pBot, &tr, FALSE );
      return TRUE;
   }

   return FALSE;
}


static void BotLookForDropTurnAway_TurningLoop( bot_t &pBot, float scale )
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_src, v_dest;
   TraceResult tr;
   float direction;

   // pick a random direction to turn...
   if (RANDOM_LONG2(1, 100) <= 50)
      direction = 1.0f;
   else
      direction = -1.0f;

   // turn 30 degrees at a time until bot is on solid ground
   Vector v_ahead = pEdict->v.v_angle;
   v_ahead.x = 0;  // set pitch to level horizontally

   qboolean done = FALSE;
   int turn_count = 0;

   while (!done)
   {
      v_ahead.y = UTIL_WrapAngle(v_ahead.y + 30.0 * direction);

      v_src = pEdict->v.origin;
      v_dest = v_src + UTIL_AnglesToForward(v_ahead) * scale;

      UTIL_TraceMove( v_src, v_dest, ignore_monsters,
                      pEdict->v.pContainingEntity, &tr );

      // check if area in front of bot was clear...
      if (tr.flFraction > 0.999999f)
      {
         v_src = v_dest;  // start downward trace from endpoint of open trace
         v_dest.z = v_dest.z - max_drop_height;

         UTIL_TraceMove( v_src, v_dest, ignore_monsters,
                         pEdict->v.pContainingEntity, &tr );

         // if trace hit something then drop is NOT TOO FAR...
         if (tr.flFraction < 0.999999f && POINT_CONTENTS( tr.vecEndPos ) != CONTENTS_LAVA)
            done = TRUE;
      }

      turn_count++;
      if (turn_count == 6)  // 180 degrees? (30 * 6 = 180)
         done = TRUE;
   }

   pBot.pEdict->v.ideal_yaw = v_ahead.y;
   BotFixIdealYaw(pEdict);
}


static void BotLookForDropTurnAway(bot_t &pBot, float scale)
{
   edict_t *pEdict = pBot.pEdict;

   // if we have an enemy, stop heading towards enemy...
   if (pBot.pBotEnemy)
   {
      BotRemoveEnemy(pBot, TRUE, "drop_ahead");

      // level look
      pEdict->v.idealpitch = 0;
   }

   // don't look for items for a while...
   pBot.f_find_item = gpGlobals->time + 1.0;

   if (!BotLookForDropTurnAway_CheckForwardDrop(pBot, scale))
   {
      BotLookForDropTurnAway_TurningLoop(pBot, scale);
   }
}


void BotLookForDrop( bot_t &pBot )
{
   // teleport can be at the bottom of a pit
   if (BotIsUsingTeleport(pBot))
      return;

   float scale = 80 + (pBot.f_max_speed / 10);

   if (BotLookForDropCheckAhead(pBot, scale))
      BotLookForDropTurnAway(pBot, scale);
}
