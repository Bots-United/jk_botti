//
// JK_Botti - tests for bot_lift.cpp
//
// test_bot_lift.cpp
//

#include <math.h>

#include "../bot_lift.cpp"

#include "engine_mock.h"
#include "box_world.h"
#include "test_common.h"

// ============================================================
// Lift 128x128 in a shaft that is open to +x at both levels.
//   0 = floor below (400,0), 1 = lift start, 2 = lift end, 3 = floor above (400,0)
// ============================================================

#define TRAVEL 160.0f
#define STEP   0.05f

enum { AT_LOW, GOING_UP, AT_HIGH, GOING_DOWN };

static edict_t *lift_edict;
static edict_t *button;
static int lift_state;
static float lift_wait;       // time to stay at the upper level, -1 = until used
static float lift_state_time;
static qboolean lift_blocked; // does not react to use
static int num_uses;
static float lift_delay;      // time from use to start
static float lift_use_time;
static int route_next[4][4];

int WaypointRouteFromTo(int src, int dest) { return route_next[src][dest]; }

static string_t to_string(const char *text) { return (string_t)(long)text; }

static edict_t *add_entity(const char *classname, const Vector &mins, const Vector &maxs)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, classname);
   e->v.solid = SOLID_BSP;
   e->v.mins = e->v.absmin = mins;
   e->v.maxs = e->v.absmax = maxs;
   e->v.size = maxs - mins;
   return e;
}

static edict_t *add_control(const char *classname, const Vector &mins, const Vector &maxs, const char *target)
{
   edict_t *e = add_entity(classname, mins, maxs);
   e->v.target = to_string(target);
   return e;
}

static void move_lift(float z)
{
   Vector move(0, 0, z - lift_edict->v.origin.z);
   lift_edict->v.origin.z = z;
   lift_edict->v.absmin = lift_edict->v.absmin + move;
   lift_edict->v.absmax = lift_edict->v.absmax + move;
   boxes[0].mins[2] += move.z;
   boxes[0].maxs[2] += move.z;
}

static void set_lift_state(int state)
{
   lift_state = state;
   lift_state_time = gpGlobals->time;
   lift_edict->v.velocity = Vector(0, 0, state == GOING_UP ? 200 : state == GOING_DOWN ? -200 : 0);
}

static void put_lift_up(void)
{
   move_lift(TRAVEL);
   set_lift_state(AT_HIGH);
}

static void place_bot(bot_t &bot, float x, float y, float z)
{
   bot.pEdict->v.origin = Vector(x, y, z);
   bot.pEdict->v.velocity = Vector(0, 0, 0);
}

static void set_waypoint(bot_t &bot, int index)
{
   bot.curr_waypoint_index = index;
}

static bot_t &setup_lift(const char *classname, const char *targetname, int spawnflags)
{
   mock_reset();
   box_world_reset();
   LiftsReset();

   gpGlobals->time = 100;
   gpGlobals->deathmatch = 1;

   add_box(-64, -64, -16, 64, 64, 0);          // lift
   add_box(64, -300, -64, 900, 300, 0);        // lower floor
   add_box(64, -300, 100, 900, 300, 160);      // upper floor
   add_box(-200, -300, -64, -64, 300, 500);
   add_box(-64, 64, -64, 64, 300, 500);
   add_box(-64, -300, -64, 64, -64, 500);

   lift_edict = add_entity(classname, Vector(-64, -64, -16), Vector(64, 64, 0));
   lift_edict->v.targetname = targetname ? to_string(targetname) : 0;
   lift_edict->v.spawnflags = spawnflags;
   lift_edict->v.speed = 200;
   box_edicts[0] = lift_edict;
   button = NULL;
   lift_wait = 1;
   lift_blocked = FALSE;
   num_uses = 0;
   lift_delay = 0;
   lift_use_time = -1;
   set_lift_state(AT_LOW);

   LiftAdd(lift_edict, Vector(0, 0, 0), Vector(0, 0, TRAVEL));

   num_waypoints = 4;
   memset(waypoints, 0, sizeof(waypoints[0]) * 4);
   waypoints[0].origin = Vector(400, 0, 36);
   waypoints[1].origin = Vector(0, 0, 38);
   waypoints[1].flags = W_FL_LIFT_START;
   waypoints[2].origin = Vector(0, 0, 198);
   waypoints[2].flags = W_FL_LIFT_END;
   waypoints[3].origin = Vector(400, 0, 196);

   for (int i = 0; i < 4; i++)
      for (int j = 0; j < 4; j++)
         route_next[i][j] = (j > i) ? i + 1 : (j < i) ? i - 1 : i;

   memset(bots, 0, sizeof(bots));
   bot_t &bot = bots[0];
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "player");
   bot.pEdict = e;
   bot.is_used = TRUE;
   bot.b_on_ground = TRUE;
   bot.f_max_speed = 300;
   bot.waypoint_goal = 3;
   e->v.mins = Vector(-16, -16, -36);
   e->v.maxs = Vector(16, 16, 36);
   e->v.view_ofs = Vector(0, 0, 28);
   e->v.health = 100;
   place_bot(bot, 0, 0, 36);
   e->v.groundentity = lift_edict;
   set_waypoint(bot, 2);

   return bot;
}

// on the wall, next to the lift
static bot_t &setup_button_lift(int spawnflags = 0)
{
   bot_t &bot = setup_lift("func_door", "lift", spawnflags);
   button = add_control("func_button", Vector(-8, 60, 40), Vector(8, 64, 56), "lift");
   return bot;
}

