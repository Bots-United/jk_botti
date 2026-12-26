//
// JK_Botti - be more human!
//
// bot_lift.cpp
//
// Riding lifts: func_plat and vertical func_door, moved by touch, buttons, triggers or other map logic.
//

#include <string.h>
#include <math.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "bot_lift.h"
#include "bot_trace.h"
#include "waypoint.h"

extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int num_waypoints;

#define MAX_LIFTS             32
#define MAX_LIFT_CONTROLS     8
#define MAX_MANAGER_TARGETS   512
#define MAX_TARGET_NAMES      16

#define SF_DOOR_NO_AUTO_RETURN  32
#define SF_PLAT_TOGGLE          1
#define SF_BUTTON_TOUCH_ONLY    256

#define LIFT_HOLD_DISTANCE    112.0f   // wait this close to the lift
#define LIFT_CLEAR_DISTANCE   56.0f   // leaves room for others to get out from the lift
#define PLAT_CLEAR_DISTANCE   80.0f   // trigger that keeps plat up is moved 25 units from the shaft
#define LIFT_RETURN_TIME      5.0f    // most lifts return by themselves before this
#define LIFT_PATIENCE         15.0f   // in addition to the time that lift needs for moving
#define LIFT_HOLD_BREAK       3.0f    // walking from control to the lift is part of the same attempt
#define LIFT_AVOID_TIME       30.0f
#define LIFT_STAND_REACH      60.0f   // select places this close to the control
#define LIFT_USE_REACH        63.0f   // use key reaches 64 units
#define LIFT_TOUCH_CLOSER     28.0f   // touch reach is this much shorter, bot must not walk off the lift
#define LIFT_TOUCH_PLACE      17.0f   // against the button, on each axis
#define LIFT_TOUCH_HEIGHT     37.0f   // can be under the feet
#define LIFT_USE_INTERVAL     2.0f    // map logic can have delay before lift moves
#define LIFT_CONTROL_RANGE    400.0f
#define LIFT_MAX_SPEED        160.0f

typedef struct
{
   edict_t *pEdict;
   Vector v_low, v_high;   // origin of the entity in both positions
   qboolean controls_known;
   int num_controls;
   edict_t *controls[MAX_LIFT_CONTROLS];
} lift_t;

typedef struct
{
   edict_t *pEdict;
   char target[64];
} manager_target_t;

static lift_t lifts[MAX_LIFTS];
static int num_lifts = 0;

static manager_target_t manager_targets[MAX_MANAGER_TARGETS];
static int num_manager_targets = 0;


void LiftsReset(void)
{
   memset(lifts, 0, sizeof(lifts));
   num_lifts = 0;
   num_manager_targets = 0;
}


void LiftAdd(edict_t *pent, const Vector &v_low, const Vector &v_high)
{
   if (num_lifts >= MAX_LIFTS || (v_high - v_low).Make2D().Length() > 1.0f)
      return;

   lift_t &lift = lifts[num_lifts++];

   lift.pEdict = pent;
   lift.v_low = v_low;
   lift.v_high = v_high;
   lift.controls_known = FALSE;
   lift.num_controls = 0;
}


// Targets of multi_manager are names of its keys, and they are private to the game dll after spawn.
void LiftAddManagerTarget(edict_t *pManager, const char *target)
{
   static const char *const other_keys[] =
   {
      "classname", "targetname", "target", "globalname", "origin", "angles", "angle", "spawnflags", "wait",
      "delay", "killtarget", "model", "style", "rendermode", "renderamt", "rendercolor", "renderfx",
   };

   for (size_t i = 0; i < sizeof(other_keys) / sizeof(other_keys[0]); i++)
      if (strcmp(other_keys[i], target) == 0)
         return;

   manager_target_t entry;

   entry.pEdict = pManager;
   safe_strcopy(entry.target, sizeof(entry.target), target);

   // map compiler adds '#' and number to repeated keys
   char *suffix = strchr(entry.target, '#');
   if (suffix)
      *suffix = 0;

   if (entry.target[0] == 0)
      return;

   for (int i = 0; i < num_manager_targets; i++)
      if (manager_targets[i].pEdict == pManager && strcmp(manager_targets[i].target, entry.target) == 0)
         return;

   if (num_manager_targets < MAX_MANAGER_TARGETS)
      manager_targets[num_manager_targets++] = entry;
}


static qboolean LiftIsPlat(const lift_t &lift)
{
   return FIsClassname(lift.pEdict, "func_plat");
}


