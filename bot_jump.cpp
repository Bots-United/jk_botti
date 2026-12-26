//
// JK_Botti - be more human!
//
// bot_jump.cpp
//
// Jumps between waypoints that have no walkable path between them.
//

#include <string.h>
#include <math.h>
#include <limits.h>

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
#include "bot_jump.h"
#include "bot_camp.h"
#include "bot_lift.h"

extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int num_waypoints;
extern bot_skill_settings_t skill_settings[5];
extern bot_weapon_t weapon_defs[MAX_WEAPONS];
extern int submod_id;

#define MAX_JUMPS_PER_WAYPOINT 8
#define MAX_JUMP_HAZARDS       64

#define JUMP_MIN_SAVING        150.0f  // how much shorter the route must get
#define JUMP_MIN_DISTANCE      200.0f
#define JUMP_MAX_DISTANCE      800.0f  // between waypoints, including running before and after the jump
#define JUMP_MIN_MARGIN        24.0f   // from launch and landing to the edge
#define JUMP_MAX_MARGIN        96.0f
#define JUMP_SIDE_CLEARANCE    16.0f
#define JUMP_MAX_MISS          24.0f   // from the planned landing place
#define JUMP_FLIGHT_STEP       0.05f
#define JUMP_MAX_SLIDE         160.0f  // down along a wall
#define JUMP_MAX_FLIGHT_TIME   5.0f
#define JUMP_COMBAT_COOLDOWN   2.0f    // after interrupted jump

#define JUMP_MAX_FAILS         3
#define JUMP_AVOID_TIME        120.0f
#define JUMP_MAX_AVOID_TIME    1800.0f
#define JUMP_MAX_DUCK_TIME     5.0f    // more time for run-up near mines

#define RUNJUMP_MIN_DISTANCE   100.0f  // between waypoints
#define RUNJUMP_MIN_SPEED      100.0f
#define RUNJUMP_MAX_STEP       16.1f   // moving in one frame, for not running over the edge
#define RUNJUMP_RUN            48.0f   // gives full speed
#define RUNJUMP_MAX_UNEVEN     5.0f
#define RUNJUMP_MAX_SHORT      12.0f   // from the planned landing place
#define RUNJUMP_MAX_LONG       40.0f

// Limit is lower, as ledges are often just below the height that hurts.
#define DROP_MAX_FALL_SPEED    560.0f
#define DROP_MIN_DISTANCE      32.0f
#define JUMP_MAX_TURN          20.0f   // when starting to run
#define DROP_EDGE_STEP         4.0f
#define DROP_MAX_EDGE_STEPS    20
#define DROP_MAX_RUN           48.0f   // gives full speed
#define DROP_MAX_EDGE_DISTANCE 112.0f  // from launch place, edge has to be nearer
#define DROP_MAX_UNEVEN        40.0f   // floor that bot can fall to at different speeds

// Shot at floor from a lower angle is reflected and hurts the bot.
#define GAUSS_MIN_PITCH        35.0f
#define GAUSS_MAX_PITCH        88.0f
#define GAUSS_MIN_HEIGHT       40.0f    // lower places are reached without it
#define GAUSS_MAX_HEIGHT       700.0f
#define GAUSS_MIN_SAVING       300.0f
#define GAUSS_SPARE_AMMO       10       // left for fighting after the jump
#define GAUSS_CHARGE_STEP      0.05f
#define GAUSS_CHARGE_WINDOW    2        // steps, charge is not released exactly on time
#define GAUSS_ATTACK_CHARGE    0.5f
#define GAUSS_ATTACK_PITCH     38.0f
#define GAUSS_FLEE_CHARGE      0.75f
#define GAUSS_FLEE_PITCH       2.0f
#define GAUSS_COMBAT_MIN_JUMP  250.0f

#define COMBAT_LONGJUMP_DIRECTIONS  8
#define COMBAT_LONGJUMP_MIN_JUMP    200.0f
#define COMBAT_LONGJUMP_LENGTH      430.0f
#define COMBAT_LONGJUMP_MIN_RATING  0.4f
#define MAX_JUMP_PLACES             16

typedef struct
{
   Vector absmin, absmax;
   qboolean hurts;
} jump_hazard_t;

// Straight line between two waypoints
typedef struct
{
   Vector v_src, v_dst;  // player on the floor
   Vector v_dir;         // horizontal, from v_src to v_dst
   float distance;
   float run_up;         // how far bot can walk from v_src
   Vector v_edge;        // last place on the floor
   float run_out;        // how far bot can walk from v_dst towards v_src
   Vector v_far_edge;    // last place on the floor of that walk
} jump_line_t;


typedef struct
{
   float up_speed;
   float min_speed, max_speed;  // horizontal
   float plan_speed;            // some is left for errors
   float max_fall_speed;
   float run;                   // needed for getting the speed
} jump_flight_t;

enum { SEARCH_STRAIGHT, SEARCH_GAUSSJUMPS, SEARCH_DONE };

typedef struct
{
   jump_link_t links[MAX_JUMP_LINKS];
   int count;
   int first_of_src;  // links of the waypoint that is searched now
} jump_link_table_t;

static jump_link_table_t jump_tables[JUMP_LINK_TYPES];
static int jump_search_state = SEARCH_STRAIGHT;
static int jump_link_next_src = -1;  // -1 = search not started
static int jump_link_next_dst = 0;
static float jump_links_gravity = 0;  // cvars that links were made for
static float jump_links_maxspeed = 0;

static jump_hazard_t jump_hazards[MAX_JUMP_HAZARDS];
static int num_jump_hazards = -1;    // -1 = not searched yet


void JumpLinksReset(void)
{
   for (int type = 0; type < JUMP_LINK_TYPES; type++)
      jump_tables[type].count = jump_tables[type].first_of_src = 0;

   jump_search_state = SEARCH_STRAIGHT;
   jump_link_next_src = -1;
   jump_link_next_dst = 0;
   num_jump_hazards = -1;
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
   // player who falls through a ladder is caught by it
   static const char *names[] = { "trigger_hurt", "trigger_teleport", "trigger_push", "func_ladder" };
   qboolean is_full = FALSE;

   num_jump_hazards = 0;

   for (unsigned int i = 0; i < ARRAYSIZE(names); i++)
   {
      edict_t *pent = NULL;

      while ((pent = UTIL_FindEntityByClassname(pent, names[i])) != NULL)
      {
         // trigger is switched off, like the air strike of crossfire
         if (pent->v.solid == SOLID_NOT && strcmp(names[i], "func_ladder") != 0)
            continue;

         if (num_jump_hazards >= MAX_JUMP_HAZARDS)
         {
            is_full = TRUE;
            break;
         }

         jump_hazards[num_jump_hazards].absmin = pent->v.absmin;
         jump_hazards[num_jump_hazards].absmax = pent->v.absmax;
         jump_hazards[num_jump_hazards].hurts = (i == 0);
         num_jump_hazards++;
      }
   }

   if (is_full)
      UTIL_ConsolePrintf("Map has more than %d places to avoid in jumps, the rest are ignored.\n", MAX_JUMP_HAZARDS);
}


static const jump_hazard_t *JumpFindHazardAt(const Vector &v_origin)
{
   if (num_jump_hazards < 0)
      JumpFindHazards();

   for (int i = 0; i < num_jump_hazards; i++)
   {
      const jump_hazard_t &h = jump_hazards[i];

      if (v_origin.x + 16 > h.absmin.x && v_origin.x - 16 < h.absmax.x &&
          v_origin.y + 16 > h.absmin.y && v_origin.y - 16 < h.absmax.y &&
          v_origin.z + 36 > h.absmin.z && v_origin.z - 36 < h.absmax.z)
         return &h;
   }

   return NULL;
}


static qboolean JumpIsHazard(const Vector &v_origin)
{
   return JumpFindHazardAt(v_origin) != NULL;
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


// Floor that moves or breaks can be missing when bot gets there.
static qboolean JumpFloorStays(const edict_t *pFloor)
{
   static const char *names[] = {
      "func_door", "func_door_rotating", "momentary_door", "func_plat", "func_platrot", "func_train", "func_tracktrain",
      "func_trackchange", "func_trackautochange", "func_rotating", "func_pendulum", "func_conveyor", "func_wall_toggle",
      "func_breakable", "func_pushable" };

   if (FNullEnt(pFloor))
      return TRUE;

   for (unsigned int i = 0; i < ARRAYSIZE(names); i++)
      if (strcmp(STRING(pFloor->v.classname), names[i]) == 0)
         return FALSE;

   return TRUE;
}


// Find origin of player standing on dry and safe floor below v_origin.
static qboolean JumpFindFloor(const Vector &v_origin, float depth, Vector &v_floor, qboolean must_stay = FALSE)
{
   TraceResult tr;

   UTIL_TraceHull(v_origin, v_origin - Vector(0, 0, depth), ignore_monsters, human_hull, NULL, &tr);

   if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f || (must_stay && !JumpFloorStays(tr.pHit)))
      return FALSE;

   v_floor = tr.vecEndPos;

   return POINT_CONTENTS(v_floor - Vector(0, 0, 34)) == CONTENTS_EMPTY && !JumpIsHazard(v_floor);
}


// Follow the flight until player lands or hits a wall and slides down. Returns FALSE when place is not safe.
qboolean JumpFindLanding(const Vector &v_start, const Vector &v_velocity, IGNORE_MONSTERS igmon, edict_t *pSkip, Vector &v_land, qboolean must_stay)
{
   float gravity = CVAR_GET_FLOAT("sv_gravity");
   Vector v_from = v_start;
   TraceResult tr;

   for (float t = JUMP_FLIGHT_STEP; gravity * (t - JUMP_FLIGHT_STEP) - v_velocity.z <= FALL_HURT_SPEED && t < JUMP_MAX_FLIGHT_TIME; t += JUMP_FLIGHT_STEP)
   {
      Vector v_to = v_start + v_velocity * t;
      v_to.z -= 0.5f * gravity * t * t;

      UTIL_TraceHull(v_from, v_to, igmon, human_hull, pSkip, &tr);

      if (tr.fStartSolid || tr.fAllSolid || JumpIsHazard(tr.vecEndPos))
         return FALSE;

      if (tr.flFraction < 1.0f)
      {
         if (!JumpFindFloor(tr.vecEndPos, JUMP_MAX_SLIDE, v_land, must_stay))
            return FALSE;

         // wall does not slow down the fall, ceiling stops the way up
         float fall_speed = gravity * (t - JUMP_FLIGHT_STEP * (1.0f - tr.flFraction)) - v_velocity.z;
         if (tr.vecPlaneNormal.z < -0.7f)
            fall_speed = 0.0f;

         return fall_speed * fall_speed + 2.0f * gravity * (tr.vecEndPos.z - v_land.z) <= FALL_HURT_SPEED * FALL_HURT_SPEED;
      }

      v_from = v_to;
   }

   return FALSE;
}