static void lift_think(const bot_t &bot, qboolean used)
{
   const Vector &origin = bot.pEdict->v.origin;
   qboolean toggle = lift_wait < 0;
   qboolean is_plat = FIsClassname(lift_edict, "func_plat") && !(lift_edict->v.spawnflags & SF_PLAT_TOGGLE);
   qboolean on_lift = bot.pEdict->v.groundentity == lift_edict;
   float move = 200 * STEP;

   if (used && !lift_blocked)
   {
      num_uses++;
      lift_use_time = gpGlobals->time + lift_delay;
   }

   if (lift_use_time > 0 && lift_use_time <= gpGlobals->time)
   {
      lift_use_time = -1;
      if (lift_state == AT_LOW)
         set_lift_state(GOING_UP);
      else if (lift_state == AT_HIGH && toggle)
         set_lift_state(GOING_DOWN);
   }

   if (is_plat && on_lift && lift_state == AT_LOW && !lift_blocked)
      set_lift_state(GOING_UP);
   if (is_plat && fabs(origin.x) < 80 && fabs(origin.y) < 80 && lift_state == AT_HIGH)
      lift_state_time = gpGlobals->time;

   if (lift_state == GOING_UP)
   {
      move_lift(fminf(TRAVEL, lift_edict->v.origin.z + move));
      if (lift_edict->v.origin.z >= TRAVEL)
         set_lift_state(AT_HIGH);
   }
   else if (lift_state == GOING_DOWN)
   {
      move_lift(fmaxf(0, lift_edict->v.origin.z - move));
      if (lift_edict->v.origin.z <= 0)
         set_lift_state(AT_LOW);
   }
   else if (lift_state == AT_HIGH && !toggle && lift_state_time + lift_wait < gpGlobals->time)
      set_lift_state(GOING_DOWN);
}

static qboolean button_in_reach(const bot_t &bot)
{
   if (button == NULL)
      return FALSE;

   Vector v_nearest = LiftNearestPoint(button, bot.pEdict->v.origin);
   Vector v_eyes = bot.pEdict->v.origin + bot.pEdict->v.view_ofs;
   Vector v_los = (button->v.absmin + button->v.absmax) * 0.5f - v_eyes;

   return (v_nearest - bot.pEdict->v.origin).Length() <= 64.0f &&
          DotProduct(v_los.Normalize(), UTIL_AnglesToForward(bot.pEdict->v.v_angle)) > 0.7f;
}

static void turn(edict_t *e)
{
   const float max_turn = 25.0f;
   float move = UTIL_WrapAngle(e->v.ideal_yaw - e->v.v_angle.y);

   e->v.v_angle = Vector(e->v.idealpitch, UTIL_WrapAngle(e->v.v_angle.y + fmaxf(-max_turn, fminf(max_turn, move))), 0);
}

// One frame of bot that turns gradually and walks as told.
static qboolean step(bot_t &bot, qboolean did_shoot = FALSE)
{
   edict_t *e = bot.pEdict;

   e->v.button = 0;
   bot.f_move_speed = bot.f_max_speed;
   bot.b_not_maxspeed = FALSE;

   qboolean holding = BotUseLiftRoute(bot, did_shoot);

   turn(e);
   lift_think(bot, (e->v.button & IN_USE) && button_in_reach(bot));

   if (holding)
   {
      Vector v_angle(0, e->v.v_angle.y, 0);
      Vector v_new = e->v.origin + UTIL_AnglesToForward(v_angle) * (bot.f_move_speed * STEP);
      TraceResult tr;
      UTIL_TraceDuck(e->v.origin + Vector(0, 0, 4), v_new + Vector(0, 0, 4), ignore_monsters, e, &tr);
      if (tr.flFraction >= 1.0f)
         e->v.origin = v_new;
   }

   if (e->v.groundentity == lift_edict)
   {
      if (fabs(e->v.origin.x) > 80 || fabs(e->v.origin.y) > 80)
         e->v.groundentity = NULL;
      else
         e->v.origin.z = lift_edict->v.origin.z + 36;
   }

   gpGlobals->time += STEP;
   return holding;
}

// Returns time until bot could continue, or -1.
static float hold(bot_t &bot, float max_time = 30)
{
   float start = gpGlobals->time;

   while (step(bot))
      if (gpGlobals->time - start > max_time)
         return -1;

   return gpGlobals->time - start;
}

static qboolean is_up(const bot_t &bot) { return lift_state != AT_LOW && bot.pEdict->v.origin.z > 190; }

// ============================================================
// Registering lifts and finding controls
// ============================================================

static int test_add_limits(void)
{
   TEST("LiftAdd: only vertical ones, up to the limit");
   setup_lift("func_door", NULL, 0);
   ASSERT_INT(num_lifts, 1);
   LiftAdd(lift_edict, Vector(0, 0, 0), Vector(50, 0, 100));
   ASSERT_INT(num_lifts, 1);
   for (int i = 0; i < MAX_LIFTS + 5; i++)
      LiftAdd(lift_edict, Vector(0, 0, 0), Vector(0, 0, 100));
   ASSERT_INT(num_lifts, MAX_LIFTS);

   LiftAddManagerTarget(lift_edict, "classname");
   LiftAddManagerTarget(lift_edict, "wait");
   LiftAddManagerTarget(lift_edict, "#1");
   ASSERT_INT(num_manager_targets, 0);
   LiftAddManagerTarget(lift_edict, "door");
   LiftAddManagerTarget(lift_edict, "door#1");
   ASSERT_INT(num_manager_targets, 1);

   for (int i = 0; i < MAX_MANAGER_TARGETS + 5; i++)
   {
      char name[16];
      snprintf(name, sizeof(name), "x%d", i);
      LiftAddManagerTarget(lift_edict, name);
   }
   ASSERT_INT(num_manager_targets, MAX_MANAGER_TARGETS);

   LiftsReset();
   ASSERT_INT(num_lifts, 0);
   ASSERT_INT(num_manager_targets, 0);
   PASS();
   return 0;
}

static int test_controls_direct(void)
{
   TEST("LiftIsControl: button and trigger with the lift as target");
   setup_button_lift();
   edict_t *trigger = add_control("trigger_multiple", Vector(300, 0, 0), Vector(340, 40, 40), "lift");
   edict_t *other = add_control("func_button", Vector(300, 0, 0), Vector(310, 10, 10), "other");
   edict_t *light = add_control("light", Vector(0, 0, 0), Vector(1, 1, 1), "lift");

   ASSERT_TRUE(LiftIsControl(button));
   ASSERT_TRUE(LiftIsControl(trigger));
   ASSERT_FALSE(LiftIsControl(other));
   ASSERT_FALSE(LiftIsControl(light));
   ASSERT_TRUE(LiftIsLift(lifts[0].pEdict));
   ASSERT_FALSE(LiftIsLift(button));
   PASS();
   return 0;
}