// Map logic can remove entities.
static qboolean LiftExists(const lift_t &lift)
{
   return !FNullEnt(lift.pEdict) && !lift.pEdict->free && (LiftIsPlat(lift) || FIsClassname(lift.pEdict, "func_door"));
}


static qboolean LiftIsAt(const lift_t &lift, const Vector &v_position)
{
   return fabs(lift.pEdict->v.origin.z - v_position.z) < 1.0f;
}


static float LiftFloor(const lift_t &lift, const Vector &v_position)
{
   return v_position.z + lift.pEdict->v.maxs.z;
}


static Vector LiftCenter(const lift_t &lift)
{
   return (lift.pEdict->v.absmin + lift.pEdict->v.absmax) * 0.5f;
}


static qboolean LiftIsBelowPoint(const lift_t &lift, const Vector &v_point, float margin)
{
   const entvars_t &v = lift.pEdict->v;

   return v_point.x > v.absmin.x - margin && v_point.x < v.absmax.x + margin &&
          v_point.y > v.absmin.y - margin && v_point.y < v.absmax.y + margin;
}


// Is the lift waypoint one of this lift? There can be another lift above or below.
static qboolean LiftHasWaypoint(const lift_t &lift, int index)
{
   if (!LiftExists(lift))
      return FALSE;

   const Vector &v_origin = waypoints[index].origin;
   float floor = LiftFloor(lift, (waypoints[index].flags & W_FL_LIFT_END) ? lift.v_high : lift.v_low);

   return LiftIsBelowPoint(lift, v_origin, 0.0f) && fabs(v_origin.z - 36.0f - floor) < 100.0f;
}


// Does the line go over (or under) the lift?
static qboolean LiftIsOnLine(const lift_t &lift, const Vector &v_start, const Vector &v_end, float margin)
{
   const entvars_t &v = lift.pEdict->v;
   const float lo[2] = { v.absmin.x - margin, v.absmin.y - margin };
   const float hi[2] = { v.absmax.x + margin, v.absmax.y + margin };
   const float start[2] = { v_start.x, v_start.y };
   const float delta[2] = { v_end.x - v_start.x, v_end.y - v_start.y };
   float enter = 0.0f, leave = 1.0f;

   for (int i = 0; i < 2; i++)
   {
      if (fabs(delta[i]) < 0.01f)
      {
         if (start[i] <= lo[i] || start[i] >= hi[i])
            return FALSE;
         continue;
      }

      float t1 = (lo[i] - start[i]) / delta[i];
      float t2 = (hi[i] - start[i]) / delta[i];

      enter = fmaxf(enter, fminf(t1, t2));
      leave = fminf(leave, fmaxf(t1, t2));
   }

   return enter < leave;
}


static void LiftAddName(const char *names[], int &num_names, string_t name_index)
{
   if (FStringNull(name_index) || num_names >= MAX_TARGET_NAMES)
      return;

   const char *name = STRING(name_index);

   for (int i = 0; i < num_names; i++)
      if (strcmp(names[i], name) == 0)
         return;

   names[num_names++] = name;
}


static qboolean LiftIsRelay(edict_t *pent)
{
   return FIsClassname(pent, "trigger_relay") || FIsClassname(pent, "trigger_counter") || FIsClassname(pent, "multi_manager");
}


static qboolean LiftIsButton(edict_t *pent)
{
   return FIsClassname(pent, "func_button") || FIsClassname(pent, "func_rot_button");
}


static qboolean LiftIsTouchButton(edict_t *pent)
{
   return LiftIsButton(pent) && (pent->v.spawnflags & SF_BUTTON_TOUCH_ONLY);
}


static qboolean LiftIsTrigger(edict_t *pent)
{
   return FIsClassname(pent, "trigger_multiple") || FIsClassname(pent, "trigger_once");
}


// Find buttons and triggers that move the lift, directly or through other entities.
static void LiftFindControls(lift_t &lift)
{
   const char *names[MAX_TARGET_NAMES];
   int num_names = 0;

   lift.controls_known = TRUE;

   if (FStringNull(lift.pEdict->v.targetname))
   {
      if (!LiftIsPlat(lift) && (lift.pEdict->v.spawnflags & SF_DOOR_USE_ONLY))
         lift.controls[lift.num_controls++] = lift.pEdict;
      return;
   }

   LiftAddName(names, num_names, lift.pEdict->v.targetname);

   for (int i = 0; i < num_names; i++)
   {
      edict_t *pent = NULL;

      while ((pent = UTIL_FindEntityByTarget(pent, names[i])) != NULL)
      {
         if (LiftIsRelay(pent))
            LiftAddName(names, num_names, pent->v.targetname);
         else if ((LiftIsButton(pent) || LiftIsTrigger(pent)) && lift.num_controls < MAX_LIFT_CONTROLS)
            lift.controls[lift.num_controls++] = pent;
      }

      for (int j = 0; j < num_manager_targets; j++)
      {
         edict_t *pManager = manager_targets[j].pEdict;

         if (strcmp(manager_targets[j].target, names[i]) == 0 && !FNullEnt(pManager) && !pManager->free &&
             FIsClassname(pManager, "multi_manager"))
            LiftAddName(names, num_names, pManager->v.targetname);
      }
   }
}


