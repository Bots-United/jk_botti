//
// JK_Botti - tests for bot_jump.cpp
//
// test_bot_jump.cpp
//

#include <math.h>

#include "../bot_jump.cpp"

#include "engine_mock.h"
#include "box_world.h"
#include "test_common.h"

// ============================================================
// Route matrix
// ============================================================

static float dist[16][16];
static qboolean matrix_ready = TRUE;

float WaypointDistanceFromTo(int src, int dest) { return dist[src][dest]; }

int WaypointRouteFromTo(int src, int dest)
{
   if (!matrix_ready || dist[src][dest] >= WAYPOINT_MAX_DISTANCE)
      return WAYPOINT_UNREACHABLE;
   return dest;
}

static void set_route(int a, int b, float distance)
{
   dist[a][b] = dist[b][a] = distance;
}

// ============================================================
// Two platforms with a deep gap between them. Waypoints 0 and 1 are on both sides, 2 is the goal
// behind waypoint 1 and 3 is behind waypoint 0.
// ============================================================

static bot_t &setup_platforms(float gap, float height)
{
   mock_reset();
   box_world_reset();
   JumpLinksReset();
   num_jump_hazards = 0;
   matrix_ready = TRUE;

   add_box(-600, -300, -64, 0, 300, 0);
   add_box(gap, -300, height - 64, gap + 600, 300, height);
   add_box(-2000, -2000, -1000, 4000, 2000, -900);

   num_waypoints = 4;
   waypoints[0].origin = Vector(-100, 0, 36);
   waypoints[1].origin = Vector(gap + 100, 0, height + 36);
   waypoints[2].origin = Vector(gap + 500, 0, height + 36);
   waypoints[3].origin = Vector(-500, 0, 36);

   for (int i = 0; i < 16; i++)
      for (int j = 0; j < 16; j++)
         dist[i][j] = (i == j) ? 0 : 3000;
   set_route(1, 2, 400);
   set_route(0, 3, 400);

   edict_t *e = mock_alloc_edict();
   bot_t &bot = bots[0];
   bot.pEdict = e;
   bot.is_used = TRUE;
   bot.bot_skill = 0;
   bot.b_longjump = TRUE;
   bot.b_on_ground = TRUE;
   bot.f_max_speed = 320;
   bot.f_frame_time = 0.03f;
   bot.jump_goal = -1;
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 2;
   e->v.origin = waypoints[0].origin;
   gpGlobals->time = 100;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].can_longjump = TRUE;
      skill_settings[i].route_longjump_frequency = 100;
   }

   return bot;
}

static void find_links(void)
{
   for (int i = 0; i < 100; i++)
      JumpLinksThink(0);
}

static qboolean has_link(int src, int dst)
{
   for (int i = 0; i < num_jump_links; i++)
      if (jump_links[i].src == src && jump_links[i].dst == dst)
         return TRUE;
   return FALSE;
}

// Turn towards ideal angles and move like player on the ground or in the air. Returns TRUE after landing.
static qboolean run_jump(bot_t &bot, float seconds)
{
   edict_t *e = bot.pEdict;
   const float dt = 0.03f;

   for (float t = 0; t < seconds; t += dt)
   {
      bot.b_longjump_do_jump = FALSE;

      if (!BotFollowJumpLink(bot, FALSE))
         return bot.f_jump_retry_time <= gpGlobals->time;

      if (bot.b_longjump_do_jump)
      {
         e->v.velocity = UTIL_AnglesToForward(e->v.v_angle) * LONGJUMP_SPEED;
         e->v.velocity.z = LONGJUMP_UP_SPEED;
         bot.b_on_ground = FALSE;
      }
      else if (bot.b_on_ground)
         e->v.velocity = bot.v_jump_move;

      e->v.v_angle.x += (e->v.idealpitch - e->v.v_angle.x) * 0.5f;
      e->v.v_angle.y += UTIL_WrapAngle(e->v.ideal_yaw - e->v.v_angle.y) * 0.5f;

      Vector v_from = e->v.origin;
      Vector v_to = v_from + e->v.velocity * dt;
      if (!bot.b_on_ground)
      {
         v_to.z -= 0.5f * 800 * dt * dt;
         e->v.velocity.z -= 800 * dt;
      }

      TraceResult tr;
      box_world_trace(v_from, v_to, 1, human_hull, e, &tr);
      e->v.origin = tr.vecEndPos;
      if (!bot.b_on_ground && tr.flFraction < 1.0f && tr.vecPlaneNormal.z > 0.7f)
         bot.b_on_ground = TRUE;

      gpGlobals->time += dt;
   }

   return FALSE;
}

