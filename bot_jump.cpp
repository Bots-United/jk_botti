//
// JK_Botti - be more human!
//
// bot_jump.cpp
//
// Jumps between waypoints that have no walkable path between them.
//

#include <string.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "waypoint.h"
#include "bot_skill.h"
#include "bot_trace.h"
#include "bot_jump.h"

extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int num_waypoints;
extern bot_skill_settings_t skill_settings[5];

#define MAX_JUMPS_PER_WAYPOINT 8
#define MAX_JUMP_HAZARDS       64

#define JUMP_MIN_SAVING        150.0f  // how much shorter the route must get
#define JUMP_MAX_FALL_SPEED    580.0f  // faster landing hurts
#define JUMP_MIN_DISTANCE      200.0f
#define JUMP_MAX_DISTANCE      800.0f  // between waypoints, including running before and after the jump
#define JUMP_MIN_MARGIN        24.0f   // from launch and landing to the edge
#define JUMP_MAX_MARGIN        96.0f
#define JUMP_SIDE_CLEARANCE    16.0f
#define JUMP_MAX_MISS          24.0f   // from the planned landing place
#define JUMP_FLIGHT_STEP       0.05f

typedef struct
{
   Vector absmin, absmax;
} jump_hazard_t;

static jump_link_t jump_links[MAX_JUMP_LINKS];
static int num_jump_links = 0;
static int jump_link_next_src = -1;  // -1 = search not started, num_waypoints = done
static float jump_links_gravity = 0;  // sv_gravity that links were made for

static jump_hazard_t jump_hazards[MAX_JUMP_HAZARDS];
static int num_jump_hazards = 0;


void JumpLinksReset(void)
{
   num_jump_links = 0;
   jump_link_next_src = -1;
}


// Time until jump comes down to height above start, negative if it does not reach that high.
float JumpFlightTime(float up_speed, float height)
{
   float gravity = CVAR_GET_FLOAT("sv_gravity");
   float square = up_speed * up_speed - 2.0f * gravity * height;

   if (gravity <= 0.0f || square < 0.0f)
      return -1.0f;

   return (up_speed + sqrtf(square)) / gravity;
}


static void JumpFindHazards(void)
{
   static const char *names[] = { "trigger_hurt", "trigger_teleport", "trigger_push" };

   num_jump_hazards = 0;

   for (unsigned int i = 0; i < ARRAYSIZE(names); i++)
   {
      edict_t *pent = NULL;

      while (num_jump_hazards < MAX_JUMP_HAZARDS && (pent = UTIL_FindEntityByClassname(pent, names[i])) != NULL)
      {
         // switched off, like the air strike of crossfire
         if (pent->v.solid == SOLID_NOT)
            continue;

         jump_hazards[num_jump_hazards].absmin = pent->v.absmin;
         jump_hazards[num_jump_hazards].absmax = pent->v.absmax;
         num_jump_hazards++;
      }
   }
}


static qboolean JumpIsHazard(const Vector &v_origin)
{
   for (int i = 0; i < num_jump_hazards; i++)
   {
      const jump_hazard_t &h = jump_hazards[i];

      if (v_origin.x + 16 > h.absmin.x && v_origin.x - 16 < h.absmax.x &&
          v_origin.y + 16 > h.absmin.y && v_origin.y - 16 < h.absmax.y &&
          v_origin.z + 36 > h.absmin.z && v_origin.z - 36 < h.absmax.z)
         return TRUE;
   }

   return FALSE;
}


// Check with standing hull that nothing is in the way before landing.
qboolean JumpFlightIsClear(const Vector &v_start, const Vector &v_velocity, float time, IGNORE_MONSTERS igmon, edict_t *pSkip)
{
   float gravity = CVAR_GET_FLOAT("sv_gravity");
   Vector v_from = v_start;
   TraceResult tr;

   // last step can touch the floor
   for (float t = JUMP_FLIGHT_STEP; t < time - JUMP_FLIGHT_STEP; t += JUMP_FLIGHT_STEP)
   {
      Vector v_to = v_start + v_velocity * t;
      v_to.z -= 0.5f * gravity * t * t;

      UTIL_TraceHull(v_from, v_to, igmon, human_hull, pSkip, &tr);

      if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f || JumpIsHazard(v_to))
         return FALSE;

      v_from = v_to;
   }

   return TRUE;
}