static qboolean LiftControlIsValid(const lift_t &lift, edict_t *pent)
{
   return !FNullEnt(pent) && !pent->free && (pent == lift.pEdict || LiftIsButton(pent) || LiftIsTrigger(pent));
}


qboolean LiftIsLift(edict_t *pent)
{
   for (int i = 0; i < num_lifts; i++)
      if (lifts[i].pEdict == pent && LiftExists(lifts[i]))
         return TRUE;

   return FALSE;
}


qboolean LiftIsControl(edict_t *pent)
{
   for (int i = 0; i < num_lifts; i++)
   {
      if (!LiftExists(lifts[i]))
         continue;

      if (!lifts[i].controls_known)
         LiftFindControls(lifts[i]);

      for (int j = 0; j < lifts[i].num_controls; j++)
         if (lifts[i].controls[j] == pent)
            return TRUE;
   }

   return FALSE;
}


// Player standing on normal func_plat keeps it from going down.
qboolean LiftCanRideDown(edict_t *pent)
{
   return !FIsClassname(pent, "func_plat") || (pent->v.spawnflags & SF_PLAT_TOGGLE);
}


static qboolean LiftReturnsByItself(const lift_t &lift)
{
   return !(lift.pEdict->v.spawnflags & (LiftIsPlat(lift) ? SF_PLAT_TOGGLE : SF_DOOR_NO_AUTO_RETURN));
}


static qboolean BotIsOnLift(const bot_t &pBot, const lift_t &lift)
{
   const edict_t *pEdict = pBot.pEdict;

   if (!LiftExists(lift))
      return FALSE;

   if (pBot.b_on_ground)
      return pEdict->v.groundentity == lift.pEdict;

   float height = pEdict->v.origin.z + pEdict->v.mins.z - LiftFloor(lift, lift.pEdict->v.origin);

   return LiftIsBelowPoint(lift, pEdict->v.origin, 0.0f) && height > -4.0f && height < 60.0f;  // can be jumping
}


static Vector LiftClampToFloor(const lift_t &lift, const Vector &v_point, float z)
{
   const entvars_t &v = lift.pEdict->v;
   Vector v_center = LiftCenter(lift);
   float half_x = fmaxf(0.0f, (v.absmax.x - v.absmin.x) * 0.5f - 18.0f);
   float half_y = fmaxf(0.0f, (v.absmax.y - v.absmin.y) * 0.5f - 18.0f);

   return Vector(fmaxf(v_center.x - half_x, fminf(v_center.x + half_x, v_point.x)),
                 fmaxf(v_center.y - half_y, fminf(v_center.y + half_y, v_point.y)), z);
}


static Vector LiftNearestPoint(const edict_t *pent, const Vector &v_point)
{
   return Vector(fmaxf(pent->v.absmin.x, fminf(pent->v.absmax.x, v_point.x)),
                 fmaxf(pent->v.absmin.y, fminf(pent->v.absmax.y, v_point.y)),
                 fmaxf(pent->v.absmin.z, fminf(pent->v.absmax.z, v_point.z)));
}


// Can the control be used when standing at the place?
static qboolean LiftControlInReach(edict_t *pControl, const Vector &v_stand, edict_t *pSkip, float reach)
{
   Vector v_nearest = LiftNearestPoint(pControl, v_stand);

   if (LiftIsTrigger(pControl))
      return fabs(v_nearest.x - v_stand.x) < 16.0f && fabs(v_nearest.y - v_stand.y) < 16.0f && fabs(v_nearest.z - v_stand.z) < 36.0f;

   if (LiftIsTouchButton(pControl))
   {
      if (fabs(v_nearest.x - v_stand.x) > reach - LIFT_TOUCH_CLOSER || fabs(v_nearest.y - v_stand.y) > reach - LIFT_TOUCH_CLOSER ||
          fabs(v_nearest.z - v_stand.z) > LIFT_TOUCH_HEIGHT)
         return FALSE;
   }
   else if ((v_nearest - v_stand).Length() > reach)
      return FALSE;

   TraceResult tr;
   UTIL_TraceMove(v_stand + Vector(0, 0, 28), (pControl->v.absmin + pControl->v.absmax) * 0.5f, ignore_monsters, pSkip, &tr);

   return tr.flFraction >= 1.0f || tr.pHit == pControl;
}