static int test_controls_indirect(void)
{
   TEST("LiftIsControl: through multi_manager, relay and loops");
   setup_lift("func_door", "lift", 0);

   edict_t *manager = add_entity("multi_manager", Vector(0, 0, 0), Vector(0, 0, 0));
   manager->v.targetname = to_string("mm");
   LiftAddManagerTarget(manager, "other");
   LiftAddManagerTarget(manager, "lift#1");
   LiftAddManagerTarget(manager, "mm");

   edict_t *relay = add_control("trigger_relay", Vector(0, 0, 0), Vector(0, 0, 0), "mm");
   relay->v.targetname = to_string("relay");
   add_control("trigger_relay", Vector(0, 0, 0), Vector(0, 0, 0), "mm");  // without name

   edict_t *rot_button = add_control("func_rot_button", Vector(0, 0, 0), Vector(8, 8, 8), "relay");
   ASSERT_TRUE(LiftIsControl(rot_button));
   ASSERT_INT(lifts[0].num_controls, 1);
   PASS();
   return 0;
}

static int test_controls_limits(void)
{
   TEST("LiftFindControls: many buttons and names");
   setup_lift("func_door", "lift", 0);
   for (int i = 0; i < MAX_LIFT_CONTROLS + 3; i++)
      add_control("func_button", Vector(0, 0, 0), Vector(8, 8, 8), "lift");

   static char names[MAX_TARGET_NAMES + 3][8];
   for (int i = 0; i < MAX_TARGET_NAMES + 3; i++)
   {
      snprintf(names[i], sizeof(names[i]), "r%d", i);
      add_control("trigger_relay", Vector(0, 0, 0), Vector(0, 0, 0), "lift")->v.targetname = to_string(names[i]);
   }

   ASSERT_FALSE(LiftIsControl(lift_edict));
   ASSERT_INT(lifts[0].num_controls, MAX_LIFT_CONTROLS);
   PASS();
   return 0;
}

static int test_can_ride_down(void)
{
   TEST("LiftCanRideDown: not on plat that is not toggled");
   setup_lift("func_plat", NULL, 0);
   ASSERT_FALSE(LiftCanRideDown(lift_edict));
   lift_edict->v.spawnflags = SF_PLAT_TOGGLE;
   ASSERT_TRUE(LiftCanRideDown(lift_edict));
   setup_lift("func_door", NULL, 0);
   ASSERT_TRUE(LiftCanRideDown(lift_edict));
   PASS();
   return 0;
}

// ============================================================
// Riding up
// ============================================================

static int test_ride_up_button(void)
{
   TEST("ride up: presses the button of the lift once and stays on it");
   bot_t &bot = setup_button_lift();
   float time = hold(bot);
   ASSERT_TRUE(time > 0.8f && time < 4.0f);
   ASSERT_TRUE(is_up(bot));
   ASSERT_INT(num_uses, 1);
   ASSERT_INT(bot.stats.lifts, 1);
   ASSERT_INT(bot.stats.lifts_failed, 0);
   ASSERT_INT(bot.curr_waypoint_index, 2);
   ASSERT_TRUE(BotIsUsingLift(bot));
   ASSERT_TRUE(BotIsOnLiftAtWaypoint(bot));
   PASS();
   return 0;
}

static int test_ride_up_plat(void)
{
   TEST("ride up: plat that starts by touch");
   bot_t &bot = setup_lift("func_plat", NULL, 0);
   place_bot(bot, 44, 0, 36);
   ASSERT_TRUE(hold(bot) > 0.5f);
   ASSERT_TRUE(is_up(bot));
   ASSERT_TRUE(fabs(bot.pEdict->v.origin.x) < 30.0f);
   PASS();
   return 0;
}

static int test_ride_up_left_early(void)
{
   TEST("ride up: lift leaves before bot is at the lift start");
   bot_t &bot = setup_lift("func_plat", NULL, 0);
   set_waypoint(bot, 1);
   place_bot(bot, 60, 0, 36);
   set_lift_state(GOING_UP);
   move_lift(10);
   ASSERT_TRUE(step(bot));
   ASSERT_INT(bot.curr_waypoint_index, 2);
   ASSERT_TRUE(hold(bot) > 0);
   ASSERT_TRUE(is_up(bot));

   // without lift end there is nowhere to go
   bot_t &lost = setup_lift("func_plat", NULL, 0);
   waypoints[2].flags = W_FL_DELETED | W_FL_LIFT_END;
   set_waypoint(lost, 1);
   move_lift(10);
   step(lost);
   ASSERT_INT(lost.curr_waypoint_index, -1);
   PASS();
   return 0;
}

// Follow waypoints like navigation does when lift does not need anything.
static void walk(bot_t &bot)
{
   edict_t *e = bot.pEdict;

   if (step(bot) || bot.curr_waypoint_index == -1)
      return;

   Vector v_move = waypoints[bot.curr_waypoint_index].origin - e->v.origin;
   v_move.z = 0;
   if (v_move.Length() > 15.0f)
      e->v.origin = e->v.origin + v_move.Normalize() * 15.0f;

   if (lift_state == AT_LOW && e->v.origin.z < 40 && fabs(e->v.origin.x) < 64 && fabs(e->v.origin.y) < 64)
      e->v.groundentity = lift_edict;

   if (bot.curr_waypoint_index == 1 && (v_move.Length() < 20.0f || BotIsOnLiftAtWaypoint(bot)))
      set_waypoint(bot, 2);
}