// Does player get hurt by landing? Water, ladder, teleport and push stop the fall.
qboolean JumpFallHurts(const Vector &v_start, const Vector &v_velocity, int hull, edict_t *pSkip)
{
   const float gravity = CVAR_GET_FLOAT("sv_gravity");
   const Vector v_feet(0, 0, (hull == head_hull) ? -17 : -35);
   Vector v_pos = v_start, v_speed = v_velocity;
   TraceResult tr;

   for (float t = 0.0f; t < JUMP_MAX_FLIGHT_TIME; t += JUMP_FLIGHT_STEP)
   {
      Vector v_to = v_pos + v_speed * JUMP_FLIGHT_STEP;
      v_to.z -= 0.5f * gravity * JUMP_FLIGHT_STEP * JUMP_FLIGHT_STEP;

      UTIL_TraceHull(v_pos, v_to, ignore_monsters, hull, pSkip, &tr);

      if (tr.fStartSolid || tr.fAllSolid)
         return FALSE;

      v_pos = tr.vecEndPos;
      v_speed.z -= gravity * JUMP_FLIGHT_STEP * tr.flFraction;

      const jump_hazard_t *pHazard = JumpFindHazardAt(v_pos);
      if (pHazard != NULL)
         return pHazard->hurts;

      const int contents = POINT_CONTENTS(v_pos + v_feet);
      if (contents == CONTENTS_WATER)
         return FALSE;
      if (contents == CONTENTS_LAVA || contents == CONTENTS_SLIME)
         return TRUE;

      if (tr.flFraction < 1.0f)
      {
         if (tr.vecPlaneNormal.z > 0.1f)
            return -v_speed.z > FALL_HURT_SPEED;

         // slide along the wall
         v_speed = v_speed - tr.vecPlaneNormal * DotProduct(v_speed, tr.vecPlaneNormal);
      }
   }

   return TRUE;
}


// How far can player walk straight ahead before the floor ends. v_last is the last place on the floor, 16 units
// farther than the returned distance.
static float JumpWalkDistance(const Vector &v_floor, const Vector &v_dir, float max_distance, Vector &v_last)
{
   const float step = 16.0f;
   const Vector v_step_up(0, 0, 18);
   Vector v_pos = v_floor;
   float distance = 0;
   TraceResult tr;

   v_last = v_floor;

   while (distance + step <= max_distance)
   {
      Vector v_next = v_pos + v_dir * step + v_step_up;

      UTIL_TraceHull(v_pos + v_step_up, v_next, ignore_monsters, human_hull, NULL, &tr);

      if (tr.fStartSolid || tr.flFraction < 1.0f || !JumpFindFloor(v_next, 36.0f + 1.0f, v_pos))
         break;

      distance += step;
      v_last = v_pos;
   }

   // at the last position only the rear edge of player is on the floor
   return (distance > step) ? distance - step : 0.0f;
}


static float JumpWalkDistance(const Vector &v_floor, const Vector &v_dir, float max_distance)
{
   Vector v_last;

   return JumpWalkDistance(v_floor, v_dir, max_distance, v_last);
}


// Steps of JumpWalkDistance() can go over a hole that is little wider than the player, this is for checking the found way.
static qboolean JumpCanWalk(const Vector &v_from, const Vector &v_to, float *uneven = NULL)
{
   const float step = 2.0f;
   const Vector v_step_up(0, 0, 18);
   const Vector v_dir = (v_to - v_from).Make2D().Normalize();
   Vector v_pos = v_from;
   TraceResult tr;

   for (float left = (v_to - v_from).Make2D().Length(); left > step; left -= step)
   {
      Vector v_next = v_pos + v_dir * step + v_step_up;

      UTIL_TraceHull(v_pos + v_step_up, v_next, ignore_monsters, human_hull, NULL, &tr);
      if (tr.fStartSolid || tr.flFraction < 1.0f)
         return FALSE;

      if (!JumpFindFloor(v_next, 36.0f + 1.0f, v_pos))
         return FALSE;

      if (uneven)
         *uneven = MAX(*uneven, (float)fabs(v_pos.z - v_from.z));
   }

   return TRUE;
}


static qboolean JumpWaypointIsUsable(int index)
{
   return !(waypoints[index].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_LADDER | W_FL_CROUCH | W_FL_LIFT_START | W_FL_LIFT_END | W_FL_TELEPORT)) &&
          WaypointRouteFromTo(index, index) != WAYPOINT_UNREACHABLE;
}


// Jumps are faster than running, but charging and aiming gauss takes time
static float JumpLinkCost(const jump_link_t &link)
{
   float distance = (waypoints[link.dst].origin - waypoints[link.src].origin).Length();

   if (JumpHasStraightRun(link))
      return distance + (link.type == JUMP_LINK_DROP ? 50.0f : 100.0f);

   return distance * 0.6f + (link.type == JUMP_LINK_GAUSS ? 400.0f : 50.0f);
}


static float JumpLinkSaving(const jump_link_t &link)
{
   return WaypointDistanceFromTo(link.src, link.dst) - JumpLinkCost(link);
}


static jump_flight_t JumpFlightOfType(int type)
{
   if (type == JUMP_LINK_RUNJUMP)
   {
      // bot does not always have full speed at the launch
      const float speed = CVAR_GET_FLOAT("sv_maxspeed") * 0.97f;
      const jump_flight_t runjump = { JUMP_UP_SPEED, RUNJUMP_MIN_SPEED, speed, speed * 0.99f, DROP_MAX_FALL_SPEED, RUNJUMP_RUN };

      return runjump;
   }

   const jump_flight_t longjump = { LONGJUMP_UP_SPEED, (float)(LONGJUMP_SPEED * fcos(deg2rad(LONGJUMP_MAX_PITCH))), LONGJUMP_SPEED,
      LONGJUMP_SPEED * 0.97f, FALL_HURT_SPEED, 0.0f };

   return longjump;
}


// Horizontal speed that is needed for landing to the place, -1 when it is not possible.
static float JumpSpeed(const jump_flight_t &flight, const Vector &v_start, const Vector &v_land, float &time)
{
   time = JumpFlightTime(flight.up_speed, v_land.z - v_start.z);

   if (time <= 0.0f || CVAR_GET_FLOAT("sv_gravity") * time - flight.up_speed > flight.max_fall_speed)
      return -1.0f;

   float speed = (v_land - v_start).Make2D().Length() / time;

   return (speed > flight.max_speed || speed < flight.min_speed) ? -1.0f : speed;
}


static void JumpMeasureLine(const Vector &v_src, const Vector &v_dst, jump_line_t &line)
{
   line.v_src = v_src;
   line.v_dst = v_dst;
   line.v_dir = (v_dst - v_src).Make2D();
   line.distance = line.v_dir.Length();
   line.v_dir = line.v_dir.Normalize();
   line.run_up = JumpWalkDistance(v_src, line.v_dir, line.distance, line.v_edge);
   line.run_out = -1.0f;
}


// Find place for take-off and landing of long jump or normal jump, on straight line between waypoints.
static qboolean JumpFindJump(jump_line_t &line, jump_link_t &link)
{
   const jump_flight_t flight = JumpFlightOfType(link.type);
   const Vector &v_src = line.v_src, &v_dst = line.v_dst, &v_dir = line.v_dir;
   const float distance = line.distance, run_up = line.run_up;

   if (flight.run > 0.0f && run_up < flight.run + JUMP_MIN_MARGIN)
      return FALSE;

   if (line.run_out < 0.0f)
      line.run_out = JumpWalkDistance(v_dst, -v_dir, distance - run_up, line.v_far_edge);

   float time = JumpFlightTime(flight.up_speed, line.v_far_edge.z - line.v_edge.z);
   if (time <= 0.0f || (flight.run > 0.0f && time > JUMP_MAX_FLIGHT_TIME))
      return FALSE;

   const float run_out = line.run_out;
   float gap = distance - run_up - run_out;
   float spare = flight.plan_speed * time - gap;

   if (gap <= 0.0f || spare < 2.0f * JUMP_MIN_MARGIN)
      return FALSE;

   float margin_up = MIN(MIN(spare * 0.5f, JUMP_MAX_MARGIN), run_up - flight.run);
   float margin_out = MIN(MIN(spare - margin_up, JUMP_MAX_MARGIN), run_out);

   if (!JumpFindFloor(v_src + v_dir * (run_up - margin_up) + Vector(0, 0, 40), 80.0f, link.v_launch, TRUE) ||
       !JumpFindFloor(v_dst - v_dir * (run_out - margin_out) + Vector(0, 0, 40), 80.0f, link.v_land, TRUE))
      return FALSE;

   float speed = JumpSpeed(flight, link.v_launch, link.v_land, time);

   if (speed <= 0.0f)
      return FALSE;

   link.f_run = flight.run;

   // bot gets into the air on steps down, and is slower on slopes
   Vector v_run;
   float uneven = 0.0f;
   if (flight.run > 0.0f && (!JumpFindFloor(link.v_launch - v_dir * flight.run + Vector(0, 0, 40), 80.0f, v_run) ||
       !JumpCanWalk(v_run, link.v_launch, &uneven) || uneven > RUNJUMP_MAX_UNEVEN))
      return FALSE;

   // bot can land a little before the planned place
   if (link.type == JUMP_LINK_RUNJUMP && !JumpFindFloor(link.v_land - v_dir * RUNJUMP_MAX_SHORT + Vector(0, 0, 18), 36.0f + 1.0f, v_run))
      return FALSE;

   // there can be just floor, long jump is still faster than running
   if (link.type == JUMP_LINK_RUNJUMP && JumpCanWalk(link.v_launch, link.v_land))
      return FALSE;

   // bot does not hit the launch place exactly
   Vector v_velocity = v_dir * speed + Vector(0, 0, flight.up_speed);
   Vector v_side = Vector(-v_dir.y, v_dir.x, 0) * JUMP_SIDE_CLEARANCE;

   for (int side = -1; side <= 1; side++)
      if (!JumpFlightIsClear(link.v_launch + v_side * side + Vector(0, 0, 1), v_velocity, time, ignore_monsters, NULL))
         return FALSE;

   return JumpCanWalk(v_src, link.v_launch + v_dir * margin_up) &&
          JumpCanWalk(v_dst, link.v_land - v_dir * margin_out);
}