// Lift can be up in an open shaft.
static qboolean LiftWayHasFloor(const Vector &v_start, const Vector &v_end, edict_t *pSkip)
{
   int num_steps = (int)ceilf((v_end - v_start).Length() / 32.0f);

   for (int i = 1; i <= num_steps; i++)
   {
      Vector v_place = v_start + (v_end - v_start) * ((float)i / num_steps);
      TraceResult tr;

      UTIL_TraceDuck(v_place, v_place - Vector(0, 0, 60), ignore_monsters, pSkip, &tr);

      if (tr.flFraction >= 1.0f)
         return FALSE;
   }

   return TRUE;
}


// Select control for the bot and place where to use it. Control that is usable while standing on the lift is preferred.
static edict_t *BotFindLiftControl(const bot_t &pBot, lift_t &lift, qboolean on_lift, Vector &v_stand)
{
   edict_t *pEdict = pBot.pEdict;
   edict_t *pBest = NULL;
   float min_distance = LIFT_CONTROL_RANGE;

   if (!lift.controls_known)
      LiftFindControls(lift);

   for (int i = 0; on_lift && i < lift.num_controls; i++)
   {
      if (!LiftControlIsValid(lift, lift.controls[i]))
         continue;

      v_stand = LiftClampToFloor(lift, LiftNearestPoint(lift.controls[i], pEdict->v.origin), pEdict->v.origin.z);

      if (lift.controls[i] == lift.pEdict || LiftControlInReach(lift.controls[i], v_stand, pEdict, LIFT_STAND_REACH))
         return lift.controls[i];
   }

   for (int i = 0; i < lift.num_controls; i++)
   {
      edict_t *pControl = lift.controls[i];

      if (!LiftControlIsValid(lift, pControl) || pControl == lift.pEdict)
         continue;

      Vector v_nearest = LiftNearestPoint(pControl, pEdict->v.origin);
      Vector v_away = pEdict->v.origin - v_nearest;
      v_away.z = 0;

      float distance = v_away.Length();
      if (distance >= min_distance)
         continue;

      Vector v_place = pEdict->v.origin;
      if (LiftIsTouchButton(pControl))
         v_place = v_nearest + Vector(fmaxf(-LIFT_TOUCH_PLACE, fminf(LIFT_TOUCH_PLACE, v_away.x)),
                                      fmaxf(-LIFT_TOUCH_PLACE, fminf(LIFT_TOUCH_PLACE, v_away.y)), 0);
      else if (!LiftIsTrigger(pControl) && distance > 40.0f)
         v_place = v_nearest + v_away * (40.0f / distance);
      else if (LiftIsTrigger(pControl))
         v_place = v_nearest;
      v_place.z = pEdict->v.origin.z;

      TraceResult tr;
      UTIL_TraceDuck(pEdict->v.origin, v_place, ignore_monsters, pEdict, &tr);

      if (tr.flFraction < 1.0f || !LiftControlInReach(pControl, v_place, pEdict, LIFT_STAND_REACH) ||
          !LiftWayHasFloor(pEdict->v.origin, v_place, pEdict))
         continue;

      pBest = pControl;
      v_stand = v_place;
      min_distance = distance;
   }

   return pBest;
}


static void BotLiftFace(bot_t &pBot, const Vector &v_point)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_angles = UTIL_VecToAngles(v_point - (pEdict->v.origin + pEdict->v.view_ofs));

   pEdict->v.idealpitch = -v_angles.x;
   pEdict->v.ideal_yaw = v_angles.y;

   BotFixIdealPitch(pEdict);
   BotFixIdealYaw(pEdict);
}


static qboolean BotLiftIsFacing(const edict_t *pEdict)
{
   return fabs(UTIL_WrapAngle(pEdict->v.ideal_yaw - pEdict->v.v_angle.y)) < 30.0f;
}


// Returns true when bot is at the place.
static qboolean BotLiftMoveTo(bot_t &pBot, const Vector &v_place, float tolerance, float speed)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_move = v_place - pEdict->v.origin;
   v_move.z = 0;

   if (v_move.Length() <= tolerance)
      return TRUE;

   BotLiftFace(pBot, pEdict->v.origin + pEdict->v.view_ofs + v_move);

   // turn first, there might be nothing to stand on in the other direction
   if (BotLiftIsFacing(pEdict))
      pBot.f_move_speed = speed;

   return FALSE;
}