static int test_ride_up_button_outside(void)
{
   TEST("ride up: leaves lift to press button outside and gets back");
   bot_t &bot = setup_lift("func_door", "lift", 0);
   button = add_control("func_button", Vector(292, 100, 40), Vector(308, 104, 56), "lift");
   lift_delay = 2;

   float max_x = 0;
   for (int i = 0; i < 200 && !is_up(bot); i++)
   {
      walk(bot);
      max_x = fmaxf(max_x, bot.pEdict->v.origin.x);
   }
   ASSERT_TRUE(is_up(bot));
   ASSERT_TRUE(bot.pEdict->v.groundentity == lift_edict);
   ASSERT_TRUE(max_x > 64 + LIFT_HOLD_DISTANCE);
   ASSERT_INT(num_uses, 1);
   PASS();
   return 0;
}

static int test_ride_up_button_outside_missed(void)
{
   TEST("ride up: gives up when lift always leaves without the bot");
   bot_t &bot = setup_lift("func_door", "lift", 0);
   button = add_control("func_button", Vector(292, 100, 40), Vector(308, 104, 56), "lift");

   float start = gpGlobals->time;
   while (gpGlobals->time - start < 60 && bot.waypoint_goal != -1)
      walk(bot);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_TRUE(gpGlobals->time - start < LIFT_PATIENCE + 5.0f);
   ASSERT_TRUE(num_uses > 0);
   ASSERT_INT(bot.stats.lifts, 0);
   ASSERT_INT(bot.stats.lifts_failed, 1);
   ASSERT_TRUE(BotIsAvoidingLift(bot, 2));
   PASS();
   return 0;
}

static int test_operate_interrupted(void)
{
   TEST("operating control: forgotten after a break, or when not needed");
   for (int i = 0; i < 7; i++)
   {
      bot_t &bot = setup_lift("func_door", "lift", 0);
      button = add_control("func_button", Vector(200, 100, 40), Vector(216, 104, 56), "lift");
      ASSERT_TRUE(step(bot));
      ASSERT_PTR_EQ(bot.pLiftControl, button);

      qboolean on_lift, need_high;
      ASSERT_PTR_EQ(BotFindOperatedLift(bot, on_lift, need_high), &lifts[0]);
      ASSERT_TRUE(on_lift && need_high);

      if (i == 0)
         gpGlobals->time += 1;
      else if (i == 1)
         button->free = TRUE;
      else if (i == 2)
         set_lift_state(GOING_UP);
      else if (i == 3)
         put_lift_up();
      else if (i == 4)
         num_lifts = 0;
      else if (i == 5)
         bot.lift_index = -1;
      else
         set_waypoint(bot, 3);  // changed during combat

      ASSERT_PTR_NULL(BotFindOperatedLift(bot, on_lift, need_high));
      ASSERT_PTR_NULL(bot.pLiftControl);
   }
   PASS();
   return 0;
}

static int test_no_floor_to_button(void)
{
   TEST("ride down: does not walk from raised lift into open shaft");
   bot_t &bot = setup_lift("func_door", "lift", SF_DOOR_NO_AUTO_RETURN);
   edict_t *upper = add_control("func_button", Vector(140, 60, 200), Vector(156, 64, 216), "lift");
   Vector v_stand;
   put_lift_up();
   place_bot(bot, 0, 0, 196);
   ASSERT_PTR_EQ(BotFindLiftControl(bot, lifts[0], TRUE, v_stand), upper);

   boxes[2].mins[0] = 300;
   ASSERT_PTR_NULL(BotFindLiftControl(bot, lifts[0], TRUE, v_stand));
   PASS();
   return 0;
}

static int test_button_reach(void)
{
   TEST("button is pressed only when it is in reach");
   bot_t &bot = setup_lift("func_door", "lift", 0);
   button = add_control("func_button", Vector(-8, 104, 30), Vector(8, 108, 46), "lift");
   num_boxes = 2;
   Vector v_stand;
   place_bot(bot, 0, 34, 36);
   ASSERT_PTR_EQ(BotFindLiftControl(bot, lifts[0], TRUE, v_stand), button);
   ASSERT_TRUE(v_stand.y == 46.0f);

   while (num_uses == 0 && gpGlobals->time < 110)
   {
      step(bot);
      if (bot.pEdict->v.button & IN_USE)
         ASSERT_TRUE(button_in_reach(bot));
   }
   ASSERT_INT(num_uses, 1);
   ASSERT_TRUE(bot.pEdict->v.origin.y >= 41.0f);
   PASS();
   return 0;
}

static int test_ride_up_use_door(void)
{
   TEST("ride up: door without name that is used directly");
   bot_t &bot = setup_lift("func_door", NULL, SF_DOOR_USE_ONLY);
   ASSERT_TRUE(LiftIsControl(lift_edict));
   for (int i = 0; i < 5 && bot.f_lift_use_time <= 0; i++)
      step(bot);
   ASSERT_TRUE(bot.f_lift_use_time > 0);
   ASSERT_TRUE(bot.pEdict->v.idealpitch > 80.0f);
   PASS();
   return 0;
}

static int test_ride_up_touch_button(void)
{
   TEST("ride up: walks against button that works by touch");
   bot_t &bot = setup_button_lift();
   button->v.spawnflags = SF_BUTTON_TOUCH_ONLY;
   place_bot(bot, 0, 20, 36);
   bot.pEdict->v.v_angle = Vector(0, -90, 0);

   // turns before walking
   step(bot);
   ASSERT_TRUE(bot.f_move_speed == 0.0f);
   for (int i = 0; i < 10; i++)
   {
      step(bot);
      ASSERT_TRUE(bot.pEdict->v.origin.y >= 20.0f);
   }
   ASSERT_TRUE(bot.f_move_speed == 100.0f);
   ASSERT_INT(bot.pEdict->v.button & IN_USE, 0);
   ASSERT_TRUE(bot.pEdict->v.ideal_yaw > 80 && bot.pEdict->v.ideal_yaw < 100);
   PASS();
   return 0;
}