// Walk on from the last known floor in small steps until there is no floor. highest is updated from the floor on the way.
static qboolean JumpFindTakeOff(Vector v_pos, const Vector &v_dir, Vector &v_takeoff, float &highest)
{
   const Vector v_step_up(0, 0, 18);
   const float depth = 18.0f + 18.0f + 1.0f;
   TraceResult tr;

   for (int i = 0; i < DROP_MAX_EDGE_STEPS; i++)
   {
      Vector v_next = v_pos + v_dir * DROP_EDGE_STEP + v_step_up;

      UTIL_TraceHull(v_pos + v_step_up, v_next, ignore_monsters, human_hull, NULL, &tr);
      if (tr.fStartSolid || tr.flFraction < 1.0f)
         return FALSE;

      highest = MAX(highest, v_pos.z);

      if (JumpFindFloor(v_next, depth, v_pos, TRUE))
         continue;

      // no floor, or floor that cannot be used?
      UTIL_TraceHull(v_next, v_next - Vector(0, 0, depth), ignore_monsters, human_hull, NULL, &tr);
      v_takeoff = v_next - v_step_up;
      return !tr.fStartSolid && tr.flFraction >= 1.0f;
   }

   return FALSE;
}


static float JumpMaxDropHeight(void)
{
   return DROP_MAX_FALL_SPEED * DROP_MAX_FALL_SPEED / (2.0f * MAX(CVAR_GET_FLOAT("sv_gravity"), 1.0f));
}


// Fall from the edge without getting hurt. highest is the floor before the edge, which bot can leave at a small step.
static qboolean JumpFindDropLanding(const Vector &v_takeoff, const Vector &v_velocity, float highest, Vector &v_land)
{
   return JumpFindLanding(v_takeoff + Vector(0, 0, 1), v_velocity, ignore_monsters, NULL, v_land, TRUE) &&
          v_land.z <= highest && v_land.z >= highest - JumpMaxDropHeight();
}


// Can bot walk from v_from along the line, and is it then at the height of v_to?
static qboolean JumpIsSameFloor(const Vector &v_from, const Vector &v_to, const Vector &v_dir)
{
   const float distance = DotProduct(v_to - v_from, v_dir);
   Vector v_last;

   return JumpWalkDistance(v_from, v_dir, distance, v_last) + 32.0f >= distance && fabs(v_last.z - v_to.z) <= DROP_MAX_UNEVEN;
}


static qboolean JumpCanWalkTo(const Vector &v_floor, const Vector &v_to)
{
   const Vector v_way = (v_to - v_floor).Make2D();
   const float distance = v_way.Length();

   return JumpWalkDistance(v_floor, v_way.Normalize(), distance) + 32.0f >= distance;
}


// Wall of the ledge can be in the straight way to the waypoint, player slides along it.
static qboolean JumpCanWalkFromSide(const Vector &v_floor, const jump_line_t &line, const Vector &v_side)
{
   return JumpCanWalkTo(v_floor, line.v_dst) ||
          (DotProduct(line.v_dst - v_floor, line.v_dir) > 0.0f && JumpIsSameFloor(v_floor, line.v_dst + v_side, line.v_dir));
}


// Find place where bot can walk off a ledge. Bot can be slowed down at the edge, so falls at all speeds have to be safe.
static qboolean JumpFindDrop(const jump_line_t &line, jump_link_t &link)
{
   const float max_speed = CVAR_GET_FLOAT("sv_maxspeed");
   const Vector v_side = Vector(-line.v_dir.y, line.v_dir.x, 0) * JUMP_SIDE_CLEARANCE;
   Vector v_run, v_floor, v_takeoff, v_slow, v_fast;

   // room for stopping before the edge
   if (line.run_up < JUMP_MIN_MARGIN || line.run_up >= line.distance - 16.0f)
      return FALSE;

   link.f_run = MIN(line.run_up, DROP_MAX_RUN);

   if (!JumpFindFloor(line.v_edge - line.v_dir * 16.0f + Vector(0, 0, 18), 37.0f, link.v_launch, TRUE))
      return FALSE;

   JumpWalkDistance(link.v_launch, -line.v_dir, link.f_run, v_run);

   float highest = MAX(link.v_launch.z, v_run.z);

   if (!JumpFindTakeOff(line.v_edge, line.v_dir, v_takeoff, highest) ||
       !JumpFindDropLanding(v_takeoff, line.v_dir * max_speed, highest, v_fast) ||
       !JumpFindDropLanding(v_takeoff, Vector(0, 0, 0), highest, v_slow))
      return FALSE;

   for (int i = 1; i < 4; i++)
      if (!JumpFindDropLanding(v_takeoff, line.v_dir * (max_speed * i * 0.25f), highest, v_floor) ||
          v_floor.z > MAX(v_slow.z, v_fast.z) + DROP_MAX_UNEVEN || v_floor.z < MIN(v_slow.z, v_fast.z) - DROP_MAX_UNEVEN)
         return FALSE;

   // bot is not exactly on the line, and the edge can be at any angle to it
   for (int side = -1; side <= 1; side += 2)
   {
      Vector v_side_takeoff, v_side_slow, v_side_fast;

      // no hole right beside the way to the edge
      if (!JumpFindFloor(line.v_src + v_side * (0.25f * side) + Vector(0, 0, 18), 37.0f, v_floor) ||
          JumpWalkDistance(v_floor, line.v_dir, line.run_up + 16.0f) < line.run_up - 16.0f)
         return FALSE;

      if (!JumpFindFloor(line.v_edge - line.v_dir * 16.0f + v_side * side + Vector(0, 0, 18), 37.0f, v_floor, TRUE) ||
          !JumpFindTakeOff(v_floor, line.v_dir, v_side_takeoff, highest) ||
          !JumpFindDropLanding(v_side_takeoff, Vector(0, 0, 0), highest, v_side_slow) ||
          !JumpFindDropLanding(v_side_takeoff, line.v_dir * max_speed, highest, v_side_fast) ||
          fabs(v_side_slow.z - v_slow.z) > DROP_MAX_UNEVEN || fabs(v_side_fast.z - v_fast.z) > DROP_MAX_UNEVEN ||
          !JumpCanWalkFromSide(v_side_slow, line, v_side * side) || !JumpCanWalkFromSide(v_side_fast, line, v_side * side))
         return FALSE;
   }

   if (!JumpCanWalk(line.v_src, link.v_launch) || !JumpCanWalk(v_slow, line.v_dst) ||
       !JumpCanWalk(v_fast, line.v_dst))
      return FALSE;

   link.v_land = v_fast;

   // waypoint can be before, between or after the landing places
   if (DotProduct(v_slow - line.v_dst, line.v_dir) > 0.0f)
      return JumpIsSameFloor(line.v_dst, v_fast, line.v_dir);

   if (DotProduct(v_fast - line.v_dst, line.v_dir) > 0.0f && !JumpIsSameFloor(v_slow, v_fast, line.v_dir))
      return FALSE;

   return JumpIsSameFloor(v_slow, line.v_dst, line.v_dir);
}


// Find pitch for shooting that moves player to given distance and height with recoil, zero if there is none.
static float JumpGaussPitch(float kick, float distance, float height, float &time)
{
   float gravity = CVAR_GET_FLOAT("sv_gravity");
   float previous = 0.0f;

   // distance gets longer as the shot is aimed less down
   for (float pitch = GAUSS_MAX_PITCH; pitch >= GAUSS_MIN_PITCH; pitch -= 1.0f)
   {
      float up_speed = JUMP_UP_SPEED + kick * sinf(deg2rad(pitch));
      time = JumpFlightTime(up_speed, height);

      if (time <= 0.0f)
         return 0.0f;

      float reached = kick * cosf(deg2rad(pitch)) * time;

      if (reached >= distance)
      {
         if (gravity * time - up_speed > FALL_HURT_SPEED)
            return 0.0f;

         return pitch + (reached - distance) / (reached - previous);
      }

      previous = reached;
   }

   return 0.0f;
}


static float JumpGaussKick(float charge)
{
   return GAUSS_MAX_KICK * MIN(charge, GAUSS_MAX_CHARGE) / GAUSS_MAX_CHARGE;
}


// Find the shortest charge that takes player from one waypoint to other.
static qboolean JumpFindGaussjump(const Vector &v_src, const Vector &v_dst, jump_link_t &link)
{
   Vector v_dir = v_dst - v_src;
   float height = v_dir.z;
   v_dir.z = 0;
   float distance = v_dir.Length();
   v_dir = v_dir.Normalize();

   Vector v_right(-v_dir.y, v_dir.x, 0);
   Vector v_side = v_right * JUMP_SIDE_CLEARANCE;
   Vector v_floor;

   // jump does not end exactly to the middle
   for (int i = -1; i <= 1; i += 2)
      if (!JumpFindFloor(v_dst + v_dir * (i * JUMP_MAX_MISS) + Vector(0, 0, 18), 36.0f, v_floor) ||
          !JumpFindFloor(v_dst + v_right * (i * JUMP_MAX_MISS) + Vector(0, 0, 18), 36.0f, v_floor))
         return FALSE;

   int clear_steps = 0;

   for (float charge = GAUSS_MIN_CHARGE; charge < GAUSS_MAX_CHARGE + 0.01f; charge += GAUSS_CHARGE_STEP)
   {
      float kick = JumpGaussKick(charge);
      float time;
      float pitch = JumpGaussPitch(kick, distance, height, time);
      qboolean is_clear = pitch > 0.0f;

      if (is_clear)
      {
         Vector v_velocity = v_dir * (distance / time) + Vector(0, 0, JUMP_UP_SPEED + kick * sinf(deg2rad(pitch)));

         for (int side = -1; side <= 1 && is_clear; side++)
            is_clear = JumpFlightIsClear(v_src + v_side * side + Vector(0, 0, 1), v_velocity, time, ignore_monsters, NULL);
      }

      clear_steps = is_clear ? clear_steps + 1 : 0;

      if (clear_steps > GAUSS_CHARGE_WINDOW)
      {
         link.v_launch = v_src;
         link.v_land = v_dst;
         link.f_charge = charge - GAUSS_CHARGE_WINDOW * GAUSS_CHARGE_STEP;
         return TRUE;
      }
   }

   return FALSE;
}