// Go to the selected control and use it.
static void BotLiftOperateControl(bot_t &pBot, const lift_t &lift)
{
   edict_t *pEdict = pBot.pEdict;
   edict_t *pControl = pBot.pLiftControl;

   pBot.f_lift_control_time = gpGlobals->time;

   if (LiftIsTrigger(pControl))
   {
      if (BotLiftMoveTo(pBot, pBot.v_lift_control_place, 12.0f, 150.0f))
      {
         pBot.f_lift_use_time = gpGlobals->time;
         pBot.pLiftControl = NULL;
      }
      return;
   }

   if (pControl != lift.pEdict && !LiftControlInReach(pControl, pEdict->v.origin, pEdict, LIFT_USE_REACH))
   {
      BotLiftMoveTo(pBot, pBot.v_lift_control_place, 2.0f, 150.0f);
      return;
   }

   Vector v_target = (pControl->v.absmin + pControl->v.absmax) * 0.5f;
   if (pControl == lift.pEdict)
      v_target = Vector(pEdict->v.origin.x, pEdict->v.origin.y, pControl->v.absmax.z);
   else if (LiftIsTouchButton(pControl))
      v_target = LiftNearestPoint(pControl, pEdict->v.origin);  // center of a wide button can be beside the lift

   BotLiftFace(pBot, v_target);
   pBot.f_move_speed = 0;

   if (LiftIsTouchButton(pControl))
   {
      if (BotLiftIsFacing(pEdict))
         pBot.f_move_speed = 100.0f;

      // against the button, map logic can have delay before lift moves
      Vector v_gap = LiftNearestPoint(pControl, pEdict->v.origin) - pEdict->v.origin;
      if (fabs(v_gap.x) < 16.5f && fabs(v_gap.y) < 16.5f)
      {
         pBot.f_lift_use_time = gpGlobals->time;
         pBot.pLiftControl = NULL;
      }
      return;
   }

   Vector v_to_target = v_target - (pEdict->v.origin + pEdict->v.view_ofs);

   if (DotProduct(UTIL_AnglesToForward(pEdict->v.v_angle), v_to_target.Normalize()) > 0.9f)
   {
      BotTrace(pBot, "lift: use %s", STRING(pControl->v.classname));

      pEdict->v.button |= IN_USE;
      pBot.f_lift_use_time = gpGlobals->time;
      pBot.pLiftControl = NULL;
   }
}


static void BotLiftGiveUp(bot_t &pBot, int index, const char *reason)
{
   BotTrace(pBot, "lift: give up, %s wpt=%d goal=%d", reason, pBot.curr_waypoint_index, pBot.waypoint_goal);

   pBot.stats.lifts_failed++;
   pBot.stats.b_riding_lift = FALSE;
   pBot.lift_avoided = index;
   pBot.f_lift_avoid_time = gpGlobals->time + LIFT_AVOID_TIME;
   pBot.f_lift_hold_start = 0;
   pBot.f_lift_hold_time = 0;
   pBot.pLiftControl = NULL;

   pBot.curr_waypoint_index = -1;
   BotClearGoal(pBot);
   pBot.f_waypoint_goal_time = 0;
}


static qboolean BotIsAvoidingLiftIndex(const bot_t &pBot, int index)
{
   return pBot.lift_avoided == index && pBot.f_lift_avoid_time > gpGlobals->time;
}


qboolean BotIsAvoidingLift(const bot_t &pBot, int lift_end)
{
   if (!(waypoints[lift_end].flags & W_FL_LIFT_END))
      return FALSE;

   for (int i = 0; i < num_lifts; i++)
      if (BotIsAvoidingLiftIndex(pBot, i) && LiftHasWaypoint(lifts[i], lift_end))
         return TRUE;

   return FALSE;
}


// Is bot standing on the lift that its current waypoint belongs to?
qboolean BotIsUsingLift(const bot_t &pBot)
{
   if (pBot.curr_waypoint_index == -1 || !(waypoints[pBot.curr_waypoint_index].flags & (W_FL_LIFT_START | W_FL_LIFT_END)))
      return FALSE;

   for (int i = 0; i < num_lifts; i++)
      if (BotIsOnLift(pBot, lifts[i]) && LiftHasWaypoint(lifts[i], pBot.curr_waypoint_index))
         return TRUE;

   return FALSE;
}