static int test_touch_button_delay(void)
{
   TEST("touch button: lift with delay is not left without the bot");
   bot_t &bot = setup_button_lift();
   button->v.spawnflags = SF_BUTTON_TOUCH_ONLY;
   gpGlobals->time = 1;  // map has just started
   bot.f_lift_hold_start = 0;
   place_bot(bot, 0, 40, 36);
   bot.pEdict->v.v_angle = Vector(0, 90, 0);
   ASSERT_TRUE(step(bot));
   ASSERT_PTR_EQ(bot.pLiftControl, button);

   // touches
   num_boxes = 2;
   place_bot(bot, 0, 44, 36);
   ASSERT_TRUE(step(bot));
   ASSERT_TRUE(bot.f_move_speed == 100.0f);
   ASSERT_TRUE(bot.f_lift_use_time > 0);
   ASSERT_PTR_NULL(bot.pLiftControl);

   // waits in the middle and tries again later
   for (int i = 0; i < 30; i++)
      ASSERT_TRUE(step(bot));
   ASSERT_PTR_NULL(bot.pLiftControl);
   ASSERT_TRUE(fabs(bot.pEdict->v.origin.y) < 30.0f);
   for (int i = 0; i < 15; i++)
      step(bot);
   ASSERT_PTR_EQ(bot.pLiftControl, button);
   PASS();
   return 0;
}

static int test_touch_button_reach(void)
{
   TEST("touch button: bot does not walk off the lift to it");
   bot_t &bot = setup_lift("func_door", "lift", 0);
   boxes[1].mins[0] = 200;  // pit beside the lift
   button = add_control("func_button", Vector(100, -8, 40), Vector(104, 8, 56), "lift");
   button->v.spawnflags = SF_BUTTON_TOUCH_ONLY;
   Vector v_stand;
   ASSERT_PTR_NULL(BotFindLiftControl(bot, lifts[0], TRUE, v_stand));
   for (int i = 0; i < 100; i++)
   {
      step(bot);
      ASSERT_TRUE(bot.pEdict->v.origin.x < 64.0f);
   }
   button->v.spawnflags = 0;  // use key reaches it
   ASSERT_PTR_EQ(BotFindLiftControl(bot, lifts[0], TRUE, v_stand), button);
   PASS();

   TEST("touch button: above the bot is not touched");
   setup_button_lift();
   button->v.spawnflags = SF_BUTTON_TOUCH_ONLY;
   button->v.absmin.z = 80;
   button->v.absmax.z = 90;
   ASSERT_PTR_NULL(BotFindLiftControl(bot, lifts[0], TRUE, v_stand));
   place_bot(bot, 0, 44, 36);
   for (int i = 0; i < 20; i++)
      step(bot);
   ASSERT_TRUE(bot.f_lift_use_time <= 0);
   PASS();

   TEST("touch button: wide one is touched at the nearest point");
   setup_button_lift();
   button->v.spawnflags = SF_BUTTON_TOUCH_ONLY;
   button->v.absmax.x = 400;
   num_boxes = 2;
   for (int i = 0; i < 40 && bot.f_lift_use_time <= 0; i++)
      step(bot);
   ASSERT_TRUE(bot.f_lift_use_time > 0);
   ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.x, 0.0f, 1.0f);
   PASS();
   return 0;
}

static int test_touch_button_beside(void)
{
   TEST("touch button: needs floor all the way to it");
   bot_t &bot = setup_lift("func_door", "lift", 0);
   put_lift_up();
   place_bot(bot, 200, 0, 36);
   bot.pEdict->v.groundentity = NULL;
   button = add_control("func_button", Vector(300, -8, 40), Vector(304, 8, 56), "lift");
   button->v.spawnflags = SF_BUTTON_TOUCH_ONLY;
   Vector v_stand;
   ASSERT_PTR_EQ(BotFindLiftControl(bot, lifts[0], FALSE, v_stand), button);
   ASSERT_TRUE(v_stand == Vector(300 - LIFT_TOUCH_PLACE, 0, 36));

   boxes[1].maxs[0] = 260;  // enough for standing 40 units from the button
   ASSERT_PTR_NULL(BotFindLiftControl(bot, lifts[0], FALSE, v_stand));
   button->v.spawnflags = 0;
   ASSERT_PTR_EQ(BotFindLiftControl(bot, lifts[0], FALSE, v_stand), button);
   PASS();
   return 0;
}

static int test_ride_up_trigger(void)
{
   TEST("ride up: walks into trigger");
   bot_t &bot = setup_lift("func_door", "lift", 0);
   add_control("trigger_multiple", Vector(-60, -60, 0), Vector(-30, 60, 80), "lift");
   for (int i = 0; i < 40 && bot.f_lift_use_time <= 0; i++)
      step(bot);
   ASSERT_TRUE(bot.f_lift_use_time > 0);
   ASSERT_PTR_NULL(bot.pLiftControl);
   ASSERT_TRUE(bot.pEdict->v.origin.x < -14.0f);
   ASSERT_INT(bot.pEdict->v.button & IN_USE, 0);

   // trigger beside the lift
   bot_t &out = setup_lift("func_door", "lift", 0);
   edict_t *trigger = add_control("trigger_multiple", Vector(120, -60, 0), Vector(160, 60, 80), "lift");
   Vector v_stand;
   ASSERT_PTR_EQ(BotFindLiftControl(out, lifts[0], TRUE, v_stand), trigger);
   ASSERT_TRUE(v_stand.x == 120.0f);
   PASS();
   return 0;
}

static int test_ride_up_bad_controls(void)
{
   TEST("ride up: removed, hidden and distant controls are not used");
   bot_t &bot = setup_button_lift();
   Vector v_stand;
   ASSERT_PTR_EQ(BotFindLiftControl(bot, lifts[0], TRUE, v_stand), button);

   button->free = TRUE;
   ASSERT_PTR_NULL(BotFindLiftControl(bot, lifts[0], TRUE, v_stand));
   button->free = FALSE;

   add_box(-30, 52, 30, 30, 56, 70);
   ASSERT_PTR_NULL(BotFindLiftControl(bot, lifts[0], TRUE, v_stand));

   bot_t &far_bot = setup_lift("func_door", "lift", 0);
   add_control("func_button", Vector(700, 0, 40), Vector(716, 4, 56), "lift");
   ASSERT_PTR_NULL(BotFindLiftControl(far_bot, lifts[0], TRUE, v_stand));
   PASS();
   return 0;
}