// ============================================================
// Flight
// ============================================================

static int test_flight_time(void)
{
   TEST("JumpFlightTime: heights and gravity");
   setup_platforms(300, 0);

   ASSERT_FLOAT_NEAR(JumpFlightTime(LONGJUMP_UP_SPEED, 0), 0.748f, 0.002f);
   ASSERT_TRUE(JumpFlightTime(LONGJUMP_UP_SPEED, 40) < 0.748f);
   ASSERT_TRUE(JumpFlightTime(LONGJUMP_UP_SPEED, -40) > 0.75f);
   ASSERT_TRUE(JumpFlightTime(LONGJUMP_UP_SPEED, 60) < 0);

   mock_cvar_sv_gravity_val = 400;
   ASSERT_FLOAT_NEAR(JumpFlightTime(LONGJUMP_UP_SPEED, 0), 1.497f, 0.002f);
   mock_cvar_sv_gravity_val = 0;
   ASSERT_TRUE(JumpFlightTime(LONGJUMP_UP_SPEED, 0) < 0);

   PASS();
   return 0;
}

static int test_flight_is_clear(void)
{
   TEST("JumpFlightIsClear: wall and low ceiling block");
   setup_platforms(300, 0);

   Vector v_start(-20, 0, 37), v_velocity(LONGJUMP_SPEED, 0, LONGJUMP_UP_SPEED);

   ASSERT_TRUE(JumpFlightIsClear(v_start, v_velocity, 0.74f, ignore_monsters, NULL));

   add_box(150, -300, 0, 160, 300, 60);
   ASSERT_FALSE(JumpFlightIsClear(v_start, v_velocity, 0.74f, ignore_monsters, NULL));
   num_boxes--;

   add_box(100, -300, 110, 200, 300, 120);
   ASSERT_FALSE(JumpFlightIsClear(v_start, v_velocity, 0.74f, ignore_monsters, NULL));

   PASS();
   return 0;
}

// ============================================================
// Link search
// ============================================================

static int test_links_over_gap(void)
{
   TEST("JumpLinksThink: finds link over gap, both directions");
   setup_platforms(300, 0);
   find_links();

   ASSERT_TRUE(has_link(0, 1));
   ASSERT_TRUE(has_link(1, 0));
   ASSERT_FALSE(has_link(1, 2));

   // take-off and landing are on the platforms and not at the edge
   const jump_link_t &link = jump_links[0];
   ASSERT_INT(link.src, 0);
   ASSERT_TRUE(link.v_launch.x < -16 && link.v_launch.x > -120);
   ASSERT_TRUE(link.v_land.x > 316 && link.v_land.x < 420);
   ASSERT_FLOAT_NEAR(link.v_launch.z, 36, 0.5f);

   PASS();
   return 0;
}

static int test_links_rejected(void)
{
   TEST("JumpLinksThink: no link when it cannot work or has no use");

   setup_platforms(500, 0);  // too long
   find_links();
   ASSERT_INT(num_jump_links, 0);

   setup_platforms(300, 70);  // too high in one direction
   find_links();
   ASSERT_FALSE(has_link(0, 1));

   setup_platforms(300, 0);  // walking is as short
   set_route(0, 1, 350);
   set_route(0, 2, 750);
   set_route(1, 3, 750);
   find_links();
   ASSERT_INT(num_jump_links, 0);

   setup_platforms(300, 0);  // no way back
   dist[1][0] = WAYPOINT_UNREACHABLE;
   find_links();
   ASSERT_FALSE(has_link(0, 1));

   setup_platforms(300, 0);  // wall between
   add_box(100, -300, -500, 200, 300, 500);
   find_links();
   ASSERT_INT(num_jump_links, 0);

   setup_platforms(300, 0);  // pillar beside the flight path
   add_box(100, 20, -500, 200, 300, 500);
   find_links();
   ASSERT_INT(num_jump_links, 0);

   setup_platforms(-10, 0);  // no gap
   find_links();
   ASSERT_INT(num_jump_links, 0);

   PASS();
   return 0;
}