// Lift has taken the bot to its current waypoint, or bot is on the floor of the lift at the lower end.
qboolean BotIsOnLiftAtWaypoint(const bot_t &pBot)
{
   if (pBot.curr_waypoint_index == -1)
      return FALSE;

   const int flags = waypoints[pBot.curr_waypoint_index].flags;

   if (!(flags & (W_FL_LIFT_START | W_FL_LIFT_END)) || !pBot.b_on_ground)
      return FALSE;

   for (int i = 0; i < num_lifts; i++)
      if (BotIsOnLift(pBot, lifts[i]) && LiftHasWaypoint(lifts[i], pBot.curr_waypoint_index))
         return LiftIsAt(lifts[i], (flags & W_FL_LIFT_END) ? lifts[i].v_high : lifts[i].v_low);

   return FALSE;
}


static int LiftFindWaypoint(const lift_t &lift, int flag)
{
   for (int i = 0; i < num_waypoints; i++)
      if ((waypoints[i].flags & (flag | W_FL_DELETED)) == (unsigned)flag && LiftHasWaypoint(lift, i))
         return i;

   return -1;
}


// Lift can leave before bot has reached the waypoint at its lower end.
static void BotCheckLiftLeft(bot_t &pBot)
{
   if (!(waypoints[pBot.curr_waypoint_index].flags & W_FL_LIFT_START))
      return;

   for (int i = 0; i < num_lifts; i++)
   {
      const lift_t &lift = lifts[i];

      if (!LiftHasWaypoint(lift, pBot.curr_waypoint_index) || !BotIsOnLift(pBot, lift) || LiftIsAt(lift, lift.v_low))
         continue;

      int end = LiftFindWaypoint(lift, W_FL_LIFT_END);
      if (end == -1)
         return;

      // stay on the lift when going down, or to some other place at the lower level
      if (LiftCanRideDown(lift.pEdict) &&
          (pBot.waypoint_goal == pBot.curr_waypoint_index ||
           (pBot.waypoint_goal != -1 && WaypointRouteFromTo(pBot.curr_waypoint_index, pBot.waypoint_goal) != end)))
         return;

      BotSetWaypoint(pBot, end);
      return;
   }
}


// Way to the control can lead away from the lift, and from the line to the waypoint.
static lift_t *BotFindOperatedLift(bot_t &pBot, qboolean &on_lift, qboolean &need_high)
{
   if (pBot.pLiftControl == NULL)
      return NULL;

   if (pBot.lift_index >= 0 && pBot.lift_index < num_lifts && pBot.f_lift_control_time + 0.5f > gpGlobals->time &&
       pBot.curr_waypoint_index == pBot.lift_control_waypoint)
   {
      lift_t &lift = lifts[pBot.lift_index];

      on_lift = BotIsOnLift(pBot, lift);
      need_high = pBot.b_lift_control_high;

      if (LiftExists(lift) && LiftControlIsValid(lift, pBot.pLiftControl) && lift.pEdict->v.velocity.is_zero_vector() &&
          !LiftIsAt(lift, need_high ? lift.v_high : lift.v_low))
         return &lift;
   }

   pBot.pLiftControl = NULL;
   return NULL;
}


// Find lift that has to be moved, or is moving, before bot can continue to its waypoint.
static lift_t *BotFindLiftInTheWay(bot_t &pBot, qboolean &on_lift, qboolean &need_high)
{
   edict_t *pEdict = pBot.pEdict;

   for (int i = 0; i < num_lifts; i++)
   {
      lift_t &lift = lifts[i];
      const Vector &v_target = waypoints[pBot.curr_waypoint_index].origin;

      if (!LiftExists(lift) || BotIsAvoidingLiftIndex(pBot, i))
         continue;

      if (!LiftIsOnLine(lift, pEdict->v.origin, v_target, 16.0f))
         continue;

      float low = LiftFloor(lift, lift.v_low), high = LiftFloor(lift, lift.v_high);
      float feet = pEdict->v.origin.z + pEdict->v.mins.z;
      float target_feet = v_target.z - 36.0f;

      if (feet < low - 64.0f || feet > high + 64.0f || target_feet < low - 64.0f || target_feet > high + 64.0f)
         continue;

      on_lift = BotIsOnLift(pBot, lift);
      need_high = target_feet > (low + high) * 0.5f;

      if (LiftIsAt(lift, need_high ? lift.v_high : lift.v_low))
         continue;

      if (on_lift)
         return &lift;

      if (need_high)
      {
         // missed the lift, lift end cannot be reached any other way
         if (!(waypoints[pBot.curr_waypoint_index].flags & W_FL_LIFT_END) || !LiftHasWaypoint(lift, pBot.curr_waypoint_index))
            continue;

         int start = (feet < (low + high) * 0.5f) ? LiftFindWaypoint(lift, W_FL_LIFT_START) : -1;

         if (start == -1)
         {
            pBot.curr_waypoint_index = -1;
            return NULL;
         }

         BotSetWaypoint(pBot, start);
         need_high = FALSE;

         if (LiftIsAt(lift, lift.v_low))
            return NULL;
      }
      else if (!LiftIsBelowPoint(lift, v_target, 0.0f))
      {
         // way can be free below or beside the lift
         TraceResult tr;
         UTIL_TraceMove(pEdict->v.origin, v_target, ignore_monsters, pEdict, &tr);

         if (tr.pHit != lift.pEdict && lift.pEdict->v.velocity.z >= 0.0f)
            continue;
      }

      if (LiftIsBelowPoint(lift, pEdict->v.origin, LIFT_HOLD_DISTANCE))
         return &lift;
   }

   return NULL;
}