static void JumpAddLink(const jump_link_t &link)
{
   jump_link_table_t &table = jump_tables[link.type];
   int worst = -1;
   float worst_saving = JumpLinkSaving(link);

   if (table.count < MAX_JUMP_LINKS && table.count - table.first_of_src < MAX_JUMPS_PER_WAYPOINT)
   {
      table.links[table.count++] = link;
      return;
   }

   // keep the most useful ones
   for (int i = table.first_of_src; i < table.count; i++)
   {
      float other = JumpLinkSaving(table.links[i]);

      if (other < worst_saving)
      {
         worst = i;
         worst_saving = other;
      }
   }

   if (worst != -1)
      table.links[worst] = link;
}


// Can link of this type be between these waypoints?
static qboolean JumpIsWantedLink(const jump_link_t &link)
{
   const Vector v_diff = waypoints[link.dst].origin - waypoints[link.src].origin;
   const float distance = v_diff.Make2D().Length();

   if (link.type == JUMP_LINK_GAUSS)
      return v_diff.z >= GAUSS_MIN_HEIGHT && v_diff.z <= GAUSS_MAX_HEIGHT && distance >= 1.0f && JumpLinkSaving(link) >= GAUSS_MIN_SAVING;

   if (JumpLinkSaving(link) < JUMP_MIN_SAVING)
      return FALSE;

   if (link.type == JUMP_LINK_DROP)
      return v_diff.z < -1.0f && v_diff.z > -JumpMaxDropHeight() - 64.0f && distance >= DROP_MIN_DISTANCE;

   return v_diff.z >= -250.0f && v_diff.z <= 80.0f &&
          distance >= (link.type == JUMP_LINK_RUNJUMP ? RUNJUMP_MIN_DISTANCE : JUMP_MIN_DISTANCE);
}


// Returns FALSE when pair was rejected without slow checks.
static qboolean JumpFindLinkBetween(int src, int dst)
{
   const qboolean is_gauss = jump_search_state == SEARCH_GAUSSJUMPS;
   Vector v_diff = waypoints[dst].origin - waypoints[src].origin;

   if (dst == src || v_diff.Make2D().Length() > JUMP_MAX_DISTANCE || !JumpWaypointIsUsable(dst))
      return FALSE;

   qboolean is_wanted[JUMP_LINK_TYPES];
   qboolean is_any_wanted = FALSE;
   jump_link_t link;

   link.src = src;
   link.dst = dst;
   link.f_charge = is_gauss ? GAUSS_MIN_CHARGE : 0.0f;
   link.f_run = 0.0f;
   link.fails = 0;
   link.f_avoid_until = 0.0f;
   link.f_avoid_time = JUMP_AVOID_TIME;

   for (link.type = 0; link.type < JUMP_LINK_TYPES; link.type++)
   {
      is_wanted[link.type] = (link.type == JUMP_LINK_GAUSS) == is_gauss && JumpIsWantedLink(link);
      is_any_wanted |= is_wanted[link.type];
   }

   // never jump to a place that has no way back
   if (!is_any_wanted || WaypointDistanceFromTo(dst, src) >= WAYPOINT_MAX_DISTANCE)
      return FALSE;

   Vector v_src, v_dst;
   if (!JumpFindFloor(waypoints[src].origin + Vector(0, 0, 2), 64.0f, v_src, TRUE) ||
       !JumpFindFloor(waypoints[dst].origin + Vector(0, 0, 2), 64.0f, v_dst, TRUE))
      return TRUE;

   if (is_gauss)
   {
      link.type = JUMP_LINK_GAUSS;
      if (JumpFindGaussjump(v_src, v_dst, link))
         JumpAddLink(link);
      return TRUE;
   }

   jump_line_t line;
   JumpMeasureLine(v_src, v_dst, line);

   link.type = JUMP_LINK_LONGJUMP;
   if (is_wanted[JUMP_LINK_LONGJUMP] && JumpFindJump(line, link))
      JumpAddLink(link);

   // drop is as fast as normal jump, and it is easier
   link.type = JUMP_LINK_DROP;
   if (is_wanted[JUMP_LINK_DROP] && JumpFindDrop(line, link))
   {
      JumpAddLink(link);
      return TRUE;
   }

   link.type = JUMP_LINK_RUNJUMP;
   if (is_wanted[JUMP_LINK_RUNJUMP] && JumpFindJump(line, link))
      JumpAddLink(link);

   return TRUE;
}


// Returns TRUE when the step was a slow one.
static qboolean JumpSearchNext(void)
{
   qboolean is_slow = FALSE;

   if (jump_link_next_dst == 0)
      for (int type = 0; type < JUMP_LINK_TYPES; type++)
         jump_tables[type].first_of_src = jump_tables[type].count;

   if (JumpWaypointIsUsable(jump_link_next_src))
      is_slow = JumpFindLinkBetween(jump_link_next_src, jump_link_next_dst);
   else
      jump_link_next_dst = num_waypoints;

   if (++jump_link_next_dst < num_waypoints)
      return is_slow;

   jump_link_next_dst = 0;

   if (++jump_link_next_src < num_waypoints)
      return is_slow;

   jump_link_next_src = 0;

   if (++jump_search_state == SEARCH_DONE)
      UTIL_ConsolePrintf("Found %d places for long jump over gaps, %d for gauss jump, %d for walking off a ledge and %d for normal jump.\n",
                         jump_tables[JUMP_LINK_LONGJUMP].count, jump_tables[JUMP_LINK_GAUSS].count, jump_tables[JUMP_LINK_DROP].count,
                         jump_tables[JUMP_LINK_RUNJUMP].count);

   return is_slow;
}


// Search links in small parts, starts when route matrix is ready. Returns TRUE when search is done.
qboolean JumpLinksThink(double end_time)
{
   float gravity = CVAR_GET_FLOAT("sv_gravity");
   float maxspeed = CVAR_GET_FLOAT("sv_maxspeed");

   if (gravity != jump_links_gravity || maxspeed != jump_links_maxspeed)
   {
      JumpLinksReset();
      jump_links_gravity = gravity;
      jump_links_maxspeed = maxspeed;
   }

   if (num_waypoints == 0 || jump_search_state == SEARCH_DONE)
      return TRUE;

   if (WaypointRouteFromTo(0, 0) == WAYPOINT_UNREACHABLE)
      return FALSE;

   if (jump_link_next_src < 0)
      jump_link_next_src = 0;

   while (jump_search_state != SEARCH_DONE && UTIL_GetSecs() < end_time)
   {
      // most pairs are rejected fast, check time after each slow one
      for (int i = 0; i < 16 && jump_search_state != SEARCH_DONE; i++)
         if (JumpSearchNext())
            break;
   }

   return jump_search_state == SEARCH_DONE;
}


static int BotGaussAmmo(const bot_t &pBot)
{
   int index = weapon_defs[VALVE_WEAPON_GAUSS].iAmmo1;

   return (index >= 0 && index < MAX_AMMO_SLOTS) ? pBot.m_rgAmmo[index] : 0;
}


// Recoil is known only for games with the original gauss.
static qboolean BotCanGaussJump(bot_t &pBot, float charge)
{
   if (!skill_settings[pBot.bot_skill].can_taujump || !BotIsCarryingWeapon(pBot, VALVE_WEAPON_GAUSS) ||
       (submod_id != SUBMOD_HLDM && submod_id != SUBMOD_OP4))
      return FALSE;

   // one for starting and then one for each 0.1s after minimum charge
   int needed = 2 + (int)((charge - GAUSS_MIN_CHARGE) * 10.0f + 0.5f);

   return BotGaussAmmo(pBot) >= needed + GAUSS_SPARE_AMMO;
}


// Draw links that start from the waypoint.
void JumpLinksShow(edict_t *pPlayer, int waypoint)
{
   static const int colors[JUMP_LINK_TYPES][3] = { { 0, 250, 0 }, { 0, 250, 250 }, { 250, 120, 0 }, { 250, 250, 0 } };

   for (int type = 0; type < JUMP_LINK_TYPES; type++)
   {
      for (int i = 0; i < jump_tables[type].count; i++)
      {
         const jump_link_t &link = jump_tables[type].links[i];

         if (link.src == waypoint)
            UTIL_DrawBeam(pPlayer, link.v_launch, link.v_land, 10, 2, colors[type][0], colors[type][1], colors[type][2], 200, 10);
      }
   }
}


// Does bot use jumps on the way to current goal? Decided once for each goal.
static void BotDecideJumpsForGoal(bot_t &pBot)
{
   const bot_skill_settings_t &skill = skill_settings[pBot.bot_skill];

   if (pBot.jump_goal == pBot.waypoint_goal)
      return;

   pBot.jump_goal = pBot.waypoint_goal;
   pBot.jump_launch_waypoint = -1;
   pBot.b_jump_for_goal = pBot.waypoint_goal != -1 && RANDOM_LONG2(1, 100) <= skill.route_longjump_frequency;
   pBot.b_gaussjump_for_goal = RANDOM_LONG2(1, 100) <= skill.route_taujump_frequency;
   pBot.b_drop_for_goal = RANDOM_LONG2(1, 100) <= skill.route_drop_frequency;
   pBot.b_runjump_for_goal = RANDOM_LONG2(1, 100) <= skill.route_jump_frequency;
}


qboolean BotWantsRouteLongjump(bot_t &pBot)
{
   BotDecideJumpsForGoal(pBot);

   return pBot.b_jump_for_goal && pBot.b_longjump && skill_settings[pBot.bot_skill].can_longjump;
}


static qboolean JumpHasLinks(void)
{
   for (int type = 0; type < JUMP_LINK_TYPES; type++)
      if (jump_tables[type].count > 0)
         return TRUE;

   return FALSE;
}


static qboolean BotWantsJumpLinks(bot_t &pBot)
{
   if (!JumpHasLinks() || pBot.pBotEnemy != NULL || pBot.b_in_water || pBot.b_on_ladder)
      return FALSE;

   BotDecideJumpsForGoal(pBot);

   return pBot.f_jump_retry_time <= gpGlobals->time;
}


static const char *BotJumpName(const bot_t &pBot)
{
   static const char *names[JUMP_LINK_TYPES] = { "jump", "gaussjump", "drop", "runjump" };

   return names[pBot.jump_link.type];
}


static Vector JumpRunStart(const jump_link_t &link)
{
   return link.v_launch - (link.v_land - link.v_launch).Make2D().Normalize() * link.f_run;
}