static int test_links_waypoint_types(void)
{
   TEST("JumpLinksThink: skips ladders, lifts and deleted waypoints");

   const int flags[] = { (int)W_FL_DELETED, W_FL_AIMING, W_FL_LADDER, W_FL_CROUCH, W_FL_LIFT_START, W_FL_LIFT_END };

   for (unsigned int i = 0; i < ARRAYSIZE(flags); i++)
   {
      setup_platforms(300, 0);
      waypoints[1].flags = flags[i];
      find_links();
      ASSERT_FALSE(has_link(0, 1));
      ASSERT_FALSE(has_link(1, 0));
   }

   // waypoint in mid-air
   setup_platforms(300, 0);
   waypoints[1].origin.z += 200;
   find_links();
   ASSERT_FALSE(has_link(0, 1));

   PASS();
   return 0;
}

static int water_on_right(const float *origin)
{
   return origin[0] > 200 ? CONTENTS_WATER : CONTENTS_EMPTY;
}

static int test_links_hazards(void)
{
   TEST("JumpLinksThink: no landing to water or trigger_hurt");

   setup_platforms(300, 0);
   mock_point_contents_fn = water_on_right;
   find_links();
   ASSERT_INT(num_jump_links, 0);

   setup_platforms(300, 0);
   edict_t *hurt = mock_alloc_edict();
   mock_set_classname(hurt, "trigger_hurt");
   hurt->v.solid = SOLID_TRIGGER;
   hurt->v.absmin = Vector(100, -300, 0);
   hurt->v.absmax = Vector(200, 300, 200);
   find_links();
   ASSERT_INT(num_jump_links, 0);

   // switched off
   hurt->v.solid = SOLID_NOT;
   JumpLinksReset();
   find_links();
   ASSERT_TRUE(has_link(0, 1));

   // deep below the flight path
   setup_platforms(300, 0);
   hurt = mock_alloc_edict();
   mock_set_classname(hurt, "trigger_hurt");
   hurt->v.solid = SOLID_TRIGGER;
   hurt->v.absmin = Vector(0, -300, -900);
   hurt->v.absmax = Vector(300, 300, -500);
   find_links();
   ASSERT_TRUE(has_link(0, 1));

   PASS();
   return 0;
}

static int test_links_wait_for_matrix(void)
{
   TEST("JumpLinksThink: waits for route matrix, runs once");
   setup_platforms(300, 0);

   matrix_ready = FALSE;
   find_links();
   ASSERT_INT(jump_link_next_src, -1);

   // one waypoint at a time when there is no time left
   matrix_ready = TRUE;
   JumpLinksThink(0);
   ASSERT_INT(jump_link_next_src, 1);

   JumpLinksThink(UTIL_GetSecs() + 60);
   ASSERT_INT(jump_link_next_src, num_waypoints);

   int count = num_jump_links;
   JumpLinksThink(0);
   ASSERT_INT(num_jump_links, count);

   JumpLinksReset();
   ASSERT_INT(num_jump_links, 0);

   PASS();
   return 0;
}

static int test_links_gravity_change(void)
{
   TEST("JumpLinksThink: searches again when gravity changes");
   setup_platforms(500, 0);
   find_links();
   ASSERT_INT(num_jump_links, 0);

   mock_cvar_sv_gravity_val = 400;
   find_links();
   ASSERT_TRUE(has_link(0, 1));

   PASS();
   return 0;
}