static int test_ride_up_broken(void)
{
   TEST("ride up: gives up when lift does not move and avoids it");
   bot_t &bot = setup_button_lift();
   lift_blocked = TRUE;
   BotSetTrackSoundGoal(bot, 3, button);
   float time = hold(bot);
   ASSERT_TRUE(time > LIFT_PATIENCE && time < LIFT_PATIENCE + 2.0f);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   ASSERT_PTR_NULL(bot.pTrackSoundEdict);
   ASSERT_FALSE(BotIsHoldingForLift(bot));
   ASSERT_TRUE(BotIsAvoidingLift(bot, 2));
   ASSERT_FALSE(BotIsAvoidingLift(bot, 1));

   set_waypoint(bot, 2);
   ASSERT_FALSE(step(bot));

   waypoints[3].flags = W_FL_LIFT_END;  // of some other lift
   ASSERT_FALSE(BotIsAvoidingLift(bot, 3));

   gpGlobals->time += LIFT_AVOID_TIME;
   ASSERT_FALSE(BotIsAvoidingLift(bot, 2));
   PASS();
   return 0;
}

static int test_ride_up_slow(void)
{
   TEST("ride up: slow lift is not left in the middle");
   bot_t &bot = setup_lift("func_plat", NULL, 0);
   set_lift_state(GOING_UP);
   ASSERT_TRUE(step(bot));
   gpGlobals->time += 2;
   lift_edict->v.speed = 0;
   ASSERT_TRUE(LiftPatience(lifts[0]) > LIFT_PATIENCE + 3.0f);

   bot.f_lift_hold_start = gpGlobals->time - 100;
   ASSERT_TRUE(BotUseLiftRoute(bot, FALSE));

   // wrong way
   set_lift_state(GOING_DOWN);
   ASSERT_FALSE(BotUseLiftRoute(bot, FALSE));
   ASSERT_INT(bot.waypoint_goal, -1);
   PASS();
   return 0;
}

static int test_removed_lift(void)
{
   TEST("lift that map logic has removed is ignored");
   bot_t &bot = setup_button_lift();
   LiftAddManagerTarget(button, "lift");
   lift_edict->free = TRUE;
   ASSERT_FALSE(step(bot));
   ASSERT_FALSE(BotIsUsingLift(bot));
   ASSERT_FALSE(BotIsOnLiftAtWaypoint(bot));
   ASSERT_FALSE(LiftIsControl(button));
   bot.lift_avoided = 0;
   bot.f_lift_avoid_time = gpGlobals->time + 10;
   ASSERT_FALSE(BotIsAvoidingLift(bot, 2));
   set_waypoint(bot, 1);
   ASSERT_FALSE(step(bot));

   // removed multi_manager
   setup_button_lift();
   edict_t *manager = add_entity("multi_manager", Vector(0, 0, 0), Vector(0, 0, 0));
   manager->v.targetname = to_string("mm");
   edict_t *other = add_control("func_button", Vector(0, 0, 0), Vector(8, 8, 8), "mm");
   LiftAddManagerTarget(manager, "lift");
   manager->free = TRUE;
   ASSERT_FALSE(LiftIsControl(other));
   PASS();
   return 0;
}

static int test_stacked_lifts(void)
{
   TEST("waypoints of another lift above are not mixed");
   bot_t &bot = setup_button_lift();
   waypoints[1].origin.z = 1038;
   ASSERT_INT(LiftFindWaypoint(lifts[0], W_FL_LIFT_START), -1);
   waypoints[1].origin.z = 38;
   ASSERT_INT(LiftFindWaypoint(lifts[0], W_FL_LIFT_START), 1);
   waypoints[2].origin.z = 1198;
   ASSERT_FALSE(BotIsUsingLift(bot));
   PASS();
   return 0;
}

static int test_ride_missed(void)
{
   TEST("ride up: bot that is not on the lift goes to the lift start");
   bot_t &bot = setup_button_lift();
   bot.pEdict->v.groundentity = NULL;
   place_bot(bot, 200, 0, 36);
   ASSERT_FALSE(step(bot));
   ASSERT_INT(bot.curr_waypoint_index, 1);

   // lift is away
   move_lift(TRAVEL / 2);
   set_lift_state(GOING_DOWN);
   set_waypoint(bot, 2);
   place_bot(bot, 130, 0, 36);
   ASSERT_TRUE(step(bot));
   ASSERT_INT(bot.curr_waypoint_index, 1);

   // from above lift end is reached only when lift is there
   move_lift(0);
   set_lift_state(AT_LOW);
   set_waypoint(bot, 2);
   place_bot(bot, 130, 0, 196);
   ASSERT_FALSE(step(bot));
   ASSERT_INT(bot.curr_waypoint_index, -1);

   put_lift_up();
   set_waypoint(bot, 2);
   ASSERT_FALSE(step(bot));
   ASSERT_INT(bot.curr_waypoint_index, 2);
   PASS();
   return 0;
}

static int test_ride_fighting(void)
{
   TEST("ride up: stands still when shooting on moving lift");
   bot_t &bot = setup_button_lift();
   ASSERT_FALSE(step(bot, TRUE));
   ASSERT_FALSE(BotIsHoldingForLift(bot));

   set_lift_state(GOING_UP);
   move_lift(20);
   bot.pEdict->v.origin.z = 56;
   bot.f_move_speed = 300;
   ASSERT_TRUE(BotUseLiftRoute(bot, TRUE));
   ASSERT_TRUE(bot.f_move_speed == 0.0f);
   ASSERT_TRUE(BotIsHoldingForLift(bot));
   PASS();
   return 0;
}