static float LiftClearDistance(const lift_t &lift)
{
   return LiftIsPlat(lift) ? PLAT_CLEAR_DISTANCE : LIFT_CLEAR_DISTANCE;
}


// Find the nearest place beside the lift that is not behind a wall.
static qboolean BotFindWayFromLift(const bot_t &pBot, const lift_t &lift, Vector &v_place)
{
   edict_t *pEdict = pBot.pEdict;
   const entvars_t &v = lift.pEdict->v;
   const float margin = LiftClearDistance(lift) + 4.0f;
   const Vector v_sides[4] =
   {
      Vector(v.absmin.x - margin, pEdict->v.origin.y, pEdict->v.origin.z),
      Vector(v.absmax.x + margin, pEdict->v.origin.y, pEdict->v.origin.z),
      Vector(pEdict->v.origin.x, v.absmin.y - margin, pEdict->v.origin.z),
      Vector(pEdict->v.origin.x, v.absmax.y + margin, pEdict->v.origin.z),
   };
   float min_distance = 9999.0f;

   for (int i = 0; i < 4; i++)
   {
      float distance = (v_sides[i] - pEdict->v.origin).Length();
      if (distance >= min_distance)
         continue;

      TraceResult tr;
      UTIL_TraceDuck(pEdict->v.origin, v_sides[i], ignore_monsters, pEdict, &tr);

      if (tr.fStartSolid || tr.flFraction < 1.0f)
         continue;

      min_distance = distance;
      v_place = v_sides[i];
   }

   return min_distance < 9999.0f;
}


// Look towards the way out from the lift.
static void BotLiftFaceExit(bot_t &pBot)
{
   int next = -1;

   if (pBot.waypoint_goal != -1 && pBot.waypoint_goal != pBot.curr_waypoint_index)
      next = WaypointRouteFromTo(pBot.curr_waypoint_index, pBot.waypoint_goal);

   if (next >= 0 && next < num_waypoints && next != pBot.curr_waypoint_index)
      BotLiftFace(pBot, pBot.pEdict->v.origin + pBot.pEdict->v.view_ofs +
                  waypoints[next].origin - waypoints[pBot.curr_waypoint_index].origin);
}


// Time for lift to come back from the other end.
static float LiftPatience(const lift_t &lift)
{
   float speed = lift.pEdict->v.speed > 1.0f ? lift.pEdict->v.speed : 100.0f;

   return LIFT_PATIENCE + 2.0f * (lift.v_high.z - lift.v_low.z) / speed;
}


static void BotCheckLiftRideEnd(bot_t &pBot)
{
   if (!pBot.stats.b_riding_lift || pBot.stats.ridden_lift < 0 || pBot.stats.ridden_lift >= num_lifts)
      return;

   const lift_t &lift = lifts[pBot.stats.ridden_lift];
   const qboolean on_lift = LiftExists(lift) && BotIsOnLift(pBot, lift);

   if (on_lift && !lift.pEdict->v.velocity.is_zero_vector())
      return;

   pBot.stats.b_riding_lift = FALSE;
   if (on_lift)
      pBot.stats.lifts++;
}