static int test_links_keep_best(void)
{
   TEST("JumpAddLink: keeps the most useful links of waypoint");
   setup_platforms(300, 0);

   jump_link_t link;
   link.v_launch = link.v_land = Vector(0, 0, 0);
   link.src = 0;

   for (int i = 1; i <= MAX_JUMPS_PER_WAYPOINT + 2; i++)
   {
      link.dst = i;
      waypoints[i].origin = waypoints[1].origin;
      dist[0][i] = 1000 + 100 * i;
      JumpAddLink(link, JumpLinkSaving(0, i), 0);
   }

   ASSERT_INT(num_jump_links, MAX_JUMPS_PER_WAYPOINT);
   ASSERT_FALSE(has_link(0, 1));
   ASSERT_FALSE(has_link(0, 2));
   ASSERT_TRUE(has_link(0, MAX_JUMPS_PER_WAYPOINT + 2));

   link.dst = 1;
   JumpAddLink(link, JumpLinkSaving(0, 1), 0);
   ASSERT_FALSE(has_link(0, 1));

   PASS();
   return 0;
}

// ============================================================
// Route selection
// ============================================================

static int test_route_uses_link(void)
{
   TEST("BotJumpSelectRoute: jump starts at link source");
   bot_t &bot = setup_platforms(300, 0);
   find_links();

   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
   ASSERT_INT(bot.jump_link.dst, 1);

   PASS();
   return 0;
}

static int test_route_goes_to_link(void)
{
   TEST("BotJumpSelectRoute: walks to link source first");
   bot_t &bot = setup_platforms(300, 0);
   find_links();

   bot.curr_waypoint_index = 3;
   ASSERT_INT(BotJumpSelectRoute(bot, 2), 0);
   ASSERT_INT(bot.jump_state, JUMP_NONE);

   PASS();
   return 0;
}

static int test_route_without_link(void)
{
   TEST("BotJumpSelectRoute: walks when jump is not possible");

   bot_t &bot = setup_platforms(300, 0);
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);  // no links yet

   find_links();

   bot.b_longjump = FALSE;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   bot.b_longjump = TRUE;

   skill_settings[0].can_longjump = FALSE;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   skill_settings[0].can_longjump = TRUE;

   bot.pBotEnemy = mock_alloc_edict();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   bot.pBotEnemy = NULL;

   bot.b_in_water = TRUE;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   bot.b_in_water = FALSE;

   bot.f_jump_retry_time = gpGlobals->time + 1;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   bot.f_jump_retry_time = 0;

   // passed the waypoint on a floor below it
   bot.pEdict->v.origin.z -= 100;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   bot.pEdict->v.origin = waypoints[0].origin;

   // no gain
   set_route(0, 2, 500);
   ASSERT_INT(BotJumpSelectRoute(bot, 2), 2);

   PASS();
   return 0;
}

static int test_route_skill(void)
{
   TEST("BotJumpSelectRoute: frequency by skill, decided per goal");
   bot_t &bot = setup_platforms(300, 0);
   find_links();

   skill_settings[0].route_longjump_frequency = 0;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);

   // same goal, no new decision
   skill_settings[0].route_longjump_frequency = 100;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);

   bot.jump_goal = -1;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);

   PASS();
   return 0;
}

// ============================================================
// Jumping
// ============================================================

static int test_jump_lands(void)
{
   TEST("BotFollowJumpLink: runs, jumps and lands on other side");

   const float gaps[] = { 220, 250, 280 };
   const float heights[] = { 0, 30, -100 };

   for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++)
      {
         bot_t &bot = setup_platforms(gaps[i], heights[j]);
         find_links();
         ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
         bot.pEdict->v.v_angle.y = bot.pEdict->v.ideal_yaw = 130;

         ASSERT_TRUE(run_jump(bot, 6));
         ASSERT_INT(bot.jump_state, JUMP_NONE);
         ASSERT_TRUE(bot.pEdict->v.origin.x > gaps[i]);
         ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, heights[j] + 36, 1.0f);
      }

   PASS();
   return 0;
}