static int test_ride_fighting_counted(void)
{
   TEST("ride up: whole ride with shooting is counted");
   bot_t &bot = setup_button_lift();
   bot.lift_index = -1;
   set_lift_state(GOING_UP);
   for (int i = 0; i < 1000 && lift_state == GOING_UP; i++)
      step(bot, TRUE);
   ASSERT_TRUE(is_up(bot));
   step(bot, TRUE);
   step(bot, TRUE);
   ASSERT_INT(bot.stats.lifts, 1);
   ASSERT_FALSE(bot.stats.b_riding_lift);

   PASS();
   return 0;
}

static int test_ride_waypoint_lost(void)
{
   TEST("ride up: counted also when waypoint is lost");
   bot_t &bot = setup_button_lift();
   set_lift_state(GOING_UP);
   step(bot);
   ASSERT_TRUE(bot.stats.b_riding_lift);
   bot.curr_waypoint_index = -1;
   for (int i = 0; i < 1000 && lift_state == GOING_UP; i++)
   {
      ASSERT_INT(bot.stats.lifts, 0);
      step(bot);
   }
   step(bot);
   ASSERT_INT(bot.stats.lifts, 1);

   // jumped off
   bot_t &other = setup_button_lift();
   set_lift_state(GOING_UP);
   step(other);
   other.jump_state = JUMP_FLYING;
   other.pEdict->v.groundentity = NULL;
   place_bot(other, 300, 0, 200);
   step(other);
   ASSERT_FALSE(other.stats.b_riding_lift);
   ASSERT_INT(other.stats.lifts, 0);
   PASS();
   return 0;
}

static int test_ride_jumping(void)
{
   TEST("ride up: bot in the air is still on the lift");
   bot_t &bot = setup_button_lift();
   bot.b_on_ground = FALSE;
   bot.pEdict->v.groundentity = NULL;
   place_bot(bot, 0, 0, 70);
   ASSERT_TRUE(BotIsUsingLift(bot));
   ASSERT_FALSE(BotIsOnLiftAtWaypoint(bot));
   place_bot(bot, 0, 0, 120);
   ASSERT_FALSE(BotIsUsingLift(bot));
   place_bot(bot, 100, 0, 40);
   ASSERT_FALSE(BotIsUsingLift(bot));

   bot.curr_waypoint_index = -1;
   ASSERT_FALSE(BotIsUsingLift(bot));
   ASSERT_FALSE(BotIsOnLiftAtWaypoint(bot));
   set_waypoint(bot, 0);
   ASSERT_FALSE(BotIsUsingLift(bot));
   ASSERT_FALSE(BotIsOnLiftAtWaypoint(bot));
   PASS();
   return 0;
}

static int test_brake(void)
{
   TEST("fast bot brakes instead of sliding over the lift");
   bot_t &bot = setup_button_lift();
   bot.pEdict->v.velocity = Vector(-300, 0, 0);
   bot.pEdict->v.v_angle = Vector(0, 180, 0);
   ASSERT_TRUE(BotUseLiftRoute(bot, FALSE));
   ASSERT_TRUE(bot.f_move_speed == -bot.f_max_speed);
   ASSERT_FALSE(bot.b_not_maxspeed);
   PASS();
   return 0;
}

static int test_not_holding(void)
{
   TEST("BotUseLiftRoute: other movement is not disturbed");
   bot_t &bot = setup_button_lift();
   bot.b_on_ladder = TRUE;
   ASSERT_FALSE(step(bot));
   bot.b_on_ladder = FALSE;
   bot.b_in_water = TRUE;
   ASSERT_FALSE(step(bot));
   bot.b_in_water = FALSE;
   bot.jump_state = JUMP_RUN_UP;
   ASSERT_FALSE(step(bot));
   bot.jump_state = JUMP_NONE;
   bot.curr_waypoint_index = -1;
   ASSERT_FALSE(step(bot));

   // elsewhere at the same level, and far below
   put_lift_up();
   set_waypoint(bot, 0);
   place_bot(bot, 400, 200, 36);
   ASSERT_FALSE(step(bot));
   waypoints[0].origin = Vector(400, 0, -500);
   place_bot(bot, -400, 0, -500);
   ASSERT_FALSE(step(bot));
   PASS();
   return 0;
}

// ============================================================
// Waiting and riding down
// ============================================================

static int test_wait_below(void)
{
   TEST("wait: stays outside until lift has come down");
   bot_t &bot = setup_button_lift();
   put_lift_up();
   set_waypoint(bot, 1);
   bot.pEdict->v.groundentity = NULL;
   place_bot(bot, 130, 0, 36);
   while (step(bot))
      ASSERT_TRUE(bot.pEdict->v.origin.x > 80);
   ASSERT_INT(lift_state, AT_LOW);
   ASSERT_INT(num_uses, 0);
   ASSERT_INT(bot.curr_waypoint_index, 1);

   // still far away
   put_lift_up();
   place_bot(bot, 400, 0, 36);
   ASSERT_FALSE(step(bot));
   PASS();
   return 0;
}

static int test_wait_get_out(void)
{
   TEST("wait: leaves from below the lift through the open side");
   const char *classnames[2] = { "func_door", "func_plat" };
   for (int i = 0; i < 2; i++)
   {
      bot_t &bot = setup_lift(classnames[i], NULL, 0);
      put_lift_up();
      set_waypoint(bot, 1);
      bot.pEdict->v.groundentity = NULL;
      place_bot(bot, -30, 0, 36);
      ASSERT_TRUE(hold(bot) > 0);
      ASSERT_INT(lift_state, AT_LOW);
      ASSERT_TRUE(bot.pEdict->v.origin.x > 64 + (i ? 78 : 54));
   }

   // no way out
   bot_t &trapped = setup_lift("func_door", NULL, 0);
   put_lift_up();
   add_box(64, -64, 0, 70, 64, 100);
   set_waypoint(trapped, 1);
   trapped.pEdict->v.groundentity = NULL;
   place_bot(trapped, -30, 0, 36);
   ASSERT_TRUE(step(trapped));
   ASSERT_TRUE(trapped.f_move_speed == 0.0f);
   PASS();
   return 0;
}