// Find origin of player standing on dry and safe floor below v_origin.
static qboolean JumpFindFloor(const Vector &v_origin, float depth, Vector &v_floor)
{
   TraceResult tr;

   UTIL_TraceHull(v_origin, v_origin - Vector(0, 0, depth), ignore_monsters, human_hull, NULL, &tr);

   if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f)
      return FALSE;

   v_floor = tr.vecEndPos;

   return POINT_CONTENTS(v_floor - Vector(0, 0, 34)) == CONTENTS_EMPTY && !JumpIsHazard(v_floor);
}


// How far can player walk straight ahead before the floor ends.
static float JumpWalkDistance(const Vector &v_floor, const Vector &v_dir, float max_distance)
{
   const float step = 16.0f;
   const Vector v_step_up(0, 0, 18);
   Vector v_pos = v_floor;
   float distance = 0;
   TraceResult tr;

   while (distance + step <= max_distance)
   {
      Vector v_next = v_pos + v_dir * step + v_step_up;

      UTIL_TraceHull(v_pos + v_step_up, v_next, ignore_monsters, human_hull, NULL, &tr);

      if (tr.fStartSolid || tr.flFraction < 1.0f || !JumpFindFloor(v_next, 36.0f + 1.0f, v_pos))
         break;

      distance += step;
   }

   // at the last position only the rear edge of player is on the floor
   return (distance > step) ? distance - step : 0.0f;
}


static qboolean JumpWaypointIsUsable(int index)
{
   return !(waypoints[index].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_LADDER | W_FL_CROUCH | W_FL_LIFT_START | W_FL_LIFT_END)) &&
          WaypointRouteFromTo(index, index) != WAYPOINT_UNREACHABLE;
}


// Long jump is faster than running
static float JumpLinkCost(int src, int dst)
{
   return (waypoints[dst].origin - waypoints[src].origin).Length() * 0.6f + 50.0f;
}


static float JumpLinkSaving(int src, int dst)
{
   return WaypointDistanceFromTo(src, dst) - JumpLinkCost(src, dst);
}


// Speed that is needed to fly from start to landing, negative if long jump cannot do it.
static float JumpLongjumpSpeed(const Vector &v_start, const Vector &v_land, float &time)
{
   time = JumpFlightTime(LONGJUMP_UP_SPEED, v_land.z - v_start.z);

   if (time <= 0.0f || CVAR_GET_FLOAT("sv_gravity") * time - LONGJUMP_UP_SPEED > JUMP_MAX_FALL_SPEED)
      return -1.0f;

   float speed = (v_land - v_start).Make2D().Length() / time;

   if (speed > LONGJUMP_SPEED || speed < LONGJUMP_SPEED * fcos(deg2rad(LONGJUMP_MAX_PITCH)))
      return -1.0f;

   return speed;
}