// Wait for lift, make it move and stay on it until it has reached the other end.
qboolean BotUseLiftRoute(bot_t &pBot, qboolean did_shoot)
{
   edict_t *pEdict = pBot.pEdict;
   qboolean on_lift = FALSE, need_high = FALSE;

   if (num_lifts == 0 || pBot.curr_waypoint_index == -1 || pBot.b_on_ladder || pBot.b_in_water || pBot.jump_state != JUMP_NONE)
   {
      BotCheckLiftRideEnd(pBot);
      return FALSE;
   }

   lift_t *pLift = BotFindOperatedLift(pBot, on_lift, need_high);
   if (pLift == NULL)
   {
      BotCheckLiftLeft(pBot);

      pLift = BotFindLiftInTheWay(pBot, on_lift, need_high);
      if (pLift == NULL)
      {
         BotCheckLiftRideEnd(pBot);
         return FALSE;
      }
   }

   const lift_t &lift = *pLift;
   const int lift_index = pLift - lifts;
   qboolean is_moving = !lift.pEdict->v.velocity.is_zero_vector();

   if (on_lift && is_moving)
   {
      pBot.stats.b_riding_lift = TRUE;
      pBot.stats.ridden_lift = lift_index;
   }

   if (did_shoot)
   {
      // fight without falling from the lift
      if (!on_lift || !is_moving)
      {
         BotCheckLiftRideEnd(pBot);
         return FALSE;
      }

      pBot.f_move_speed = 0;
      pBot.f_lift_hold_time = gpGlobals->time;
      pBot.f_waypoint_time = gpGlobals->time;
      return TRUE;
   }

   if (pBot.f_lift_hold_start <= 0 || pBot.lift_index != lift_index || pBot.f_lift_hold_time + LIFT_HOLD_BREAK < gpGlobals->time)
   {
      BotTrace(pBot, "lift: %s wpt=%d goal=%d", on_lift ? "ride" : "wait", pBot.curr_waypoint_index, pBot.waypoint_goal);
      pBot.f_lift_hold_start = gpGlobals->time;
   }

   pBot.lift_index = lift_index;
   pBot.f_lift_hold_time = gpGlobals->time;
   pBot.f_waypoint_time = gpGlobals->time;
   pBot.prev_waypoint_distance = 0;
   pBot.f_pause_time = 0;

   pBot.f_move_speed = 0;
   pBot.b_not_maxspeed = TRUE;
   pBot.f_strafe_direction = 0;
   pBot.f_strafe_time = gpGlobals->time + 0.2f;

   qboolean is_arriving = on_lift && is_moving && (lift.pEdict->v.velocity.z > 0) == need_high;

   if (!is_arriving && pBot.f_lift_hold_start + LiftPatience(lift) < gpGlobals->time)
   {
      BotLiftGiveUp(pBot, lift_index, "too slow");
      return FALSE;
   }

   // do not slide over the lift, or under it
   Vector v_view(0, pEdict->v.v_angle.y, 0);
   if (pBot.b_on_ground && DotProduct(pEdict->v.velocity, UTIL_AnglesToForward(v_view)) > LIFT_MAX_SPEED)
   {
      pBot.f_move_speed = -pBot.f_max_speed;
      pBot.b_not_maxspeed = FALSE;
      return TRUE;
   }

   if (!is_moving)
   {
      if (on_lift && !need_high && !LiftCanRideDown(lift.pEdict))
      {
         BotLiftGiveUp(pBot, lift_index, "does not go down");
         return FALSE;
      }

      qboolean returns = !need_high && LiftReturnsByItself(lift) && pBot.f_lift_hold_start + LIFT_RETURN_TIME > gpGlobals->time;
      qboolean just_used = pBot.f_lift_use_time > 0 && pBot.f_lift_use_time + LIFT_USE_INTERVAL > gpGlobals->time;

      if (pBot.pLiftControl == NULL && !returns && !just_used)
      {
         pBot.pLiftControl = BotFindLiftControl(pBot, *pLift, on_lift, pBot.v_lift_control_place);
         pBot.lift_control_waypoint = pBot.curr_waypoint_index;
         pBot.b_lift_control_high = need_high;
      }

      if (pBot.pLiftControl != NULL)
      {
         BotLiftOperateControl(pBot, lift);
         return TRUE;
      }
   }

   if (on_lift)
   {
      if (BotLiftMoveTo(pBot, LiftCenter(lift), 24.0f, 100.0f))
         BotLiftFaceExit(pBot);
   }
   else if (LiftIsBelowPoint(lift, pEdict->v.origin, LiftClearDistance(lift)))
   {
      // lift comes down here, or others come out
      Vector v_place;

      if (BotFindWayFromLift(pBot, lift, v_place))
         BotLiftMoveTo(pBot, v_place, 1.0f, LIFT_MAX_SPEED);
   }
   else
      BotLiftFace(pBot, waypoints[pBot.curr_waypoint_index].origin);

   return TRUE;
}