// Bot ducks near the mines, and cannot jump or run. In the air it cannot duck under them.
static qboolean BotJumpIsMined(bot_t &pBot, const jump_link_t &link)
{
   return BotIsNearTeamTripmine(pBot, link.v_launch, JUMP_MIN_MARGIN, 0.0f) ||
          BotIsNearTeamTripmine(pBot, link.v_land, JUMP_MIN_MARGIN, 0.0f) ||
          (link.f_run > 0.0f && BotIsNearTeamTripmine(pBot, JumpRunStart(link), JUMP_MIN_MARGIN, 0.0f));
}


static qboolean BotCanUseJumpLink(bot_t &pBot, const jump_link_t &link)
{
   if (link.f_avoid_until > gpGlobals->time)
      return FALSE;

   if (link.type == JUMP_LINK_GAUSS && !BotCanGaussJump(pBot, link.f_charge))
      return FALSE;

   return !BotJumpIsMined(pBot, link);
}


// Select shorter route with jump instead of walking to next_waypoint. Returns the next waypoint, which
// is on the other side of the gap when bot is at the place for jumping.
int BotJumpSelectRoute(bot_t &pBot, int next_waypoint)
{
   int src = pBot.curr_waypoint_index;
   int goal = pBot.waypoint_goal;
   const jump_link_t *pBest = NULL;

   pBot.jump_launch_waypoint = -1;

   if (!BotWantsJumpLinks(pBot))
      return next_waypoint;

   qboolean use_type[JUMP_LINK_TYPES];
   use_type[JUMP_LINK_LONGJUMP] = BotWantsRouteLongjump(pBot);
   use_type[JUMP_LINK_GAUSS] = pBot.b_gaussjump_for_goal && BotCanGaussJump(pBot, GAUSS_MIN_CHARGE);
   use_type[JUMP_LINK_DROP] = pBot.b_drop_for_goal;
   use_type[JUMP_LINK_RUNJUMP] = pBot.b_runjump_for_goal && pBot.f_max_speed >= jump_links_maxspeed &&
      pBot.f_max_speed * pBot.f_frame_time <= RUNJUMP_MAX_STEP;

   float best_distance = WaypointDistanceFromTo(src, goal) - JUMP_MIN_SAVING;

   for (int type = 0; type < JUMP_LINK_TYPES; type++)
   {
      for (int i = 0; use_type[type] && i < jump_tables[type].count; i++)
      {
         const jump_link_t &link = jump_tables[type].links[i];
         float distance = WaypointDistanceFromTo(src, link.src) + JumpLinkCost(link) + WaypointDistanceFromTo(link.dst, goal);

         if (distance < best_distance && BotCanUseJumpLink(pBot, link))
         {
            pBest = &link;
            best_distance = distance;
         }
      }
   }

   if (pBest == NULL)
      return next_waypoint;

   pBot.jump_launch_waypoint = pBest->src;

   if (pBest->src != src)
      return WaypointRouteFromTo(src, pBest->src);

   // waypoint is passed also when bot runs below it
   Vector v_offset = waypoints[src].origin - pBot.pEdict->v.origin;
   if (fabs(v_offset.z) > 40.0f)
      return next_waypoint;

   // bots that turn slowly pass waypoints from farther away
   if (v_offset.Make2D().Length() > 100.0f &&
       (v_offset.Make2D().Length() > 200.0f || !JumpCanWalk(pBot.pEdict->v.origin, JumpRunStart(*pBest))))
      return next_waypoint;

   pBot.jump_state = JUMP_RUN_UP;
   pBot.jump_link = *pBest;
   pBot.v_jump_move = Vector(0, 0, 0);
   pBot.f_jump_state_time = pBot.f_jump_start_time = gpGlobals->time;
   pBot.f_gauss_charge_start = 0;

   BotTrace(pBot, "%s: start %d -> %d", BotJumpName(pBot), pBot.jump_link.src, pBot.jump_link.dst);

   return pBot.jump_link.dst;
}


void BotStopJump(bot_t &pBot)
{
   pBot.jump_state = JUMP_NONE;
   pBot.f_gauss_charge_start = 0;
   pBot.f_longjump_time = 0;
}


// Stop also when preparing for the jump.
void BotInterruptJump(bot_t &pBot)
{
   // charged shot cannot be cancelled, shoot at enemy if possible. Nothing is charged before gauss has taken ammo.
   if (pBot.f_gauss_charge_start > 0.0f && pBot.jump_state == JUMP_RUN_UP && BotGaussAmmo(pBot) < pBot.gauss_charge_ammo)
   {
      pBot.charging_weapon_id = VALVE_WEAPON_GAUSS;
      pBot.f_secondary_charging = gpGlobals->time;
      pBot.f_shoot_time = gpGlobals->time;
      pBot.f_gauss_hold_time = gpGlobals->time + 1.5f;
   }

   BotStopJump(pBot);
}


// Something in the map or other player can be in the way, that is not known when links are searched.
static void BotCountJumpResult(bot_t &pBot, qboolean landed)
{
   jump_link_table_t &table = jump_tables[pBot.jump_link.type];

   for (int i = 0; i < table.count; i++)
   {
      jump_link_t &link = table.links[i];

      if (link.src != pBot.jump_link.src || link.dst != pBot.jump_link.dst)
         continue;

      link.fails = landed ? 0 : link.fails + 1;
      if (landed)
         link.f_avoid_time = JUMP_AVOID_TIME;
      if (link.fails >= JUMP_MAX_FAILS)
      {
         link.fails = 0;
         link.f_avoid_until = gpGlobals->time + link.f_avoid_time;
         link.f_avoid_time = MIN(link.f_avoid_time * 2.0f, JUMP_MAX_AVOID_TIME);
         BotTrace(pBot, "%s: gave up %d -> %d", BotJumpName(pBot), link.src, link.dst);
      }
      return;
   }
}


// Give up and find way from where the bot is now.
static void BotAbortJump(bot_t &pBot, const char *reason)
{
   BotTrace(pBot, "%s: %s %d -> %d", BotJumpName(pBot), reason, pBot.jump_link.src, pBot.jump_link.dst);

   BotInterruptJump(pBot);

   if (pBot.jump_link.src < 0)
   {
      pBot.f_combat_longjump = MAX(pBot.f_combat_longjump, gpGlobals->time + JUMP_COMBAT_COOLDOWN);
      pBot.f_combat_gaussjump_time = MAX(pBot.f_combat_gaussjump_time, gpGlobals->time + JUMP_COMBAT_COOLDOWN);
      return;
   }

   if (!JumpHasStraightRun(pBot.jump_link))
      pBot.stats.jumps_failed++;
   pBot.f_jump_retry_time = gpGlobals->time + 10.0f;
   pBot.jump_launch_waypoint = -1;
   pBot.curr_waypoint_index = -1;
}


static void BotMissJump(bot_t &pBot, const char *reason)
{
   BotAbortJump(pBot, reason);
   if (pBot.jump_link.type == JUMP_LINK_DROP)
      pBot.stats.drops_failed++;
   else if (pBot.jump_link.type == JUMP_LINK_RUNJUMP)
      pBot.stats.runjumps_failed++;
   BotCountJumpResult(pBot, FALSE);
}


// Without a killer it was the map that killed the bot, for example a pit below a blocked jump.
void BotDieInJump(bot_t &pBot)
{
   if (pBot.jump_state == JUMP_NONE)
      return;

   pBot.f_gauss_charge_start = 0;
   if (pBot.killer_edict == NULL)
      BotMissJump(pBot, "died");
   else
      BotAbortJump(pBot, "killed");
   pBot.f_jump_retry_time = 0;
}


static void BotJumpLookAt(bot_t &pBot, const Vector &v_target, float pitch)
{
   edict_t *pEdict = pBot.pEdict;

   pEdict->v.idealpitch = pitch;
   pEdict->v.ideal_yaw = UTIL_VecToAngles(v_target - pEdict->v.origin).y;
   BotFixIdealYaw(pEdict);
}


// Hold secondary attack. Returns charge time, zero until charging has started.
static float BotJumpChargeGauss(bot_t &pBot)
{
   int ammo = BotGaussAmmo(pBot);

   if (BotIsDetonatingSatchel(pBot))
      return 0.0f;

   if (pBot.current_weapon.iId != VALVE_WEAPON_GAUSS)
   {
      UTIL_SelectItem(pBot.pEdict, "weapon_gauss");
      pBot.current_weapon_index = -1;
      pBot.f_gauss_charge_start = 0;
      return 0.0f;
   }

   pBot.pEdict->v.button |= IN_ATTACK2;

   // gauss takes the first ammo when charging starts
   if (pBot.f_gauss_charge_start <= 0.0f || ammo >= pBot.gauss_charge_ammo)
   {
      // ammo count is one frame late
      pBot.f_gauss_charge_start = gpGlobals->time - pBot.f_frame_time;
      pBot.gauss_charge_ammo = ammo;
      return 0.0f;
   }

   // ammo picked up while charging does not restart the charge
   pBot.gauss_charge_ammo = INT_MAX;

   return gpGlobals->time - pBot.f_gauss_charge_start;
}


// Velocity after jumping and releasing the charged shot now.
static Vector BotGaussJumpVelocity(const bot_t &pBot, float charge)
{
   const edict_t *pEdict = pBot.pEdict;
   Vector v_velocity = pEdict->v.velocity - UTIL_AnglesToForward(pEdict->v.v_angle) * JumpGaussKick(charge);

   v_velocity.z = v_velocity.z - pEdict->v.velocity.z + JUMP_UP_SPEED;

   return v_velocity;
}


static void BotJumpTakeOff(bot_t &pBot, float time)
{
   edict_t *pEdict = pBot.pEdict;

   // direction was checked, keep it
   pEdict->v.idealpitch = pEdict->v.v_angle.x;
   pEdict->v.ideal_yaw = pEdict->v.v_angle.y;
   pEdict->v.pitch_speed = pEdict->v.yaw_speed = 0;

   pBot.f_longjump_time = gpGlobals->time + time;
   pBot.f_jump_health = pEdict->v.health;
   pBot.jump_state = JUMP_FLYING;
   if (pBot.jump_link.src < 0)
      pBot.stats.combat_jumps++;
   pBot.f_jump_state_time = gpGlobals->time;
}


static void BotGaussTakeOff(bot_t &pBot, float time)
{
   pBot.pEdict->v.button &= ~(IN_ATTACK2 | IN_DUCK);
   pBot.pEdict->v.button |= IN_JUMP;
   pBot.f_gauss_charge_start = 0;

   BotJumpTakeOff(pBot, time);
}