// Find place for take-off and landing on straight line between waypoints.
static qboolean JumpFindLongjump(const Vector &v_src, const Vector &v_dst, jump_link_t &link)
{
   float time = JumpFlightTime(LONGJUMP_UP_SPEED, v_dst.z - v_src.z);
   if (time <= 0.0f)
      return FALSE;

   Vector v_dir = v_dst - v_src;
   v_dir.z = 0;
   float distance = v_dir.Length();
   v_dir = v_dir.Normalize();

   float run_up = JumpWalkDistance(v_src, v_dir, distance);
   float run_out = JumpWalkDistance(v_dst, -v_dir, distance - run_up);
   float gap = distance - run_up - run_out;
   float spare = LONGJUMP_SPEED * 0.97f * time - gap;

   if (gap <= 0.0f || spare < 2.0f * JUMP_MIN_MARGIN)
      return FALSE;

   float margin_up = MIN(MIN(spare * 0.5f, JUMP_MAX_MARGIN), run_up);
   float margin_out = MIN(MIN(spare - margin_up, JUMP_MAX_MARGIN), run_out);

   if (!JumpFindFloor(v_src + v_dir * (run_up - margin_up) + Vector(0, 0, 40), 80.0f, link.v_launch) ||
       !JumpFindFloor(v_dst - v_dir * (run_out - margin_out) + Vector(0, 0, 40), 80.0f, link.v_land))
      return FALSE;

   float speed = JumpLongjumpSpeed(link.v_launch, link.v_land, time);

   if (speed <= 0.0f)
      return FALSE;

   // bot does not hit the launch place exactly
   Vector v_velocity = v_dir * speed + Vector(0, 0, LONGJUMP_UP_SPEED);
   Vector v_side = Vector(-v_dir.y, v_dir.x, 0) * JUMP_SIDE_CLEARANCE;

   for (int side = -1; side <= 1; side++)
      if (!JumpFlightIsClear(link.v_launch + v_side * side + Vector(0, 0, 1), v_velocity, time, ignore_monsters, NULL))
         return FALSE;

   return TRUE;
}


static void JumpAddLink(const jump_link_t &link, float saving, int first_of_src)
{
   int worst = -1;
   float worst_saving = saving;

   if (num_jump_links < MAX_JUMP_LINKS && num_jump_links - first_of_src < MAX_JUMPS_PER_WAYPOINT)
   {
      jump_links[num_jump_links++] = link;
      return;
   }

   // keep the most useful ones
   for (int i = first_of_src; i < num_jump_links; i++)
   {
      float other = JumpLinkSaving(jump_links[i].src, jump_links[i].dst);

      if (other < worst_saving)
      {
         worst = i;
         worst_saving = other;
      }
   }

   if (worst != -1)
      jump_links[worst] = link;
}


static void JumpFindLinksFrom(int src)
{
   int first_of_src = num_jump_links;
   Vector v_src, v_dst;

   if (!JumpWaypointIsUsable(src) || !JumpFindFloor(waypoints[src].origin + Vector(0, 0, 2), 64.0f, v_src))
      return;

   for (int dst = 0; dst < num_waypoints; dst++)
   {
      Vector v_diff = waypoints[dst].origin - waypoints[src].origin;
      float distance = v_diff.Make2D().Length();
      jump_link_t link;

      if (dst == src || distance < JUMP_MIN_DISTANCE || distance > JUMP_MAX_DISTANCE || v_diff.z > 80.0f || v_diff.z < -250.0f)
         continue;

      if (!JumpWaypointIsUsable(dst))
         continue;

      link.src = src;
      link.dst = dst;

      // never jump to a place that has no way back
      float saving = JumpLinkSaving(src, dst);
      if (saving < JUMP_MIN_SAVING || WaypointDistanceFromTo(dst, src) >= WAYPOINT_MAX_DISTANCE)
         continue;

      if (JumpFindFloor(waypoints[dst].origin + Vector(0, 0, 2), 64.0f, v_dst) && JumpFindLongjump(v_src, v_dst, link))
         JumpAddLink(link, saving, first_of_src);
   }
}


// Search links in small parts, starts when route matrix is ready.
void JumpLinksThink(double end_time)
{
   float gravity = CVAR_GET_FLOAT("sv_gravity");

   if (gravity != jump_links_gravity)
   {
      JumpLinksReset();
      jump_links_gravity = gravity;
   }

   if (num_waypoints == 0 || jump_link_next_src >= num_waypoints || WaypointRouteFromTo(0, 0) == WAYPOINT_UNREACHABLE)
      return;

   if (jump_link_next_src < 0)
   {
      num_jump_links = 0;
      jump_link_next_src = 0;
      JumpFindHazards();
   }

   do
   {
      JumpFindLinksFrom(jump_link_next_src);
   }
   while (++jump_link_next_src < num_waypoints && UTIL_GetSecs() < end_time);

   if (jump_link_next_src >= num_waypoints)
      UTIL_ConsolePrintf("Found %d places for long jump over gaps.\n", num_jump_links);
}