static int test_wait_crossing(void)
{
   TEST("wait: way across the lower level");
   bot_t &bot = setup_button_lift();
   num_boxes = 2;  // open on all sides
   waypoints[0].origin = Vector(-200, 0, 36);
   set_waypoint(bot, 0);
   bot.pEdict->v.groundentity = NULL;

   // passes below the raised lift, but not when it comes down
   put_lift_up();
   place_bot(bot, 130, 0, 36);
   ASSERT_FALSE(step(bot));
   set_lift_state(GOING_DOWN);
   ASSERT_TRUE(step(bot));

   // thick lift fills the shaft
   set_lift_state(AT_HIGH);
   boxes[0].mins[2] = 0;
   ASSERT_TRUE(step(bot));

   move_lift(0);
   set_lift_state(AT_LOW);
   ASSERT_FALSE(step(bot));
   PASS();
   return 0;
}

static int test_call_toggled(void)
{
   TEST("call: toggled lift that stays up is called with button");
   bot_t &bot = setup_lift("func_door", "lift", SF_DOOR_NO_AUTO_RETURN);
   button = add_control("func_button", Vector(130, 100, 40), Vector(146, 104, 56), "lift");
   lift_wait = -1;
   put_lift_up();
   set_waypoint(bot, 1);
   bot.pEdict->v.groundentity = NULL;
   place_bot(bot, 130, 0, 36);
   float time = hold(bot);
   ASSERT_TRUE(time > 0.8f && time < 5.0f);
   ASSERT_INT(num_uses, 1);
   ASSERT_INT(lift_state, AT_LOW);
   PASS();
   return 0;
}

static int test_ride_down(void)
{
   TEST("ride down: stays on the lift that returns");
   bot_t &bot = setup_button_lift();
   put_lift_up();
   set_waypoint(bot, 1);
   bot.waypoint_goal = 0;
   place_bot(bot, 0, 0, 196);
   ASSERT_TRUE(hold(bot) > 1.0f);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_INT(num_uses, 0);
   ASSERT_INT(lift_state, AT_LOW);
   ASSERT_TRUE(BotIsOnLiftAtWaypoint(bot));

   // goal is the lift start itself
   put_lift_up();
   bot.waypoint_goal = 1;
   place_bot(bot, 0, 0, 196);
   ASSERT_TRUE(step(bot));
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();
   return 0;
}

static int test_ride_down_toggled(void)
{
   TEST("ride down: another button at the top");
   bot_t &bot = setup_lift("func_plat", "lift", SF_PLAT_TOGGLE);
   button = add_control("func_button", Vector(-8, 60, 200), Vector(8, 64, 216), "lift");
   lift_wait = -1;
   put_lift_up();
   set_waypoint(bot, 1);
   bot.waypoint_goal = 0;
   place_bot(bot, 0, 0, 196);
   float time = hold(bot);
   ASSERT_TRUE(time > 0.8f && time < 4.0f);
   ASSERT_INT(num_uses, 1);
   ASSERT_INT(lift_state, AT_LOW);
   PASS();
   return 0;
}

static int test_ride_down_plat(void)
{
   TEST("ride down: not with plat that stays up below the bot");
   bot_t &bot = setup_lift("func_plat", NULL, 0);
   put_lift_up();
   set_waypoint(bot, 0);
   bot.waypoint_goal = 0;
   place_bot(bot, 0, 0, 196);
   ASSERT_FALSE(step(bot));
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_TRUE(BotIsAvoidingLift(bot, 2));
   PASS();
   return 0;
}

static int test_face_exit(void)
{
   TEST("rider looks towards the way out");
   bot_t &bot = setup_button_lift();
   set_lift_state(GOING_UP);
   bot.pEdict->v.ideal_yaw = 180;
   ASSERT_TRUE(step(bot));
   ASSERT_TRUE(fabs(bot.pEdict->v.ideal_yaw) < 1.0f);

   bot.waypoint_goal = -1;
   bot.pEdict->v.ideal_yaw = 90;
   ASSERT_TRUE(step(bot));
   ASSERT_TRUE(bot.pEdict->v.ideal_yaw == 90.0f);
   PASS();
   return 0;
}

int main(void)
{
   int fail = 0;

   printf("=== bot_lift.cpp tests ===\n\n");

   fail |= test_add_limits();
   fail |= test_controls_direct();
   fail |= test_controls_indirect();
   fail |= test_controls_limits();
   fail |= test_can_ride_down();

   fail |= test_ride_up_button();
   fail |= test_ride_up_plat();
   fail |= test_ride_up_left_early();
   fail |= test_ride_up_button_outside();
   fail |= test_ride_up_button_outside_missed();
   fail |= test_operate_interrupted();
   fail |= test_no_floor_to_button();
   fail |= test_button_reach();
   fail |= test_ride_up_use_door();
   fail |= test_ride_up_touch_button();
   fail |= test_touch_button_delay();
   fail |= test_touch_button_reach();
   fail |= test_touch_button_beside();
   fail |= test_ride_up_trigger();
   fail |= test_ride_up_bad_controls();
   fail |= test_ride_up_broken();
   fail |= test_ride_up_slow();
   fail |= test_removed_lift();
   fail |= test_stacked_lifts();
   fail |= test_ride_missed();
   fail |= test_ride_fighting();
   fail |= test_ride_fighting_counted();
   fail |= test_ride_waypoint_lost();
   fail |= test_ride_jumping();
   fail |= test_brake();
   fail |= test_not_holding();

   fail |= test_wait_below();
   fail |= test_wait_get_out();
   fail |= test_wait_crossing();
   fail |= test_call_toggled();
   fail |= test_ride_down();
   fail |= test_ride_down_toggled();
   fail |= test_ride_down_plat();
   fail |= test_face_exit();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail;
}