// Stand at the launch place and shoot away from the landing place.
static void BotGaussJumpRunUp(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   const jump_link_t &link = pBot.jump_link;
   Vector v_offset = (link.v_launch - pEdict->v.origin).Make2D();
   qboolean at_launch = v_offset.Length() <= JUMP_MIN_MARGIN;

   pBot.v_jump_move = v_offset * 5.0f;
   if (pBot.v_jump_move.Length() > pBot.f_max_speed)
      pBot.v_jump_move = pBot.v_jump_move.Normalize() * pBot.f_max_speed;

   float charge = (pBot.f_gauss_charge_start > 0.0f) ? BotJumpChargeGauss(pBot) : 0.0f;

   // aim for the speed that is still missing
   Vector v_from = at_launch ? pEdict->v.origin : link.v_launch;
   Vector v_wanted = link.v_land - v_from;
   float height = v_wanted.z;
   float time;
   float pitch = JumpGaussPitch(JumpGaussKick(MAX(charge, link.f_charge + GAUSS_CHARGE_STEP)), v_wanted.Make2D().Length(), height, time);

   if (pitch > 0.0f)
   {
      v_wanted = v_wanted.Make2D() * (1.0f / time);
      if (at_launch)
         v_wanted = v_wanted - pEdict->v.velocity.Make2D();

      pEdict->v.idealpitch = pitch;
      pEdict->v.ideal_yaw = UTIL_VecToAngles(-v_wanted).y;
      BotFixIdealYaw(pEdict);
   }

   // charging and aiming must be ready at the same time
   if (pitch > 0.0f && pBot.f_gauss_charge_start <= 0.0f && v_offset.Length() < pBot.f_max_speed * link.f_charge &&
       fabs(UTIL_WrapAngle(pEdict->v.ideal_yaw - pEdict->v.v_angle.y)) < 30.0f && fabs(pitch - pEdict->v.v_angle.x) < 20.0f)
      BotJumpChargeGauss(pBot);

   if (charge > link.f_charge + 0.5f)
   {
      BotMissJump(pBot, "missed launch");
      return;
   }

   if (!at_launch || charge < link.f_charge || !pBot.b_on_ground || pBot.b_ducking || pEdict->v.v_angle.x < GAUSS_MIN_PITCH - 2.0f)
      return;

   Vector v_velocity = BotGaussJumpVelocity(pBot, charge);
   time = JumpFlightTime(v_velocity.z, height);

   // less skilled do not aim as well
   Vector v_miss = pEdict->v.origin + v_velocity * time - link.v_land;
   if (time <= 0.0f || v_miss.Make2D().Length() > JUMP_MAX_MISS + 8.0f * pBot.bot_skill ||
       CVAR_GET_FLOAT("sv_gravity") * time - v_velocity.z > FALL_HURT_SPEED ||
       !JumpFlightIsClear(pEdict->v.origin + Vector(0, 0, 1), v_velocity, time, dont_ignore_monsters, pEdict))
      return;

   BotGaussTakeOff(pBot, time);
}


// Run to the direction of the jump looking backwards. Direction is kept as enemy may get out of sight.
static void BotGaussCombatRunUp(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   jump_link_t &link = pBot.jump_link;
   const Vector &v_dir = pBot.v_combat_jump_dir;
   Vector v_floor;

   pBot.v_jump_move = v_dir * pBot.f_max_speed;
   if (!JumpFindFloor(pEdict->v.origin + v_dir * 48.0f + Vector(0, 0, 18), 72.0f, v_floor))
      pBot.v_jump_move = Vector(0, 0, 0);

   pEdict->v.idealpitch = (link.src == JUMP_FLEE) ? GAUSS_FLEE_PITCH : GAUSS_ATTACK_PITCH;
   pEdict->v.ideal_yaw = UTIL_VecToAngles(-v_dir).y;
   BotFixIdealYaw(pEdict);

   float charge = BotJumpChargeGauss(pBot);

   if (charge < link.f_charge || !pBot.b_on_ground || pBot.b_ducking ||
       fabs(pEdict->v.idealpitch - pEdict->v.v_angle.x) > 3.0f ||
       fabs(UTIL_WrapAngle(pEdict->v.ideal_yaw - pEdict->v.v_angle.y)) > 10.0f)
      return;

   if (JumpFindLanding(pEdict->v.origin + Vector(0, 0, 1), BotGaussJumpVelocity(pBot, charge), dont_ignore_monsters, pEdict, link.v_land) &&
       (link.v_land - pEdict->v.origin).Make2D().Length() > GAUSS_COMBAT_MIN_JUMP)
   {
      BotTrace(pBot, "gaussjump: %s", (link.src == JUMP_FLEE) ? "flee" : "attack");
      BotGaussTakeOff(pBot, JUMP_MAX_FLIGHT_TIME);
   }
}


static void BotStartCombatJump(bot_t &pBot, int type, const Vector &v_dir, int link_type, float charge)
{
   pBot.jump_link.type = link_type;
   pBot.jump_link.src = pBot.jump_link.dst = type;
   pBot.jump_link.v_launch = pBot.pEdict->v.origin;
   pBot.jump_link.f_charge = charge;
   pBot.v_combat_jump_dir = v_dir;
   pBot.jump_state = JUMP_RUN_UP;
   pBot.f_jump_state_time = gpGlobals->time;
   pBot.f_gauss_charge_start = 0;
}


// Get away from enemy when losing, or closer to enemy that is far away.
static qboolean BotStartCombatGaussJump(bot_t &pBot)
{
   const bot_skill_settings_t &skill = skill_settings[pBot.bot_skill];
   edict_t *pEdict = pBot.pEdict;
   int type;

   if (pBot.f_combat_gaussjump_time > gpGlobals->time || BotIsDetonatingSatchel(pBot) || !BotCanGaussJump(pBot, GAUSS_FLEE_CHARGE))
      return FALSE;

   float distance = (pBot.pBotEnemy->v.origin - pEdict->v.origin).Length();

   if (pEdict->v.health <= skill.flee_taujump_health && distance <= skill.flee_taujump_distance)
      type = JUMP_FLEE;
   else if (!pBot.b_low_health && distance >= skill.attack_taujump_distance)
      type = JUMP_ATTACK;
   else
      return FALSE;

   pBot.f_combat_gaussjump_time = gpGlobals->time + RANDOM_FLOAT2(2.0f, 5.0f);

   if (RANDOM_LONG2(1, 100) > ((type == JUMP_FLEE) ? skill.flee_taujump_frequency : skill.attack_taujump_frequency))
      return FALSE;

   Vector v_dir = (pBot.pBotEnemy->v.origin - pEdict->v.origin).Make2D().Normalize();
   if (type == JUMP_FLEE)
      v_dir = -v_dir;

   // is there room for the jump?
   float pitch = deg2rad((type == JUMP_FLEE) ? GAUSS_FLEE_PITCH : GAUSS_ATTACK_PITCH);
   float charge = (type == JUMP_FLEE) ? GAUSS_FLEE_CHARGE : GAUSS_ATTACK_CHARGE;
   float kick = JumpGaussKick(charge);
   Vector v_velocity = v_dir * (pBot.f_max_speed + kick * cosf(pitch));
   v_velocity.z = JUMP_UP_SPEED + kick * sinf(pitch);

   if (!JumpFindLanding(pEdict->v.origin + Vector(0, 0, 1), v_velocity, dont_ignore_monsters, pEdict, pBot.jump_link.v_land) ||
       (pBot.jump_link.v_land - pEdict->v.origin).Make2D().Length() < GAUSS_COMBAT_MIN_JUMP)
      return FALSE;

   BotStartCombatJump(pBot, type, v_dir, JUMP_LINK_GAUSS, charge);

   return TRUE;
}


typedef struct
{
   Vector v_items[MAX_JUMP_PLACES];
   Vector v_explosives[MAX_JUMP_PLACES];
   int num_items;
   int num_explosives;
} jump_places_t;


static qboolean BotWantsItemInCombat(bot_t &pBot, edict_t *pItem)
{
   const char *name = STRING(pItem->v.classname);

   if (pItem->v.effects & EF_NODRAW)
      return FALSE;

   if (strcmp(name, "item_healthkit") == 0)
      return pBot.pEdict->v.health < 80.0f;

   if (strcmp(name, "item_battery") == 0)
      return pBot.pEdict->v.armorvalue < 60.0f;

   if (strncmp(name, "weapon_", 7) == 0)
      for (int i = 0; weapon_select[i].iId; i++)
         if (strcmp(name, weapon_select[i].weapon_name) == 0)
            return !BotIsCarryingWeapon(pBot, weapon_select[i].iId) && !weapon_select[i].avoid_this_gun;

   return FALSE;
}


static void BotFindJumpPlaces(bot_t &pBot, jump_places_t &places)
{
   edict_t *pent = NULL;

   places.num_items = places.num_explosives = 0;

   while ((pent = UTIL_FindEntityInSphere(pent, pBot.pEdict->v.origin, 2.0f * COMBAT_LONGJUMP_LENGTH)) != NULL)
   {
      if (FIsClassname("monster_satchel", pent) || FIsClassname("monster_tripmine", pent) || FIsClassname("grenade", pent))
      {
         if (places.num_explosives < MAX_JUMP_PLACES)
            places.v_explosives[places.num_explosives++] = pent->v.origin;
      }
      else if (places.num_items < MAX_JUMP_PLACES && BotWantsItemInCombat(pBot, pent))
         places.v_items[places.num_items++] = pent->v.origin;
   }
}


static qboolean JumpIsNear(const Vector *v_places, int count, const Vector &v_origin, float distance)
{
   for (int i = 0; i < count; i++)
      if ((v_places[i] - v_origin).Length() < distance)
         return TRUE;

   return FALSE;
}


// How good is it to be at v_land after the jump, about 1.0 for a good one.
static float BotRateCombatLongjump(bot_t &pBot, int type, const Vector &v_land, float distance)
{
   const Vector &v_enemy = pBot.pBotEnemy->v.origin;
   Vector v_jump = (v_land - pBot.pEdict->v.origin).Make2D().Normalize();
   Vector v_to_enemy = (v_enemy - pBot.pEdict->v.origin).Make2D().Normalize();
   float new_distance = (v_enemy - v_land).Length();
   float side = fabs(v_jump.x * v_to_enemy.y - v_jump.y * v_to_enemy.x);

   if (type == JUMP_FLEE)
   {
      TraceResult tr;
      UTIL_TraceLine(v_enemy + pBot.pBotEnemy->v.view_ofs, v_land, ignore_monsters, pBot.pBotEnemy, &tr);

      return (new_distance - distance) / COMBAT_LONGJUMP_LENGTH + 0.3f * side + (tr.flFraction < 1.0f ? 1.0f : 0.0f);
   }

   // too close to aim
   if (new_distance < 80.0f)
      return 0.0f;

   if (type == JUMP_ATTACK)
      return (distance - new_distance) / COMBAT_LONGJUMP_LENGTH + 0.3f * side;

   float wanted_distance = MIN(pBot.current_opt_distance, distance);

   return side - fabs(new_distance - wanted_distance) / 800.0f;
}