// Can bot use jumps on the way to current goal? Decided once for each goal.
static qboolean BotWantsJumpLinks(bot_t &pBot)
{
   const bot_skill_settings_t &skill = skill_settings[pBot.bot_skill];

   if (num_jump_links == 0 || !pBot.b_longjump || !skill.can_longjump || pBot.pBotEnemy != NULL ||
       pBot.b_in_water || pBot.b_on_ladder)
      return FALSE;

   if (pBot.jump_goal != pBot.waypoint_goal)
   {
      pBot.jump_goal = pBot.waypoint_goal;
      pBot.b_jump_for_goal = RANDOM_LONG2(1, 100) <= skill.route_longjump_frequency;
   }

   return pBot.b_jump_for_goal && pBot.f_jump_retry_time <= gpGlobals->time;
}


// Select shorter route with jump instead of walking to next_waypoint. Returns the next waypoint, which
// is on the other side of the gap when bot is at the place for jumping.
int BotJumpSelectRoute(bot_t &pBot, int next_waypoint)
{
   int src = pBot.curr_waypoint_index;
   int goal = pBot.waypoint_goal;
   int best = -1;

   if (!BotWantsJumpLinks(pBot))
      return next_waypoint;

   float best_distance = WaypointDistanceFromTo(src, goal) - JUMP_MIN_SAVING;

   for (int i = 0; i < num_jump_links; i++)
   {
      const jump_link_t &link = jump_links[i];
      float distance = WaypointDistanceFromTo(src, link.src) + JumpLinkCost(link.src, link.dst) + WaypointDistanceFromTo(link.dst, goal);

      if (distance < best_distance)
      {
         best = i;
         best_distance = distance;
      }
   }

   if (best == -1)
      return next_waypoint;

   if (jump_links[best].src != src)
      return WaypointRouteFromTo(src, jump_links[best].src);

   // waypoint is passed also when bot runs below it
   Vector v_offset = waypoints[src].origin - pBot.pEdict->v.origin;
   if (v_offset.Make2D().Length() > 100.0f || fabs(v_offset.z) > 40.0f)
      return next_waypoint;

   pBot.jump_state = JUMP_RUN_UP;
   pBot.jump_link = jump_links[best];
   pBot.f_jump_state_time = gpGlobals->time;

   BotTrace(pBot, "jump: start %d -> %d", pBot.jump_link.src, pBot.jump_link.dst);

   return pBot.jump_link.dst;
}


void BotStopJump(bot_t &pBot)
{
   pBot.jump_state = JUMP_NONE;
}


// Give up and find way from where the bot is now.
static void BotAbortJump(bot_t &pBot, const char *reason)
{
   BotTrace(pBot, "jump: %s %d -> %d", reason, pBot.jump_link.src, pBot.jump_link.dst);

   BotStopJump(pBot);
   pBot.f_jump_retry_time = gpGlobals->time + 10.0f;
   pBot.curr_waypoint_index = -1;
}


static void BotJumpLookAt(bot_t &pBot, const Vector &v_target, float pitch)
{
   edict_t *pEdict = pBot.pEdict;

   pEdict->v.idealpitch = pitch;
   pEdict->v.ideal_yaw = UTIL_VecToAngles(v_target - pEdict->v.origin).y;
   BotFixIdealYaw(pEdict);
}