static int test_jump_long_run_up(void)
{
   TEST("BotFollowJumpLink: runs along the line to far launch place");
   bot_t &bot = setup_platforms(300, 0);
   waypoints[0].origin = Vector(-300, 40, 36);
   find_links();
   bot.pEdict->v.origin = waypoints[0].origin;

   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   ASSERT_TRUE(run_jump(bot, 6));
   ASSERT_TRUE(bot.pEdict->v.origin.x > 300);

   PASS();
   return 0;
}

static int test_jump_blocked(void)
{
   TEST("BotFollowJumpLink: waits when way is blocked, then gives up");
   bot_t &bot = setup_platforms(300, 0);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);

   add_box(150, -300, -100, 160, 300, 200);

   ASSERT_FALSE(run_jump(bot, 6));
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_TRUE(bot.f_jump_retry_time > gpGlobals->time);
   ASSERT_TRUE(bot.pEdict->v.origin.x < 0);
   ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, 36, 1.0f);

   PASS();
   return 0;
}

static int test_jump_too_far(void)
{
   TEST("BotFollowJumpLink: does not jump when landing is too far");
   bot_t &bot = setup_platforms(300, 0);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   bot.jump_link.v_land.x += 300;

   ASSERT_FALSE(run_jump(bot, 6));
   ASSERT_TRUE(bot.pEdict->v.origin.x < 0);

   PASS();
   return 0;
}

static int test_jump_interrupted(void)
{
   TEST("BotFollowJumpLink: enemy or grenade interrupts run-up only");
   bot_t &bot = setup_platforms(300, 0);
   find_links();

   BotJumpSelectRoute(bot, 3);
   ASSERT_FALSE(BotFollowJumpLink(bot, TRUE));
   ASSERT_INT(bot.curr_waypoint_index, -1);

   bot.curr_waypoint_index = 0;
   bot.f_jump_retry_time = 0;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   bot.f_grenade_found_time = gpGlobals->time;
   ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));

   bot.jump_state = JUMP_FLYING;
   bot.f_jump_state_time = gpGlobals->time;
   bot.b_on_ground = FALSE;
   ASSERT_TRUE(BotFollowJumpLink(bot, TRUE));

   PASS();
   return 0;
}

static int test_jump_missed(void)
{
   TEST("BotFollowJumpLink: missed landing");
   bot_t &bot = setup_platforms(300, 0);
   find_links();
   BotJumpSelectRoute(bot, 3);

   bot.jump_state = JUMP_FLYING;
   bot.f_jump_state_time = gpGlobals->time - 2;
   bot.pEdict->v.origin = Vector(150, 0, -864);
   ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_TRUE(bot.f_jump_retry_time > gpGlobals->time);

   PASS();
   return 0;
}

static int test_jump_fell_before(void)
{
   TEST("BotFollowJumpLink: fell down before the jump");
   bot_t &bot = setup_platforms(300, 0);
   find_links();
   BotJumpSelectRoute(bot, 3);

   bot.pEdict->v.origin.z = -864;
   ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
   ASSERT_INT(bot.jump_state, JUMP_NONE);

   PASS();
   return 0;
}

int main(void)
{
   int fail = 0;

   printf("=== bot_jump.cpp tests ===\n");

   fail |= test_flight_time();
   fail |= test_flight_is_clear();

   fail |= test_links_over_gap();
   fail |= test_links_rejected();
   fail |= test_links_waypoint_types();
   fail |= test_links_hazards();
   fail |= test_links_wait_for_matrix();
   fail |= test_links_gravity_change();
   fail |= test_links_keep_best();

   fail |= test_route_uses_link();
   fail |= test_route_goes_to_link();
   fail |= test_route_without_link();
   fail |= test_route_skill();

   fail |= test_jump_lands();
   fail |= test_jump_long_run_up();
   fail |= test_jump_blocked();
   fail |= test_jump_too_far();
   fail |= test_jump_interrupted();
   fail |= test_jump_missed();
   fail |= test_jump_fell_before();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail;
}