// Long jump is fast and hard to hit. Better bots know where to jump and see more uses for it.
static qboolean BotStartCombatLongjump(bot_t &pBot)
{
   const bot_skill_settings_t &skill = skill_settings[pBot.bot_skill];
   edict_t *pEdict = pBot.pEdict;
   const qboolean is_tactical = pBot.bot_skill <= SKILL2 - 1;

   if (!pBot.b_longjump || !skill.can_longjump || pBot.f_combat_longjump > gpGlobals->time ||
       pEdict->v.velocity.Make2D().Length() < 50.0f)
      return FALSE;

   // no fixed rhythm
   pBot.f_combat_longjump = gpGlobals->time + RANDOM_FLOAT2(0.3f, 1.5f);

   if (RANDOM_LONG2(1, 100) > skill.random_longjump_frequency)
      return FALSE;

   Vector v_enemy = pBot.pBotEnemy->v.origin - pEdict->v.origin;
   float distance = v_enemy.Length();
   int type = JUMP_DODGE;

   if (pBot.b_low_health || (pEdict->v.health < 50.0f && pBot.f_last_time_attacked > gpGlobals->time - 2.0f))
      type = JUMP_FLEE;
   else if (is_tactical && pBot.current_opt_distance < 300.0f && distance > pBot.current_opt_distance + 200.0f)
      type = JUMP_ATTACK;

   jump_places_t places;
   BotFindJumpPlaces(pBot, places);

   float yaw = UTIL_VecToAngles(v_enemy).y + RANDOM_FLOAT2(-20.0f, 20.0f);
   float best_rating = COMBAT_LONGJUMP_MIN_RATING;
   Vector v_best_dir(0, 0, 0);

   for (int i = 0; i < COMBAT_LONGJUMP_DIRECTIONS; i++)
   {
      Vector v_dir = UTIL_AnglesToForward(Vector(0, UTIL_WrapAngle(yaw + i * 360.0f / COMBAT_LONGJUMP_DIRECTIONS), 0));
      Vector v_land;

      if (!JumpFindLanding(pEdict->v.origin + Vector(0, 0, 1), v_dir * LONGJUMP_SPEED + Vector(0, 0, LONGJUMP_UP_SPEED), dont_ignore_monsters, pEdict, v_land) ||
          (v_land - pEdict->v.origin).Make2D().Length() < COMBAT_LONGJUMP_MIN_JUMP ||
          JumpIsNear(places.v_explosives, places.num_explosives, v_land, 200.0f))
         continue;

      // less skilled do not always see the best direction
      float rating = BotRateCombatLongjump(pBot, type, v_land, distance) + RANDOM_FLOAT2(0.0f, 0.1f + 0.4f * pBot.bot_skill);

      if (is_tactical && JumpIsNear(places.v_items, places.num_items, v_land, 80.0f))
         rating += 0.7f;

      if (rating > best_rating)
      {
         best_rating = rating;
         v_best_dir = v_dir;
      }
   }

   if (v_best_dir.is_zero_vector())
      return FALSE;

   BotStartCombatJump(pBot, type, v_best_dir, JUMP_LINK_LONGJUMP, 0.0f);

   return TRUE;
}


// Turn to the direction of the jump. Bot can turn back to enemy in the air.
static void BotCombatLongjumpRunUp(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   const Vector &v_dir = pBot.v_combat_jump_dir;
   Vector v_land;

   if (pBot.f_jump_state_time + 0.6f < gpGlobals->time)
   {
      BotTrace(pBot, "combatjump: cancel");
      BotStopJump(pBot);
      return;
   }

   pBot.v_jump_move = v_dir * pBot.f_max_speed;
   BotJumpLookAt(pBot, pEdict->v.origin + v_dir * 100.0f, 0.0f);

   if (fabs(UTIL_WrapAngle(pEdict->v.ideal_yaw - pEdict->v.v_angle.y)) > 12.0f || fabs(pEdict->v.v_angle.x) > 25.0f ||
       pEdict->v.velocity.Make2D().Length() <= 55.0f || !pBot.b_on_ground || pBot.b_ducking)
      return;

   Vector v_velocity = UTIL_AnglesToForward(pEdict->v.v_angle) * LONGJUMP_SPEED;
   v_velocity.z = LONGJUMP_UP_SPEED;

   if (!JumpFindLanding(pEdict->v.origin + Vector(0, 0, 1), v_velocity, dont_ignore_monsters, pEdict, v_land))
      return;

   BotTrace(pBot, "combatjump: %s", (pBot.jump_link.src == JUMP_FLEE) ? "flee" : (pBot.jump_link.src == JUMP_ATTACK) ? "attack" : "dodge");

   pBot.f_combat_longjump = gpGlobals->time + 0.8f + RANDOM_FLOAT2(0.0f, 2.0f + pBot.bot_skill);
   pBot.b_longjump_do_jump = TRUE;
   BotJumpTakeOff(pBot, JUMP_MAX_FLIGHT_TIME);
}


// Use jumps against enemy. Returns TRUE when bot is getting ready for a jump and cannot shoot.
qboolean BotCombatJump(bot_t &pBot)
{
   if (pBot.jump_state != JUMP_NONE)
      return BotIsTurningForCombatJump(pBot);

   if (pBot.f_secondary_charging > 0.0f || pBot.f_primary_charging > 0.0f ||
       pBot.b_in_water || pBot.b_on_ladder || !pBot.b_on_ground || pBot.b_ducking || BotIsCamping(pBot) || BotIsUsingLift(pBot) ||
       pBot.f_reaction_target_time > gpGlobals->time || !FBitSet(pBot.pBotEnemy->v.flags, FL_CLIENT))
      return FALSE;

   return BotStartCombatGaussJump(pBot) || BotStartCombatLongjump(pBot);
}


static Vector BotMoveToPlace(const bot_t &pBot, const Vector &v_place)
{
   const Vector v_move = (v_place - pBot.pEdict->v.origin).Make2D() * 5.0f;

   return (v_move.Length() > pBot.f_max_speed) ? v_move.Normalize() * pBot.f_max_speed : v_move;
}


// Get on the line of the jump and slow down for stopping at v_place.
static void BotMoveToJumpPlace(bot_t &pBot, const Vector &v_place, const Vector &v_dir)
{
   const Vector v_offset = (v_place - pBot.pEdict->v.origin).Make2D();
   const float ahead = DotProduct(v_offset, v_dir);

   pBot.v_jump_move = (ahead > 100.0f) ? (v_offset - v_dir * (ahead - 64.0f)).Normalize() * pBot.f_max_speed : BotMoveToPlace(pBot, v_place);
}


// Nobody is in the way of the jump that lands to the planned place?
static qboolean BotRunjumpIsFree(const bot_t &pBot, const Vector &v_start, float &speed, float &time)
{
   jump_flight_t flight = JumpFlightOfType(JUMP_LINK_RUNJUMP);
   const Vector &v_land = pBot.jump_link.v_land;

   flight.min_speed = 0.0f;  // bot is already past the launch place
   speed = JumpSpeed(flight, v_start, v_land, time);
   if (speed <= 0.0f)
      return FALSE;

   Vector v_velocity = (v_land - v_start).Make2D().Normalize() * speed;
   v_velocity.z = flight.up_speed;

   return JumpFlightIsClear(v_start + Vector(0, 0, 1), v_velocity, time, dont_ignore_monsters, pBot.pEdict);
}


// Jump when bot is going to land near the planned place, the rest is corrected in the air.
static qboolean BotRunjumpTakeOff(bot_t &pBot, const Vector &v_dir)
{
   edict_t *pEdict = pBot.pEdict;
   float speed, time;

   if (!pBot.b_on_ground || pBot.b_ducking || !BotRunjumpIsFree(pBot, pEdict->v.origin, speed, time))
      return FALSE;

   const Vector v_miss = (pEdict->v.origin + pEdict->v.velocity * time - pBot.jump_link.v_land).Make2D();
   const float ahead = DotProduct(v_miss, v_dir);

   if (ahead < -RUNJUMP_MAX_SHORT || ahead > RUNJUMP_MAX_LONG || (v_miss - v_dir * ahead).Length() > JUMP_MAX_MISS)
      return FALSE;

   pEdict->v.button |= IN_JUMP;
   BotJumpTakeOff(pBot, time);

   return TRUE;
}