// Move to the launch place while looking to the direction of the jump, and jump when both are right.
static void BotJumpRunUp(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   const jump_link_t &link = pBot.jump_link;

   if (pBot.f_jump_state_time + 4.0f < gpGlobals->time || fabs(link.v_launch.z - pEdict->v.origin.z) > 60.0f)
   {
      BotAbortJump(pBot, "missed launch");
      return;
   }

   Vector v_dir = link.v_land - link.v_launch;
   v_dir.z = 0;
   v_dir = v_dir.Normalize();

   Vector v_offset = link.v_launch - pEdict->v.origin;
   v_offset.z = 0;
   float ahead = DotProduct(v_offset, v_dir);

   float time;
   float speed = JumpLongjumpSpeed(pEdict->v.origin, link.v_land, time);
   float pitch = 0.0f;

   if (speed > 0.0f)
      pitch = UTIL_VecToAngles(Vector(speed, 0, sqrtf(LONGJUMP_SPEED * LONGJUMP_SPEED - speed * speed))).x;

   BotJumpLookAt(pBot, link.v_land, pitch);

   // where would the jump end now?
   Vector v_forward = UTIL_AnglesToForward(pEdict->v.v_angle);
   Vector v_velocity(v_forward.x * LONGJUMP_SPEED, v_forward.y * LONGJUMP_SPEED, 0);
   Vector v_miss = pEdict->v.origin + v_velocity * time - link.v_land;
   qboolean aligned = speed > 0.0f && v_miss.Make2D().Length() < JUMP_MAX_MISS;

   v_velocity.z = LONGJUMP_UP_SPEED;
   if (aligned && v_offset.Length() <= JUMP_MIN_MARGIN)
      aligned = JumpFlightIsClear(pEdict->v.origin + Vector(0, 0, 1), v_velocity, time, dont_ignore_monsters, pEdict);

   if (ahead > 100.0f)
      pBot.v_jump_move = (v_offset - v_dir * (ahead - 64.0f)).Normalize() * pBot.f_max_speed;
   else if (aligned)
      pBot.v_jump_move = v_dir * pBot.f_max_speed;
   else
   {
      // slow down and wait at the launch place
      pBot.v_jump_move = v_offset * 5.0f;
      if (pBot.v_jump_move.Length() > pBot.f_max_speed)
         pBot.v_jump_move = pBot.v_jump_move.Normalize() * pBot.f_max_speed;
   }

   if (!aligned || v_offset.Length() > JUMP_MIN_MARGIN || pEdict->v.velocity.Make2D().Length() <= 55.0f ||
       !pBot.b_on_ground || pBot.b_ducking)
      return;

   // direction was checked, keep it
   pEdict->v.idealpitch = pEdict->v.v_angle.x;
   pEdict->v.ideal_yaw = pEdict->v.v_angle.y;
   pEdict->v.pitch_speed = pEdict->v.yaw_speed = 0;

   pBot.b_longjump_do_jump = TRUE;
   pBot.f_longjump_time = gpGlobals->time + time;
   pBot.jump_state = JUMP_FLYING;
   pBot.f_jump_state_time = gpGlobals->time;
}


static void BotJumpCheckLanding(bot_t &pBot)
{
   if (pBot.f_jump_state_time + 0.2f > gpGlobals->time || (!pBot.b_on_ground && !pBot.b_in_water && !pBot.b_on_ladder))
      return;

   Vector v_miss = pBot.pEdict->v.origin - pBot.jump_link.v_land;

   if (v_miss.Make2D().Length() > 2.0f * JUMP_MAX_MISS || fabs(v_miss.z) > 60.0f)
   {
      BotAbortJump(pBot, "missed");
      return;
   }

   BotTrace(pBot, "jump: landed %d -> %d", pBot.jump_link.src, pBot.jump_link.dst);

   BotStopJump(pBot);
   pBot.f_longjump_time = 0;
   pBot.f_waypoint_time = gpGlobals->time;
}


// Returns TRUE when jump is in control of bot's movement.
qboolean BotFollowJumpLink(bot_t &pBot, qboolean did_shoot)
{
   if (pBot.jump_state == JUMP_FLYING)
      BotJumpCheckLanding(pBot);
   else if (pBot.jump_state == JUMP_RUN_UP)
   {
      if (did_shoot || pBot.f_grenade_found_time + 1.0f > gpGlobals->time)
         BotAbortJump(pBot, "interrupted");
      else
         BotJumpRunUp(pBot);
   }

   if (pBot.jump_state == JUMP_FLYING && !did_shoot && pBot.f_jump_state_time < gpGlobals->time)
      BotJumpLookAt(pBot, waypoints[pBot.jump_link.dst].origin, 0.0f);

   return pBot.jump_state != JUMP_NONE;
}