// Run straight over the edge, or to the place of jump. Direction of movement matters, not the view.
static void BotJumpStraightRun(bot_t &pBot, qboolean did_shoot)
{
   edict_t *pEdict = pBot.pEdict;
   const jump_link_t &link = pBot.jump_link;
   const Vector v_dir = (link.v_land - link.v_launch).Make2D().Normalize();
   const Vector v_right(v_dir.y, -v_dir.x, 0);
   const Vector v_offset = pEdict->v.origin - link.v_launch;
   const float along = DotProduct(v_offset, v_dir);
   const float side = DotProduct(v_offset, v_right);
   const float side_speed = DotProduct(pEdict->v.velocity, v_right);
   const qboolean is_near_edge = along > -link.f_run;
   const qboolean is_far_beside = is_near_edge && fabs(side) > JUMP_MIN_MARGIN;
   const qboolean is_drop = link.type == JUMP_LINK_DROP;
   float speed = pBot.f_max_speed, time;

   if (is_drop && pBot.jump_state == JUMP_RUN && !pBot.b_on_ground && (along > 0.0f || (is_near_edge && v_offset.z < -20.0f)))
   {
      pBot.jump_state = JUMP_FLYING;
      pBot.f_jump_state_time = gpGlobals->time;
      pBot.f_jump_health = pEdict->v.health;
      return;
   }

   // bot that stops near the edge to fight can fall off anyway
   if ((did_shoot && (pBot.jump_state == JUMP_RUN_UP || !is_near_edge)) || BotJumpIsMined(pBot, link))
   {
      BotAbortJump(pBot, "interrupted");
      return;
   }

   // bot can have to duck under a mine on the way
   if (!is_near_edge && pBot.f_jump_start_time + JUMP_MAX_DUCK_TIME > gpGlobals->time && BotIsNearTeamTripmine(pBot, pEdict->v.origin, 0.0f, 0.0f))
      pBot.f_jump_state_time += pBot.f_frame_time;

   // time does not run out in the last part of the run, bot would go over the edge anyway
   const float time_limit = (pBot.jump_state == JUMP_RUN && is_near_edge) ? 5.5f : 4.0f;

   if (pBot.f_jump_state_time + time_limit < gpGlobals->time || pEdict->v.origin.z < MIN(link.v_launch.z, waypoints[link.src].origin.z) - 60.0f ||
       (is_drop && pBot.jump_state == JUMP_RUN && (along > DROP_MAX_EDGE_DISTANCE || is_far_beside)))
   {
      BotMissJump(pBot, "missed launch");
      return;
   }

   if (!did_shoot)
      BotJumpLookAt(pBot, link.v_land, 0.0f);

   // direction of movement is relative to the view, which still turns before moving
   const qboolean is_facing = fabs(UTIL_WrapAngle(pEdict->v.ideal_yaw - pEdict->v.v_angle.y)) <= JUMP_MAX_TURN;

   if (pBot.jump_state == JUMP_RUN_UP && is_facing && along <= 16.0f - link.f_run && fabs(side + side_speed * 0.2f) <= 12.0f &&
       fabs(side_speed) <= 40.0f && pBot.b_on_ground && !pBot.b_ducking)
      pBot.jump_state = JUMP_RUN;

   if (!is_drop && pBot.jump_state == JUMP_RUN)
   {
      // cannot jump when ducking, and with long jump module it would be a long jump
      pBot.f_duck_time = pBot.f_random_jump_duck_time = 0;
      pEdict->v.button &= ~IN_DUCK;

      if (along >= 0.0f && BotRunjumpTakeOff(pBot, v_dir))
         return;

      // back for a new try
      if (along >= 0.0f || is_far_beside || !BotRunjumpIsFree(pBot, link.v_launch, speed, time))
         pBot.jump_state = JUMP_RUN_UP;
   }

   if (!is_near_edge)
      speed = pBot.f_max_speed;

   if (pBot.jump_state == JUMP_RUN)
      pBot.v_jump_move = (v_dir * speed - v_right * (side * 5.0f + side_speed)).Normalize() * speed;
   else
      BotMoveToJumpPlace(pBot, link.v_launch - v_dir * link.f_run, v_dir);
}


// Move to the launch place while looking to the direction of the jump, and jump when both are right.
static void BotJumpRunUp(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   const jump_link_t &link = pBot.jump_link;

   if (link.src < 0 && link.type == JUMP_LINK_LONGJUMP)
   {
      BotCombatLongjumpRunUp(pBot);
      return;
   }

   if (link.src < 0)
   {
      if (pBot.f_jump_state_time + 2.5f < gpGlobals->time)
         BotAbortJump(pBot, "no room");
      else if (BotIsDetonatingSatchel(pBot))
         BotAbortJump(pBot, "interrupted");
      else
         BotGaussCombatRunUp(pBot);
      return;
   }

   // charging starts after the detonation
   if (link.type == JUMP_LINK_GAUSS && BotIsDetonatingSatchel(pBot))
      pBot.f_jump_state_time += pBot.f_frame_time;

   if (pBot.f_jump_state_time + 4.0f + link.f_charge < gpGlobals->time || fabs(link.v_launch.z - pEdict->v.origin.z) > 60.0f)
   {
      BotMissJump(pBot, "missed launch");
      return;
   }

   if (link.type == JUMP_LINK_GAUSS)
   {
      BotGaussJumpRunUp(pBot);
      return;
   }

   Vector v_dir = link.v_land - link.v_launch;
   v_dir.z = 0;
   v_dir = v_dir.Normalize();

   Vector v_offset = link.v_launch - pEdict->v.origin;
   v_offset.z = 0;
   qboolean at_launch = v_offset.Length() <= JUMP_MIN_MARGIN;

   float time;
   float speed = JumpSpeed(JumpFlightOfType(JUMP_LINK_LONGJUMP), pEdict->v.origin, link.v_land, time);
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
   if (aligned && at_launch)
      aligned = JumpFlightIsClear(pEdict->v.origin + Vector(0, 0, 1), v_velocity, time, dont_ignore_monsters, pEdict);

   const qboolean can_jump = aligned && at_launch && pBot.b_on_ground && !pBot.b_ducking;

   if (can_jump)
      pBot.v_jump_move = v_dir * pBot.f_max_speed;
   else
      BotMoveToJumpPlace(pBot, link.v_launch, v_dir);

   if (!can_jump || pEdict->v.velocity.Make2D().Length() <= 55.0f)
      return;

   pBot.b_longjump_do_jump = TRUE;
   BotJumpTakeOff(pBot, time);
}


// Last two steps are not checked.
static qboolean BotCanWalkFromLanding(const bot_t &pBot, const Vector &v_waypoint)
{
   if (!pBot.b_on_ground || pBot.b_in_water)
      return FALSE;

   return JumpCanWalkTo(pBot.pEdict->v.origin + Vector(0, 0, pBot.b_ducking ? 18 : 0), v_waypoint);
}


static void BotJumpCheckLanding(bot_t &pBot)
{
   if (MAX(pBot.f_longjump_time, pBot.f_jump_state_time + JUMP_MAX_FLIGHT_TIME) + 1.0f < gpGlobals->time)
   {
      BotMissJump(pBot, "stuck in air");
      pBot.curr_waypoint_index = -1;
      return;
   }

   if (pBot.f_jump_state_time + 0.2f > gpGlobals->time || (!pBot.b_on_ground && !pBot.b_in_water && !pBot.b_on_ladder))
      return;

   if (pBot.jump_link.src < 0)
   {
      BotStopJump(pBot);
      pBot.curr_waypoint_index = -1;
      return;
   }

   Vector v_miss = pBot.pEdict->v.origin - pBot.jump_link.v_land;

   // good enough when bot can walk the rest
   if (fabs(v_miss.z) > 60.0f || (v_miss.Make2D().Length() > 2.0f * JUMP_MAX_MISS &&
       !BotCanWalkFromLanding(pBot, waypoints[pBot.jump_link.dst].origin)))
   {
      BotMissJump(pBot, "missed");
      return;
   }

   if (pBot.pEdict->v.health < pBot.f_jump_health)
      BotTrace(pBot, "%s: landed %d -> %d hurt=%.0f", BotJumpName(pBot), pBot.jump_link.src, pBot.jump_link.dst,
               pBot.f_jump_health - pBot.pEdict->v.health);
   else
      BotTrace(pBot, "%s: landed %d -> %d", BotJumpName(pBot), pBot.jump_link.src, pBot.jump_link.dst);

   BotStopJump(pBot);
   BotCountJumpResult(pBot, TRUE);
   if (pBot.jump_link.type == JUMP_LINK_DROP)
      pBot.stats.drops++;
   else if (pBot.jump_link.type == JUMP_LINK_RUNJUMP)
      pBot.stats.runjumps++;
   else
      pBot.stats.jumps++;
   pBot.f_waypoint_time = gpGlobals->time;

   // losing enemy during the jump selects the nearest waypoint, which can be on the wrong side of the gap
   pBot.curr_waypoint_index = pBot.jump_link.dst;
}


// Keep charged shot until enemy is in sight, or shoot up where recoil does not move the bot.
// Returns TRUE when bot has to stand still.
static qboolean BotHoldChargedGauss(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if (pBot.f_gauss_hold_time <= 0.0f || pBot.f_secondary_charging <= 0.0f || pBot.charging_weapon_id != VALVE_WEAPON_GAUSS)
      return FALSE;

   // shot is fired when button is not held anymore
   if (pBot.f_gauss_hold_time <= gpGlobals->time || pBot.b_in_water || pBot.b_on_ladder)
   {
      pBot.f_secondary_charging = -1;
      pBot.f_gauss_hold_time = 0;
      return FALSE;
   }

   if (pBot.pBotEnemy == NULL)
   {
      pEdict->v.idealpitch = -88.0f;
      pBot.f_move_speed = 0;

      if (pEdict->v.v_angle.x < -70.0f)
      {
         pBot.f_secondary_charging = -1;
         pBot.f_gauss_hold_time = 0;
         return FALSE;
      }
   }

   pEdict->v.button |= IN_ATTACK2;

   return pBot.pBotEnemy == NULL;
}


// Returns TRUE when jump is in control of bot's movement.
qboolean BotFollowJumpLink(bot_t &pBot, qboolean did_shoot)
{
   const qboolean has_straight_run = JumpHasStraightRun(pBot.jump_link);

   if (pBot.jump_state == JUMP_FLYING)
   {
      // ducking in the air lifts feet, and makes the fall longer
      if (has_straight_run)
      {
         pBot.f_duck_time = pBot.f_random_jump_duck_time = 0;
         pBot.pEdict->v.button &= ~IN_DUCK;
         pBot.f_longjump_time = 0;
         pBot.v_jump_move = BotMoveToPlace(pBot, pBot.jump_link.type == JUMP_LINK_DROP ? waypoints[pBot.jump_link.dst].origin : pBot.jump_link.v_land);
      }

      BotJumpCheckLanding(pBot);
   }
   else if (pBot.jump_state != JUMP_NONE)
   {
      if ((did_shoot && pBot.jump_link.src >= 0 && !has_straight_run) || pBot.f_grenade_found_time + 1.0f > gpGlobals->time)
         BotAbortJump(pBot, "interrupted");
      else if (pBot.b_in_water || pBot.b_on_ladder)
         BotMissJump(pBot, "missed launch");
      else if (has_straight_run)
         BotJumpStraightRun(pBot, did_shoot);
      else
         BotJumpRunUp(pBot);
   }

   if (BotHoldChargedGauss(pBot))
      return TRUE;

   if (pBot.jump_state == JUMP_FLYING && !did_shoot && pBot.f_jump_state_time < gpGlobals->time)
   {
      const jump_link_t &link = pBot.jump_link;

      if (link.src >= 0)
         BotJumpLookAt(pBot, waypoints[link.dst].origin, 0.0f);
      else if (pBot.f_bot_see_enemy_time > 0.0f)
         BotJumpLookAt(pBot, pBot.v_bot_see_enemy_origin, 0.0f);
   }

   return pBot.jump_state != JUMP_NONE;
}
