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
// Gauss like in multiplayer game
// ============================================================

#define GAUSS_AMMO_INDEX 3

static float gauss_start = 0;    // time when charging was started
static int gauss_ammo = 0;       // in game, bot gets it one frame later
static float gauss_released_charge = 0;

void FakeClientCommand(edict_t *pBot, const char *arg1, const char *, const char *)
{
   if (pBot == bots[0].pEdict && strcmp(arg1, "weapon_gauss") == 0)
      bots[0].current_weapon.iId = VALVE_WEAPON_GAUSS;
}

static void give_gauss(bot_t &bot)
{
   bot.pEdict->v.weapons |= 1 << VALVE_WEAPON_GAUSS;
   bot.m_rgAmmo[GAUSS_AMMO_INDEX] = gauss_ammo = 50;
}

static void run_gauss(bot_t &bot)
{
   edict_t *e = bot.pEdict;

   bot.m_rgAmmo[GAUSS_AMMO_INDEX] = gauss_ammo;

   if (bot.current_weapon.iId != VALVE_WEAPON_GAUSS)
      return;

   if (e->v.button & IN_ATTACK2)
   {
      if (gauss_start <= 0)
      {
         gauss_start = gpGlobals->time;
         gauss_ammo--;
      }
   }
   else if (gauss_start > 0)
   {
      gauss_released_charge = gpGlobals->time - gauss_start;
      gauss_start = 0;
      e->v.velocity = e->v.velocity - UTIL_AnglesToForward(e->v.v_angle) * (1000.0f * MIN(gauss_released_charge, 1.5f) / 1.5f);
      if (e->v.velocity.z > 0)
         bot.b_on_ground = FALSE;
   }
}

// ============================================================
// Two platforms with a deep gap between them. Waypoints 0 and 1 are on both sides, 2 is the goal
// behind waypoint 1 and 3 is behind waypoint 0.
// ============================================================

static qboolean mine_near = FALSE;
static Vector v_mine_place;
qboolean BotIsNearTeamTripmine(bot_t &pBot, const Vector &v_place, float margin, float min_age)
{
   (void)pBot; (void)margin; (void)min_age;
   return mine_near && (v_place - v_mine_place).Length() < 200.0f;
}

static bot_t &setup_platforms(float gap, float height)
{
   mock_reset();
   box_world_reset();
   JumpLinksReset();
   matrix_ready = TRUE;
   mine_near = FALSE;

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
   memset(&bot, 0, sizeof(bot));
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

   weapon_defs[VALVE_WEAPON_GAUSS].iAmmo1 = GAUSS_AMMO_INDEX;
   submod_id = SUBMOD_HLDM;
   InitWeaponSelect(submod_id);
   gauss_start = gauss_released_charge = 0;
   gauss_ammo = 0;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].can_taujump = TRUE;
      skill_settings[i].route_taujump_frequency = 100;
      skill_settings[i].attack_taujump_frequency = 100;
      skill_settings[i].flee_taujump_frequency = 100;
      skill_settings[i].attack_taujump_distance = 1000;
      skill_settings[i].flee_taujump_distance = 400;
      skill_settings[i].flee_taujump_health = 20;
      skill_settings[i].can_longjump = TRUE;
      skill_settings[i].route_longjump_frequency = 100;
      skill_settings[i].route_drop_frequency = 100;
      skill_settings[i].route_jump_frequency = 100;
   }

   return bot;
}

static void find_links(void)
{
   for (int i = 0; i < 100; i++)
      JumpLinksThink(UTIL_GetSecs() + 10);
}

static const jump_link_t *find_link(int src, int dst, int type = JUMP_LINK_LONGJUMP)
{
   for (int i = 0; i < jump_tables[type].count; i++)
      if (jump_tables[type].links[i].src == src && jump_tables[type].links[i].dst == dst)
         return &jump_tables[type].links[i];
   return NULL;
}

static qboolean has_link(int src, int dst, int type = JUMP_LINK_LONGJUMP)
{
   return find_link(src, dst, type) != NULL;
}

// Turn towards ideal angles and move like player on the ground or in the air. Returns TRUE after landing.
static qboolean run_jump(bot_t &bot, float seconds)
{
   edict_t *e = bot.pEdict;
   const float dt = 0.03f;

   for (float t = 0; t < seconds; t += dt)
   {
      bot.b_longjump_do_jump = FALSE;
      e->v.button = 0;

      if (!BotFollowJumpLink(bot, FALSE))
         return bot.f_jump_retry_time <= gpGlobals->time;

      if (bot.b_longjump_do_jump)
      {
         e->v.velocity = UTIL_AnglesToForward(e->v.v_angle) * LONGJUMP_SPEED;
         e->v.velocity.z = LONGJUMP_UP_SPEED;
         bot.b_on_ground = FALSE;
      }
      else if (bot.b_on_ground)
      {
         if (bot.jump_state == JUMP_RUN_UP || bot.jump_state == JUMP_RUN)
            e->v.velocity = bot.v_jump_move;
         if (e->v.button & IN_JUMP)
         {
            e->v.velocity.z = JUMP_UP_SPEED;
            bot.b_on_ground = FALSE;
         }
      }

      e->v.v_angle.x += (e->v.idealpitch - e->v.v_angle.x) * 0.5f;
      e->v.v_angle.y += UTIL_WrapAngle(e->v.ideal_yaw - e->v.v_angle.y) * 0.5f;

      run_gauss(bot);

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

      // over the edge
      box_world_trace(e->v.origin, e->v.origin - Vector(0, 0, 2), 1, human_hull, e, &tr);
      if (bot.b_on_ground && tr.flFraction >= 1.0f)
      {
         bot.b_on_ground = FALSE;
         e->v.velocity.z = 0;
      }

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
   const jump_link_t &link = jump_tables[JUMP_LINK_LONGJUMP].links[0];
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
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   setup_platforms(300, 70);  // too high in one direction
   find_links();
   ASSERT_FALSE(has_link(0, 1));

   setup_platforms(300, 0);  // walking is as short
   set_route(0, 1, 350);
   set_route(0, 2, 750);
   set_route(1, 3, 750);
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   setup_platforms(300, 0);  // no way back
   dist[1][0] = WAYPOINT_UNREACHABLE;
   find_links();
   ASSERT_FALSE(has_link(0, 1));

   setup_platforms(300, 0);  // wall between
   add_box(100, -300, -500, 200, 300, 500);
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   setup_platforms(300, 0);  // pillar beside the flight path
   add_box(100, 20, -500, 200, 300, 500);
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   setup_platforms(-10, 0);  // no gap
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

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
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   setup_platforms(300, 0);
   edict_t *hurt = mock_alloc_edict();
   mock_set_classname(hurt, "trigger_hurt");
   hurt->v.solid = SOLID_TRIGGER;
   hurt->v.absmin = Vector(100, -300, 0);
   hurt->v.absmax = Vector(200, 300, 200);
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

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

   TEST("JumpFlightIsClear: knows hazards of new map before link search");
   setup_platforms(300, 0);
   const Vector v_start(-20, 0, 37), v_velocity(LONGJUMP_SPEED, 0, LONGJUMP_UP_SPEED);
   ASSERT_TRUE(JumpFlightIsClear(v_start, v_velocity, 0.7f, ignore_monsters, NULL));
   hurt = mock_alloc_edict();
   mock_set_classname(hurt, "trigger_hurt");
   hurt->v.solid = SOLID_TRIGGER;
   hurt->v.absmin = Vector(100, -300, 0);
   hurt->v.absmax = Vector(200, 300, 200);
   JumpLinksReset();
   ASSERT_FALSE(JumpFlightIsClear(v_start, v_velocity, 0.7f, ignore_monsters, NULL));
   hurt->v.solid = SOLID_NOT;
   JumpLinksReset();
   ASSERT_TRUE(JumpFlightIsClear(v_start, v_velocity, 0.7f, ignore_monsters, NULL));

   PASS();
   return 0;
}

// ============================================================
// Ledge: upper floor on the left with waypoints 3 and 0, lower floor on the right with 1 and 2.
// ============================================================

enum { BOX_UPPER, BOX_LOWER, BOX_OTHER };

static bot_t &setup_ledge(float height)
{
   bot_t &bot = setup_platforms(300, 0);

   num_boxes = 0;
   add_box(-700, -300, -64, 0, 300, height);
   add_box(0, -300, -64, 900, 300, 0);

   waypoints[0].origin = Vector(-150, 0, height + 36);
   waypoints[1].origin = Vector(200, 0, 36);
   waypoints[2].origin = Vector(600, 0, 36);
   waypoints[3].origin = Vector(-500, 0, height + 36);
   set_route(1, 2, 350);  // shorter than falling farther
   bot.pEdict->v.origin = waypoints[0].origin;
   bot.b_longjump = FALSE;

   return bot;
}

static qboolean has_drop(void)
{
   find_links();
   return has_link(0, 1, JUMP_LINK_DROP);
}

static edict_t *add_brush_entity(const char *name, const Vector &mins, const Vector &maxs)
{
   edict_t *e = mock_alloc_edict();

   mock_set_classname(e, name);
   e->v.solid = strncmp(name, "trigger", 7) == 0 ? SOLID_TRIGGER : strcmp(name, "func_ladder") == 0 ? SOLID_NOT : SOLID_BSP;
   e->v.absmin = mins;
   e->v.absmax = maxs;

   if (e->v.solid == SOLID_BSP)
   {
      box_edicts[num_boxes] = e;
      add_box(mins.x, mins.y, mins.z, maxs.x, maxs.y, maxs.z);
   }

   return e;
}

static int test_drop_links(void)
{
   TEST("JumpLinksThink: drop link down a ledge, not up");
   setup_ledge(160);
   ASSERT_TRUE(has_drop());
   ASSERT_FALSE(has_link(1, 0, JUMP_LINK_DROP));
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   const jump_link_t &link = *find_link(0, 1, JUMP_LINK_DROP);
   ASSERT_FLOAT(link.f_run, 48);
   ASSERT_TRUE(link.v_launch.x > -40 && link.v_launch.x < 0);
   ASSERT_FLOAT_NEAR(link.v_launch.z, 196, 0.5f);
   ASSERT_FLOAT_NEAR(link.v_land.z, 36, 0.5f);
   ASSERT_FLOAT_NEAR(link.v_land.x, 16 + 320 * sqrtf(2 * 160 / 800.0f), 20);
   PASS();

   TEST("JumpLinksThink: no drop when it saves little or has no way back");
   setup_ledge(160);
   dist[0][1] = 350 + 50 + 160;
   dist[0][2] = 900;
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   dist[1][0] = WAYPOINT_UNREACHABLE;
   ASSERT_FALSE(has_drop());
   PASS();

   TEST("JumpFindDrop: waypoints closer than 200 units");
   setup_ledge(100);
   waypoints[0].origin.x = -60;
   waypoints[1].origin.x = 50;
   ASSERT_TRUE(has_drop());
   setup_ledge(100);
   waypoints[0].origin.x = -10;
   waypoints[1].origin.x = 20;
   ASSERT_FALSE(has_drop());
   PASS();

   TEST("JumpFindDrop: needs room to stop before the edge");
   setup_ledge(160);
   waypoints[0].origin.x = -10;
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   waypoints[0].origin.x = -40;
   ASSERT_TRUE(has_drop());
   ASSERT_TRUE(find_link(0, 1, JUMP_LINK_DROP)->f_run < 48);
   PASS();

   return 0;
}

static int test_drop_height(void)
{
   TEST("JumpFindDrop: no link when the fall would hurt");
   static const struct { float height, gravity; qboolean expect; } falls[] = {
      { 190, 800, TRUE }, { 200, 800, FALSE }, { 300, 800, FALSE }, { 380, 400, TRUE }, { 400, 400, FALSE } };

   for (unsigned int i = 0; i < ARRAYSIZE(falls); i++)
   {
      setup_ledge(falls[i].height);
      mock_cvar_sv_gravity_val = falls[i].gravity;
      ASSERT_INT(has_drop(), falls[i].expect);
   }
   PASS();

   TEST("JumpFindDrop: step down before the edge counts as height");
   setup_ledge(190);
   boxes[BOX_UPPER].maxs[0] = -20;
   add_box(-20, -300, -64, 0, 300, 174);
   ASSERT_TRUE(has_drop());
   setup_ledge(200);
   boxes[BOX_UPPER].maxs[0] = -20;
   add_box(-20, -300, -64, 0, 300, 184);
   ASSERT_FALSE(has_drop());
   PASS();

   TEST("JumpLinksThink: searches again when sv_maxspeed changes");
   setup_ledge(160);
   boxes[BOX_LOWER].maxs[0] = 220;  // fast bot falls over the lower floor
   waypoints[1].origin.x = 150;
   mock_cvar_sv_maxspeed_val = 640;
   ASSERT_FALSE(has_drop());
   mock_cvar_sv_maxspeed_val = 320;
   ASSERT_TRUE(has_drop());
   PASS();

   return 0;
}

static int test_drop_way_to_edge(void)
{
   TEST("JumpFindDrop: railing before the edge");
   setup_ledge(160);
   add_box(-8, -300, 160, 0, 300, 190);
   ASSERT_FALSE(has_drop());
   setup_ledge(160);  // only beside the line
   add_box(-8, 18, 160, 0, 300, 190);
   ASSERT_FALSE(has_drop());
   setup_ledge(160);  // farther away
   add_box(-8, 40, 160, 0, 300, 190);
   ASSERT_TRUE(has_drop());
   setup_ledge(160);  // on the lower floor
   add_box(4, -300, 0, 12, 300, 190);
   ASSERT_FALSE(has_drop());
   PASS();

   TEST("JumpFindDrop: stairs down to the edge");
   setup_ledge(160);
   for (int i = 1; i <= 5; i++)
      add_box(-700, -300, 160, -50 - i * 30, 300, 160 + i * 16);
   waypoints[0].origin = Vector(-250, 0, 160 + 80 + 36);
   ASSERT_TRUE(has_drop());
   ASSERT_FLOAT_NEAR(find_link(0, 1, JUMP_LINK_DROP)->v_launch.z, 196, 0.5f);
   PASS();

   TEST("JumpFindDrop: edge not square to the line");
   setup_ledge(160);
   boxes[BOX_UPPER].maxs[0] = -64;
   for (int i = 0; i < 16; i++)
      add_box(-64, -64 + i * 8, -64, -64 + i * 8, -56 + i * 8, 160);
   ASSERT_TRUE(has_drop());
   PASS();

   TEST("JumpFindDrop: hazard between walking place and edge");
   static const char *names[] = { "trigger_hurt", "func_ladder", "func_breakable" };
   for (unsigned int i = 0; i < ARRAYSIZE(names); i++)
   {
      setup_ledge(160);
      ASSERT_TRUE(has_drop());
      JumpLinksReset();
      add_brush_entity(names[i], Vector(10, -300, 100), Vector(18, 300, 160));
      ASSERT_FALSE(has_drop());
   }
   PASS();

   TEST("JumpFindDrop: hole beside the way to the edge");
   setup_ledge(160);
   boxes[BOX_UPPER].maxs[1] = -14;  // only the edge of player is on it
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   boxes[BOX_UPPER].maxs[1] = 24;
   ASSERT_TRUE(has_drop());
   PASS();

   TEST("JumpFindDrop: narrow hole on the way");
   for (int i = 0; i < 48; i++)
   {
      const float width = (i & 1) ? 40 : 34, start = (i & 2 ? 100 : -140) + i / 4 * 2;

      setup_ledge(160);
      num_boxes = 0;
      if (i & 2)
      {
         add_box(-700, -300, -64, 0, 300, 160);
         add_box(0, -300, -64, start, 300, 0);
         add_box(start + width, -300, -64, 900, 300, 0);
         waypoints[1].origin = Vector(300, 0, 36);
      }
      else
      {
         add_box(-700, -300, -64, start, 300, 160);
         add_box(start + width, -300, -64, 0, 300, 160);
         add_box(0, -300, -64, 900, 300, 0);
         waypoints[0].origin.x = -250;
      }
      add_box(-2000, -2000, -1000, 4000, 2000, -900);
      ASSERT_FALSE(has_drop());
   }
   PASS();

   TEST("JumpFindDrop: floor under the wall is not followed for ever");
   setup_ledge(160);
   boxes[BOX_UPPER].maxs[0] = 900;
   ASSERT_FALSE(has_drop());
   PASS();

   return 0;
}

static int test_drop_landing(void)
{
   TEST("JumpFindDrop: slow fall has to land safely too");
   setup_ledge(160);  // hole at the wall
   boxes[BOX_LOWER].mins[0] = 100;
   ASSERT_FALSE(has_drop());
   setup_ledge(160);  // shelf at the wall
   add_box(0, -300, 0, 40, 300, 60);
   ASSERT_FALSE(has_drop());
   setup_ledge(160);  // table that middle speeds hit
   add_box(80, -300, 0, 100, 300, 70);
   ASSERT_FALSE(has_drop());
   setup_ledge(160);  // table beside the line
   add_box(0, 20, 0, 200, 300, 70);
   ASSERT_FALSE(has_drop());
   PASS();

   TEST("JumpFindDrop: floor from landing place to waypoint");
   setup_ledge(160);  // pit after landing
   boxes[BOX_LOWER].maxs[0] = 260;
   add_box(400, -300, -64, 900, 300, 0);
   waypoints[1].origin.x = 500;
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   waypoints[1].origin.x = 500;
   ASSERT_TRUE(has_drop());
   setup_ledge(160);  // waypoint on higher floor
   add_box(300, -300, 0, 900, 300, 60);
   waypoints[1].origin = Vector(500, 0, 96);
   ASSERT_FALSE(has_drop());
   setup_ledge(160);  // waypoint nearer than the slowest fall
   waypoints[0].origin.x = -60;
   waypoints[1].origin.x = 17;
   ASSERT_TRUE(has_drop());
   setup_ledge(160);  // wall right after the waypoint
   add_box(100, -300, 0, 110, 300, 40);
   waypoints[1].origin.x = 60;
   ASSERT_FALSE(has_drop());
   PASS();

   TEST("JumpFindDrop: bot has to get through also beside the line");
   setup_ledge(160);  // narrow doorway before the waypoint
   waypoints[1].origin.x = 400;
   add_box(300, 17, 0, 310, 300, 200);
   add_box(300, -300, 0, 310, -17, 200);
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   waypoints[1].origin.x = 400;
   add_box(300, 40, 0, 310, 300, 200);
   add_box(300, -300, 0, 310, -40, 200);
   ASSERT_TRUE(has_drop());
   PASS();

   TEST("JumpFindDrop: no drop to water, trigger_hurt or lift");
   setup_ledge(160);
   mock_point_contents_fn = water_on_right;
   waypoints[1].origin.x = 100;
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   add_brush_entity("trigger_hurt", Vector(200, -300, 0), Vector(230, 300, 20));
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   boxes[BOX_LOWER].mins[0] = 100;
   add_brush_entity("func_plat", Vector(0, -300, -64), Vector(100, 300, 0));
   ASSERT_FALSE(has_drop());
   PASS();

   TEST("JumpFindDrop: no drop through a ladder");
   setup_ledge(160);
   mock_alloc_ladder(Vector(0, -16, 0), Vector(4, 16, 160));
   ASSERT_FALSE(has_drop());
   setup_ledge(160);
   mock_alloc_ladder(Vector(0, 64, 0), Vector(4, 96, 160));
   ASSERT_TRUE(has_drop());
   PASS();

   TEST("JumpFindDrop: low ceiling over the edge");
   setup_ledge(160);
   add_box(-700, -300, 160 + 72 + 20, 900, 300, 300);
   ASSERT_TRUE(has_drop());
   PASS();

   return 0;
}

static int console_lines = 0;
static void count_console_lines(const char *) { console_lines++; }

static int test_links_ladders(void)
{
   TEST("JumpLinksThink: no jump through a ladder");
   setup_platforms(300, 0);
   mock_alloc_ladder(Vector(140, -50, 0), Vector(150, 50, 200));
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   setup_platforms(300, 0);
   mock_alloc_ladder(Vector(140, 64, 0), Vector(150, 100, 200));
   find_links();
   ASSERT_TRUE(has_link(0, 1));
   PASS();

   TEST("JumpFindHazards: too many hazards are reported");
   setup_platforms(300, 0);
   for (int i = 0; i < MAX_JUMP_HAZARDS - 2; i++)
      mock_alloc_ladder(Vector(140, 64, 0), Vector(150, 100, 200));
   g_engfuncs.pfnServerPrint = count_console_lines;
   console_lines = 0;
   JumpFindHazards();
   ASSERT_INT(num_jump_hazards, MAX_JUMP_HAZARDS - 2);
   ASSERT_INT(console_lines, 0);

   // the first one is found again and again
   g_engfuncs.pfnFindEntityByString = [](edict_t *, const char *, const char *name) {
      return strcmp(name, "func_ladder") == 0 ? &mock_edicts[2] : (edict_t *)NULL;
   };
   JumpFindHazards();
   ASSERT_INT(num_jump_hazards, MAX_JUMP_HAZARDS);
   ASSERT_INT(console_lines, 1);

   PASS();
   return 0;
}

static int test_links_moving_floor(void)
{
   TEST("JumpLinksThink: no jump from or to a floor that can move");
   static const struct { const char *name; qboolean is_floor; } floors[] = {
      { "func_wall", TRUE }, { "func_plat", FALSE }, { "func_door", FALSE }, { "func_breakable", FALSE } };

   for (unsigned int i = 0; i < ARRAYSIZE(floors); i++)
   {
      setup_platforms(300, 0);
      box_edicts[1] = mock_alloc_edict();
      mock_set_classname(box_edicts[1], floors[i].name);
      find_links();
      ASSERT_INT(has_link(0, 1), floors[i].is_floor);
      ASSERT_INT(has_link(1, 0), floors[i].is_floor);
   }

   // bot can walk over it, so there is no gap to jump over
   setup_platforms(300, 0);
   box_edicts[num_boxes] = mock_alloc_edict();
   mock_set_classname(box_edicts[num_boxes], "func_breakable");
   add_box(0, -300, -64, 300, 300, 0);
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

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

   // nothing is done when there is no time left
   matrix_ready = TRUE;
   ASSERT_FALSE(JumpLinksThink(0));
   ASSERT_INT(jump_link_next_src, 0);
   ASSERT_INT(jump_link_next_dst, 0);

   ASSERT_TRUE(JumpLinksThink(UTIL_GetSecs() + 60));
   ASSERT_INT(jump_search_state, SEARCH_DONE);

   int count = jump_tables[JUMP_LINK_LONGJUMP].count;
   JumpLinksThink(0);
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, count);

   JumpLinksReset();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   num_waypoints = 0;
   ASSERT_TRUE(JumpLinksThink(0));

   PASS();
   return 0;
}

static int test_links_slow_steps(void)
{
   TEST("JumpSearchNext: tells which pairs needed slow checks");
   setup_platforms(300, 0);
   jump_link_next_src = 0;

   ASSERT_FALSE(JumpSearchNext());  // to itself
   ASSERT_TRUE(JumpSearchNext());   // over the gap
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 1);

   // place without floor is also a slow one
   setup_platforms(300, 0);
   waypoints[1].origin.z += 75;
   ASSERT_TRUE(JumpFindLinkBetween(0, 1));
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

   PASS();
   return 0;
}

static int test_links_gravity_change(void)
{
   TEST("JumpLinksThink: searches again when gravity changes");
   setup_platforms(500, 0);
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, 0);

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
   link.type = JUMP_LINK_LONGJUMP;
   link.v_launch = link.v_land = Vector(0, 0, 0);
   link.src = 0;
   link.f_charge = 0;

   for (int i = 1; i <= MAX_JUMPS_PER_WAYPOINT + 2; i++)
   {
      link.dst = i;
      waypoints[i].origin = waypoints[1].origin;
      dist[0][i] = 1000 + 100 * i;
      JumpAddLink(link);
   }

   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, MAX_JUMPS_PER_WAYPOINT);
   ASSERT_FALSE(has_link(0, 1));
   ASSERT_FALSE(has_link(0, 2));
   ASSERT_TRUE(has_link(0, MAX_JUMPS_PER_WAYPOINT + 2));

   link.dst = 1;
   JumpAddLink(link);
   ASSERT_FALSE(has_link(0, 1));
   PASS();

   TEST("JumpAddLink: limits are for each type");
   link.type = JUMP_LINK_GAUSS;
   JumpAddLink(link);
   ASSERT_TRUE(has_link(0, 1, JUMP_LINK_GAUSS));
   ASSERT_INT(jump_tables[JUMP_LINK_LONGJUMP].count, MAX_JUMPS_PER_WAYPOINT);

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

static int test_route_mine_at_launch(void)
{
   TEST("BotJumpSelectRoute: no jump next to tripmine of own team");
   bot_t &bot = setup_platforms(300, 0);
   find_links();
   mine_near = TRUE;

   v_mine_place = waypoints[0].origin;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   v_mine_place = waypoints[1].origin;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   v_mine_place = Vector(0, 2000, 0);
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);

   PASS();
   return 0;
}

static int test_jump_waypoint_changed(void)
{
   TEST("BotFollowJumpLink: continues from landing place after losing enemy");
   for (int state = JUMP_RUN_UP; state <= JUMP_FLYING; state++)
   {
      bot_t &bot = setup_platforms(250, 0);
      find_links();
      bot.curr_waypoint_index = BotJumpSelectRoute(bot, 3);
      ASSERT_INT(bot.curr_waypoint_index, 1);
      for (int i = 0; i < 100 && bot.jump_state != state; i++)
         run_jump(bot, 0.02f);
      ASSERT_INT(bot.jump_state, state);
      bot.curr_waypoint_index = 0;
      ASSERT_TRUE(run_jump(bot, 6));
      ASSERT_TRUE(bot.pEdict->v.origin.x > 250);
      ASSERT_INT(bot.curr_waypoint_index, 1);
   }
   PASS();
   return 0;
}

static int test_jump_stuck_in_air(void)
{
   TEST("BotFollowJumpLink: gives up when jump never ends");
   bot_t &bot = setup_platforms(250, 0);
   find_links();
   bot.curr_waypoint_index = BotJumpSelectRoute(bot, 3);
   bot.jump_state = JUMP_FLYING;
   bot.b_on_ground = FALSE;
   bot.f_jump_state_time = gpGlobals->time;

   // slow fall in low gravity is not cut
   bot.f_longjump_time = gpGlobals->time + 8.0f;
   gpGlobals->time += 8.5f;
   ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
   ASSERT_INT(bot.jump_state, JUMP_FLYING);
   gpGlobals->time += 1.0f;
   ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_TRUE(bot.f_jump_retry_time > gpGlobals->time);
   ASSERT_INT(bot.stats.jumps, 0);
   ASSERT_INT(bot.stats.jumps_failed, 1);
   ASSERT_INT(bot.stats.combat_jumps, 0);

   // planned time can be much shorter than the flight, also in combat
   for (int i = 0; i < 2; i++)
   {
      bot.jump_link.src = i ? JUMP_ATTACK : 0;
      bot.curr_waypoint_index = 1;
      bot.jump_state = JUMP_FLYING;
      bot.f_jump_state_time = gpGlobals->time;
      bot.f_longjump_time = gpGlobals->time + 1.0f;
      gpGlobals->time += JUMP_MAX_FLIGHT_TIME + 0.5f;
      BotFollowJumpLink(bot, FALSE);
      ASSERT_INT(bot.jump_state, JUMP_FLYING);
      gpGlobals->time += 1.0f;
      BotFollowJumpLink(bot, FALSE);
      ASSERT_INT(bot.jump_state, JUMP_NONE);
      ASSERT_INT(bot.curr_waypoint_index, -1);
   }

   PASS();
   return 0;
}

// ============================================================
// Walking off a ledge
// ============================================================

static int trace_lines = 0;
static char last_trace[256];

static void catch_trace(ALERT_TYPE, char *fmt, ...)
{
   va_list args;

   va_start(args, fmt);
   vsnprintf(last_trace, sizeof(last_trace), fmt, args);
   va_end(args);
   trace_lines++;
}

static bot_t &start_drop(float height)
{
   bot_t &bot = setup_ledge(height);

   find_links();
   bot.curr_waypoint_index = BotJumpSelectRoute(bot, 3);

   return bot;
}

// Run until bot is in given state.
static qboolean run_drop_to(bot_t &bot, int state)
{
   for (int i = 0; i < 200 && bot.jump_state != state; i++)
      run_jump(bot, 0.02f);

   return bot.jump_state == state;
}

static int test_drop_route(void)
{
   TEST("BotJumpSelectRoute: drop needs no module or weapon");
   bot_t &bot = start_drop(160);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
   ASSERT_INT(bot.jump_link.type, JUMP_LINK_DROP);
   PASS();

   TEST("BotJumpSelectRoute: drop can be switched off");
   setup_ledge(160);
   find_links();
   skill_settings[0].route_drop_frequency = 0;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   PASS();

   TEST("BotJumpSelectRoute: no drop at tripmine");
   setup_ledge(160);
   find_links();
   mine_near = TRUE;
   v_mine_place = waypoints[0].origin;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   v_mine_place = jump_tables[JUMP_LINK_DROP].links[0].v_land + Vector(190, 0, 0);
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   PASS();

   return 0;
}

static int test_drop_lands(void)
{
   TEST("BotFollowJumpLink: walks off the ledge");
   static const struct { float x, y, height; } starts[] = {
      { -150, 0, 160 }, { -200, 60, 160 }, { -120, -70, 160 }, { -60, 0, 160 }, { -70, 30, 160 }, { -150, 0, 40 }, { -150, 0, 194 } };

   for (unsigned int i = 0; i < ARRAYSIZE(starts); i++)
   {
      bot_t &bot = setup_ledge(starts[i].height);
      find_links();
      bot.pEdict->v.origin.x = starts[i].x;
      bot.pEdict->v.origin.y = starts[i].y;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_TRUE(run_jump(bot, 6));
      ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, 36, 1);
      ASSERT_INT(bot.curr_waypoint_index, 1);
      ASSERT_INT(bot.stats.drops, 1);
      ASSERT_INT(bot.stats.drops_failed + bot.stats.jumps + bot.stats.jumps_failed, 0);
   }
   PASS();

   TEST("BotFollowJumpLink: does not stop when already on the line");
   {
      bot_t &bot = start_drop(160);
      BotFollowJumpLink(bot, FALSE);
      ASSERT_INT(bot.jump_state, JUMP_RUN);
      ASSERT_FLOAT_NEAR(bot.v_jump_move.x, 320, 0.1f);
   }
   PASS();

   TEST("BotFollowJumpLink: slow drop lands short and is good");
   {
      bot_t &bot = start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_FLYING));
      bot.pEdict->v.velocity.x = 10;
      ASSERT_TRUE(run_jump(bot, 3));
      ASSERT_TRUE(bot.pEdict->v.origin.x < 60);
      ASSERT_INT(bot.stats.drops, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: slows down in the air above the waypoint");
   {
      bot_t &bot = start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_FLYING));
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_FLOAT_NEAR(bot.v_jump_move.x, 320, 1);
      bot.pEdict->v.origin.x = waypoints[1].origin.x + 10;
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_FLOAT_NEAR(bot.v_jump_move.x, -50, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: does not run when moving sideways");
   {
      bot_t &bot = start_drop(160);
      bot.pEdict->v.velocity = Vector(0, 39, 0);
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_RUN);
      ASSERT_TRUE(bot.v_jump_move.y < -30);

      start_drop(160);
      bot.pEdict->v.origin.y = 8;
      bot.pEdict->v.velocity = Vector(0, 39, 0);
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
   }
   PASS();

   TEST("BotFollowJumpLink: no ducking in the air");
   {
      bot_t &bot = start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_FLYING));
      bot.f_duck_time = bot.f_random_jump_duck_time = gpGlobals->time + 1;
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_FLOAT(bot.f_duck_time, 0);
      ASSERT_FLOAT(bot.f_random_jump_duck_time, 0);
   }
   PASS();

   TEST("BotFollowJumpLink: hurt is traced after landing");
   {
      const int old_level = bot_trace_level;
      bot_t &bot = start_drop(160);
      bot_trace_level = BOT_TRACE_LOG;
      g_engfuncs.pfnAlertMessage = catch_trace;
      bot.pEdict->v.health = 100;
      ASSERT_TRUE(run_drop_to(bot, JUMP_FLYING));
      bot.pEdict->v.health = 90;
      ASSERT_TRUE(run_jump(bot, 3));
      ASSERT_PTR_NOT_NULL(strstr(last_trace, "drop: landed 0 -> 1 hurt=10"));
      bot_trace_level = old_level;
   }
   PASS();

   return 0;
}

static int test_drop_interrupted(void)
{
   TEST("BotFollowJumpLink: enemy stops drop only far from the edge");
   {
      bot_t &bot = start_drop(160);
      BotFollowJumpLink(bot, FALSE);
      ASSERT_INT(bot.jump_state, JUMP_RUN);
      ASSERT_FALSE(BotFollowJumpLink(bot, TRUE));
      ASSERT_INT(bot.stats.drops_failed, 0);
      ASSERT_INT(bot.curr_waypoint_index, -1);

      start_drop(160);
      ASSERT_FALSE(BotFollowJumpLink(bot, TRUE));

      start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_RUN));
      bot.pEdict->v.origin.x = bot.jump_link.v_launch.x - 20;
      bot.pEdict->v.ideal_yaw = 123;
      ASSERT_TRUE(BotFollowJumpLink(bot, TRUE));
      ASSERT_INT(bot.jump_state, JUMP_RUN);
      ASSERT_FLOAT(bot.pEdict->v.ideal_yaw, 123);
      ASSERT_TRUE(bot.v_jump_move.x > 300);
   }
   PASS();

   TEST("BotFollowJumpLink: grenade, water, ladder and mine stop the run");
   for (int i = 0; i < 4; i++)
   {
      bot_t &bot = start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_RUN));
      bot.f_grenade_found_time = (i == 0) ? gpGlobals->time : 0;
      bot.b_in_water = i == 1;
      bot.b_on_ladder = i == 2;
      mine_near = i == 3;
      v_mine_place = bot.pEdict->v.origin;
      ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.stats.drops_failed, i == 1 || i == 2);
      ASSERT_INT(find_link(0, 1, JUMP_LINK_DROP)->fails, i == 1 || i == 2);
      ASSERT_TRUE(bot.f_jump_retry_time > gpGlobals->time);
   }
   PASS();

   TEST("BotFollowJumpLink: water and ladder are failures of long jump link");
   for (int i = 0; i < 3; i++)
   {
      bot_t &bot = setup_platforms(300, 0);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      bot.f_grenade_found_time = (i == 0) ? gpGlobals->time : 0;
      bot.b_in_water = i == 1;
      bot.b_on_ladder = i == 2;
      ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_NONE);
      ASSERT_INT(find_link(0, 1)->fails, i != 0);
      ASSERT_INT(bot.stats.jumps_failed, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: does not wait at a mine for ever");
   {
      bot_t &bot = start_drop(160);
      const float start = gpGlobals->time;

      mine_near = TRUE;
      while (gpGlobals->time < start + 20.0f)
      {
         // only the bot is near, not the run
         bot.pEdict->v.origin = v_mine_place = Vector(-500, 0, 196);
         if (!BotFollowJumpLink(bot, FALSE))
            break;
         gpGlobals->time += bot.f_frame_time;
      }
      ASSERT_FLOAT_NEAR(gpGlobals->time, start + 4.0f + JUMP_MAX_DUCK_TIME, 0.2f);
   }
   PASS();

   TEST("BotFollowJumpLink: gives up when edge is not reached");
   {
      bot_t &bot = start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_RUN));
      add_box(-100, -300, 160, -90, 300, 260);  // like other player that stands there
      ASSERT_FALSE(run_jump(bot, 6));
      ASSERT_INT(bot.stats.drops_failed, 1);
      ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, 196, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: gives up beside the line or without edge");
   for (int i = 0; i < 2; i++)
   {
      bot_t &bot = start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_RUN));
      bot.pEdict->v.origin = bot.jump_link.v_launch + (i ? Vector(DROP_MAX_EDGE_DISTANCE + 1, 0, 0) : Vector(0, JUMP_MIN_MARGIN + 1, 0));
      ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.stats.drops_failed, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: falls off before launch place");
   {
      bot_t &bot = start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_RUN));
      bot.pEdict->v.origin = bot.jump_link.v_launch + Vector(-10, 0, -21);
      bot.b_on_ground = FALSE;
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_FLYING);

      // steps before the edge are not the drop
      start_drop(160);
      ASSERT_TRUE(run_drop_to(bot, JUMP_RUN));
      bot.pEdict->v.origin = bot.jump_link.v_launch + Vector(-10, 0, -16);
      bot.b_on_ground = FALSE;
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_RUN);

      // fell somewhere else
      start_drop(160);
      bot.pEdict->v.origin = Vector(-300, 0, 36);
      ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.stats.drops_failed, 1);
   }
   PASS();

   return 0;
}

// Bot starts and does not get to the edge.
static qboolean fail_drop(bot_t &bot)
{
   bot.curr_waypoint_index = 0;
   bot.f_jump_retry_time = 0;
   bot.pEdict->v.origin = waypoints[0].origin;
   if (BotJumpSelectRoute(bot, 3) != 1)
      return FALSE;

   gpGlobals->time += 5;
   BotFollowJumpLink(bot, FALSE);

   return bot.jump_state == JUMP_NONE;
}

static int test_failing_link(void)
{
   TEST("BotJumpSelectRoute: link is avoided after failures in a row");
   bot_t &bot = setup_ledge(160);
   waypoints[2].origin.x = 800;  // too far for other link
   find_links();
   for (int i = 0; i < JUMP_MAX_FAILS; i++)
      ASSERT_TRUE(fail_drop(bot));
   ASSERT_FALSE(fail_drop(bot));
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   gpGlobals->time += JUMP_AVOID_TIME;
   for (int i = 0; i < JUMP_MAX_FAILS; i++)
      ASSERT_TRUE(fail_drop(bot));
   ASSERT_FALSE(fail_drop(bot));
   gpGlobals->time += JUMP_AVOID_TIME;
   ASSERT_FALSE(fail_drop(bot));
   gpGlobals->time += JUMP_AVOID_TIME;
   ASSERT_TRUE(fail_drop(bot));

   JumpLinksReset();
   find_links();
   ASSERT_TRUE(fail_drop(bot));
   PASS();

   TEST("BotJumpSelectRoute: landing clears failures");
   setup_ledge(160);
   find_links();
   for (int i = 0; i < 2; i++)
   {
      ASSERT_TRUE(fail_drop(bot));
      ASSERT_TRUE(fail_drop(bot));
      bot.curr_waypoint_index = 0;
      bot.f_jump_retry_time = 0;
      bot.pEdict->v.origin = waypoints[0].origin;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_TRUE(run_jump(bot, 6));
   }
   PASS();

   TEST("BotCountJumpResult: time of avoiding has limit and is cleared");
   for (int i = 0; i < 20 * JUMP_MAX_FAILS; i++)
      BotCountJumpResult(bot, FALSE);
   ASSERT_FLOAT(find_link(0, 1, JUMP_LINK_DROP)->f_avoid_time, JUMP_MAX_AVOID_TIME);
   ASSERT_FLOAT(find_link(0, 1, JUMP_LINK_DROP)->f_avoid_until, gpGlobals->time + JUMP_MAX_AVOID_TIME);
   BotCountJumpResult(bot, TRUE);
   ASSERT_FLOAT(find_link(0, 1, JUMP_LINK_DROP)->f_avoid_time, JUMP_AVOID_TIME);
   PASS();

   TEST("BotJumpSelectRoute: enemy is not a failure of the link");
   setup_ledge(160);
   find_links();
   for (int i = 0; i < 2 * JUMP_MAX_FAILS; i++)
   {
      bot.curr_waypoint_index = 0;
      bot.f_jump_retry_time = 0;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_FALSE(BotFollowJumpLink(bot, TRUE));
   }
   PASS();

   TEST("BotDieInJump: only deaths without killer are failures of the link");
   for (int i = 0; i < 2; i++)
   {
      setup_ledge(160);
      waypoints[2].origin.x = 800;  // too far for other link
      find_links();
      bot.killer_edict = i ? mock_alloc_edict() : NULL;
      for (int k = 0; k < JUMP_MAX_FAILS; k++)
      {
         bot.curr_waypoint_index = 0;
         ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
         BotDieInJump(bot);
         ASSERT_INT(bot.jump_state, JUMP_NONE);
      }
      BotDieInJump(bot);
      ASSERT_INT(bot.stats.drops_failed, i ? 0 : JUMP_MAX_FAILS);
      bot.curr_waypoint_index = 0;
      ASSERT_INT(BotJumpSelectRoute(bot, 3) == 1, i);
   }
   PASS();

   TEST("BotFollowJumpLink: stuck in the air is a failure of the link");
   setup_ledge(160);
   waypoints[2].origin.x = 800;
   find_links();
   for (int k = 0; k < JUMP_MAX_FAILS; k++)
   {
      bot.curr_waypoint_index = 0;
      bot.f_jump_retry_time = 0;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      bot.jump_state = JUMP_FLYING;
      bot.b_on_ground = FALSE;
      gpGlobals->time += JUMP_MAX_FLIGHT_TIME + 2;
      BotFollowJumpLink(bot, FALSE);
      ASSERT_INT(bot.jump_state, JUMP_NONE);
   }
   bot.curr_waypoint_index = 0;
   bot.f_jump_retry_time = 0;
   ASSERT_TRUE(BotJumpSelectRoute(bot, 3) != 1);
   PASS();

   TEST("BotFollowJumpLink: result of a link that is not there anymore");
   setup_ledge(160);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   JumpLinksReset();
   ASSERT_TRUE(run_jump(bot, 6));
   PASS();

   return 0;
}

// ============================================================
// Normal jump
// ============================================================

static bot_t &setup_runjump(float gap, float height)
{
   bot_t &bot = setup_platforms(gap, height);

   bot.b_longjump = FALSE;
   set_route(1, 2, 350);  // shorter than jumping farther

   return bot;
}

static qboolean has_runjump(void)
{
   find_links();
   return has_link(0, 1, JUMP_LINK_RUNJUMP);
}

static int test_runjump_links(void)
{
   TEST("JumpFindJump: normal jump over narrow gap");
   static const struct { float gap, height, gravity, maxspeed; qboolean expect; } gaps[] = {
      { 120, 0, 800, 320, TRUE }, { 200, 0, 800, 320, FALSE }, { 200, 0, 400, 320, TRUE }, { 150, 0, 800, 200, FALSE },
      { 80, 40, 800, 320, TRUE }, { 80, 50, 800, 320, FALSE }, { 200, -100, 800, 320, TRUE }, { 100, -170, 800, 320, FALSE } };

   for (unsigned int i = 0; i < ARRAYSIZE(gaps); i++)
   {
      setup_runjump(gaps[i].gap, gaps[i].height);
      mock_cvar_sv_gravity_val = gaps[i].gravity;
      mock_cvar_sv_maxspeed_val = gaps[i].maxspeed;
      ASSERT_INT(has_runjump(), gaps[i].expect);
   }

   setup_runjump(120, 0);
   ASSERT_TRUE(has_runjump());
   const jump_link_t &link = *find_link(0, 1, JUMP_LINK_RUNJUMP);
   ASSERT_FLOAT(link.f_run, RUNJUMP_RUN);
   ASSERT_TRUE(link.v_launch.x - link.f_run >= -101);
   ASSERT_TRUE(link.v_launch.x <= -JUMP_MIN_MARGIN + 16);
   ASSERT_TRUE(has_link(1, 0, JUMP_LINK_RUNJUMP));
   PASS();

   TEST("JumpFindJump: normal jump needs room for the run");
   setup_runjump(120, 0);
   waypoints[0].origin.x = -50;
   ASSERT_FALSE(has_runjump());
   PASS();

   TEST("JumpFindJump: normal jump needs level floor for the run");
   for (int i = 0; i < 2; i++)
   {
      const float height = i ? 16 : 4;
      setup_runjump(100, 0);
      add_box(-600, -300, 0, -80, 300, height);
      waypoints[0].origin = Vector(-150, 0, 36 + height);
      ASSERT_INT(has_runjump(), !i);
   }
   PASS();

   TEST("JumpFindJump: no normal jump on floor without a gap");
   setup_runjump(120, 0);
   num_boxes = 0;
   add_box(-600, -300, -64, 900, 300, 0);
   ASSERT_FALSE(has_runjump());
   PASS();

   TEST("JumpFindJump: normal jump over a gap little wider than bot");
   for (int i = 0; i < 40; i++)
   {
      const float gap = 34 + i % 10;

      setup_runjump(gap, 0);
      waypoints[0].origin.x = -150 - i / 10 * 5;
      if (has_runjump())
         for (int k = 0; k < jump_tables[JUMP_LINK_RUNJUMP].count; k++)
            ASSERT_TRUE(jump_tables[JUMP_LINK_RUNJUMP].links[k].src != 0 || jump_tables[JUMP_LINK_RUNJUMP].links[k].v_launch.x <= 16);
   }
   PASS();

   TEST("JumpFindJump: sill on the way of the run");
   setup_runjump(100, 0);
   waypoints[0].origin.x = -200;
   ASSERT_TRUE(has_runjump());
   add_box(-90, -300, 0, -82, 300, 8);
   JumpLinksReset();
   ASSERT_FALSE(has_runjump());
   PASS();

   TEST("JumpFindJump: waypoint at the far edge of the gap");
   setup_runjump(100, 0);
   waypoints[1].origin.x = 100 - 2;
   ASSERT_TRUE(has_runjump());
   waypoints[1].origin.x = 100 - 14;
   JumpLinksReset();
   ASSERT_FALSE(has_runjump());
   PASS();

   TEST("JumpFindJump: low ceiling stops normal jump");
   setup_runjump(120, 0);
   add_box(-600, -300, 90, 720, 300, 200);
   ASSERT_FALSE(has_runjump());
   PASS();

   TEST("JumpFindLinkBetween: drop is used instead of normal jump");
   setup_ledge(100);
   ASSERT_TRUE(has_drop());
   ASSERT_FALSE(has_link(0, 1, JUMP_LINK_RUNJUMP));
   PASS();

   return 0;
}

static int test_runjump_route(void)
{
   TEST("BotJumpSelectRoute: normal jump by setting, speed and frame rate");
   for (int i = 0; i < 5; i++)
   {
      bot_t &bot = setup_runjump(120, 0);
      find_links();
      if (i == 1)
         skill_settings[0].route_jump_frequency = 0;
      bot.f_max_speed = (i == 2) ? 270 : 320;
      bot.f_frame_time = (i == 3) ? 0.06f : (i == 4) ? 0.05f : 0.03f;

      const qboolean expect = i == 0 || i == 4;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), expect ? 1 : 3);
      ASSERT_INT(bot.jump_state, expect ? JUMP_RUN_UP : JUMP_NONE);
   }
   PASS();

   TEST("BotJumpSelectRoute: long jump is cheaper than normal jump");
   for (int i = 0; i < 2; i++)
   {
      bot_t &bot = setup_runjump(130, 0);
      waypoints[0].origin.x = -200;
      find_links();
      ASSERT_TRUE(has_link(0, 1, JUMP_LINK_RUNJUMP));
      ASSERT_TRUE(has_link(0, 1, JUMP_LINK_LONGJUMP));
      bot.b_longjump = i;
      bot.pEdict->v.origin = waypoints[0].origin;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_INT(bot.jump_link.type, i ? JUMP_LINK_LONGJUMP : JUMP_LINK_RUNJUMP);
   }
   PASS();

   return 0;
}

static int test_runjump_lands(void)
{
   TEST("BotFollowJumpLink: normal jump over the gap");
   static const struct { float x, y, gap, height; } starts[] = {
      { -150, 0, 120, 0 }, { -180, 60, 120, 0 }, { -100, -70, 120, 0 }, { -30, 10, 120, 0 }, { -150, 0, 150, 0 },
      { -150, 0, 80, 40 }, { -150, 20, 200, -100 }, { -150, 0, 60, 0 } };

   for (unsigned int i = 0; i < ARRAYSIZE(starts); i++)
   {
      bot_t &bot = setup_runjump(starts[i].gap, starts[i].height);
      find_links();
      bot.pEdict->v.origin.x = starts[i].x;
      bot.pEdict->v.origin.y = starts[i].y;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_INT(bot.jump_link.type, JUMP_LINK_RUNJUMP);
      ASSERT_TRUE(run_jump(bot, 6));
      ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, 36 + starts[i].height, 1);
      ASSERT_TRUE(bot.pEdict->v.origin.x > starts[i].gap - 16);
      ASSERT_INT(bot.stats.runjumps, 1);
      ASSERT_INT(bot.stats.runjumps_failed + bot.stats.jumps + bot.stats.drops, 0);
   }
   PASS();

   TEST("BotFollowJumpLink: wall right behind the landing place");
   {
      bot_t &bot = setup_runjump(120, 0);
      waypoints[1].origin.x = 170;
      add_box(188, -300, 0, 200, 300, 200);
      set_route(1, 2, 350);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_TRUE(run_jump(bot, 3));
      ASSERT_INT(bot.stats.runjumps, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: goes back when speed is not right at launch");
   {
      bot_t &bot = setup_runjump(120, 0);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_TRUE(run_drop_to(bot, JUMP_RUN));
      bot.pEdict->v.origin = bot.jump_link.v_launch + Vector(2, 0, 0);
      for (int i = 0; i < 3; i++)
      {
         // too slow, to wrong direction, in the air
         static const Vector v_velocity[] = { Vector(100, 0, 0), Vector(300, 60, 0), Vector(310, 0, 0) };
         bot.jump_state = JUMP_RUN;
         bot.pEdict->v.velocity = v_velocity[i];
         bot.b_on_ground = i != 2;
         ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
         ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
         ASSERT_FALSE(bot.pEdict->v.button & IN_JUMP);
         ASSERT_TRUE(bot.v_jump_move.x < -200);
      }
      bot.b_on_ground = TRUE;
      ASSERT_TRUE(run_jump(bot, 6));
      ASSERT_INT(bot.stats.runjumps, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: waits when somebody is in the way of the jump");
   {
      bot_t &bot = setup_runjump(120, 0);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      add_box(40, -16, 0, 72, 16, 72);
      ASSERT_FALSE(run_jump(bot, 3));
      ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
      ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.x, bot.jump_link.v_launch.x - RUNJUMP_RUN, 24);
      num_boxes--;
      ASSERT_TRUE(run_jump(bot, 6));
      ASSERT_INT(bot.stats.runjumps, 1);

      // comes to the way during the run
      find_links();
      bot.curr_waypoint_index = 0;
      bot.pEdict->v.origin = waypoints[0].origin;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      bot.pEdict->v.origin = bot.jump_link.v_launch + Vector(2, 0, 0);
      bot.pEdict->v.velocity = Vector(300, 0, 0);
      bot.jump_state = JUMP_RUN;
      add_box(40, -16, 0, 72, 16, 72);
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
   }
   PASS();

   TEST("BotFollowJumpLink: normal jump is steered to the landing place");
   {
      bot_t &bot = setup_runjump(120, 0);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_TRUE(run_drop_to(bot, JUMP_FLYING));
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_TRUE(bot.v_jump_move.x > 300);
      ASSERT_TRUE(bot.f_longjump_time <= gpGlobals->time);
      bot.pEdict->v.origin.x = bot.jump_link.v_land.x + 10;
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_FLOAT_NEAR(bot.v_jump_move.x, -50, 1);
   }
   PASS();

   TEST("BotFollowJumpLink: normal jump that falls short is counted");
   {
      bot_t &bot = setup_runjump(120, 0);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      ASSERT_TRUE(run_drop_to(bot, JUMP_FLYING));
      bot.pEdict->v.velocity.x = 50;
      ASSERT_FALSE(run_jump(bot, 4));
      ASSERT_INT(bot.stats.runjumps_failed, 1);
      ASSERT_INT(bot.stats.runjumps + bot.stats.jumps_failed + bot.stats.drops_failed, 0);
   }
   PASS();

   TEST("BotDieInJump: normal jump");
   for (int i = 0; i < 2; i++)
   {
      bot_t &bot = setup_runjump(120, 0);
      ASSERT_TRUE(has_runjump());
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      bot.killer_edict = i ? mock_alloc_edict() : NULL;
      BotDieInJump(bot);
      ASSERT_INT(bot.stats.runjumps_failed, !i);
      ASSERT_INT(bot.stats.jumps_failed, 0);
   }
   PASS();

   return 0;
}

static int num_beams = 0;

static void count_beams(int, int, const float *, edict_t *)
{
   num_beams++;
}

static int test_links_shown(void)
{
   TEST("JumpLinksShow: draws links of the waypoint");
   setup_ledge(160);
   waypoints[2].origin.x = 800;  // too far for other link
   find_links();
   g_engfuncs.pfnMessageBegin = count_beams;
   num_beams = 0;
   JumpLinksShow(NULL, 0);
   ASSERT_INT(num_beams, 1);
   JumpLinksShow(NULL, 1);  // gauss jump back up
   ASSERT_INT(num_beams, 2);
   JumpLinksShow(NULL, 2);
   ASSERT_INT(num_beams, 2);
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
   ASSERT_FALSE(BotIsGoingToJumpLaunch(bot));
   bot.curr_waypoint_index = 0;
   ASSERT_TRUE(BotIsGoingToJumpLaunch(bot));
   bot.pBotEnemy = mock_alloc_edict();
   ASSERT_FALSE(BotIsGoingToJumpLaunch(bot));
   bot.pBotEnemy = NULL;
   PASS();

   TEST("BotIsGoingToJumpLaunch: forgotten when route has no jump");
   bot.b_longjump = FALSE;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   ASSERT_FALSE(BotIsGoingToJumpLaunch(bot));
   bot.curr_waypoint_index = -1;
   ASSERT_FALSE(BotIsGoingToJumpLaunch(bot));
   PASS();
   return 0;
}

static int test_wants_route_longjump(void)
{
   TEST("BotWantsRouteLongjump: decided per goal, needs the module");
   bot_t &bot = setup_platforms(300, 0);

   ASSERT_TRUE(BotWantsRouteLongjump(bot));
   bot.b_longjump = FALSE;
   ASSERT_FALSE(BotWantsRouteLongjump(bot));
   bot.b_longjump = TRUE;
   skill_settings[0].can_longjump = FALSE;
   ASSERT_FALSE(BotWantsRouteLongjump(bot));
   skill_settings[0].can_longjump = TRUE;

   skill_settings[0].route_longjump_frequency = 0;
   ASSERT_TRUE(BotWantsRouteLongjump(bot));
   bot.waypoint_goal = 1;
   ASSERT_FALSE(BotWantsRouteLongjump(bot));

   skill_settings[0].route_longjump_frequency = 100;
   bot.waypoint_goal = -1;
   ASSERT_FALSE(BotWantsRouteLongjump(bot));
   bot.waypoint_goal = 1;
   ASSERT_TRUE(BotWantsRouteLongjump(bot));

   PASS();
   return 0;
}

static int test_launch_place_is_forgotten(void)
{
   TEST("BotIsGoingToJumpLaunch: only on the way to the same goal");
   for (int i = 0; i < 4; i++)
   {
      bot_t &bot = setup_platforms(300, 0);
      find_links();
      bot.curr_waypoint_index = 3;
      ASSERT_INT(BotJumpSelectRoute(bot, 2), 0);
      bot.curr_waypoint_index = 0;
      ASSERT_TRUE(BotIsGoingToJumpLaunch(bot));

      if (i == 0)
         bot.waypoint_goal = -1;
      else if (i == 1)
         bot.waypoint_goal = 1;
      else if (i == 2)
      {
         bot.waypoint_goal = 1;
         BotWantsRouteLongjump(bot);
      }
      else
      {
         BotAbortJump(bot, "missed");
         bot.curr_waypoint_index = 0;
      }
      ASSERT_FALSE(BotIsGoingToJumpLaunch(bot));
   }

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
         ASSERT_INT(bot.stats.jumps, 1);
         ASSERT_INT(bot.stats.jumps_failed, 0);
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

static int test_jump_past_launch(void)
{
   TEST("BotFollowJumpLink: comes back when launch place was passed");
   bot_t &bot = setup_platforms(300, 0);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);

   edict_t *e = bot.pEdict;
   e->v.origin.x = bot.jump_link.v_launch.x + JUMP_MIN_MARGIN + 4;

   // looks at the right direction, but cannot jump here
   for (int i = 0; i < 10; i++)
   {
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
      e->v.v_angle.x = e->v.idealpitch;
      e->v.v_angle.y = e->v.ideal_yaw;
   }
   ASSERT_TRUE(bot.v_jump_move.x < 0);

   // beside the launch place, goes there and not to the edge
   e->v.origin.x = bot.jump_link.v_launch.x - 10;
   e->v.origin.y = bot.jump_link.v_launch.y + JUMP_MIN_MARGIN + 10;
   for (int i = 0; i < 10; i++)
   {
      ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
      e->v.v_angle.x = e->v.idealpitch;
      e->v.v_angle.y = e->v.ideal_yaw;
   }
   ASSERT_TRUE(bot.v_jump_move.y < 0);
   ASSERT_TRUE(bot.v_jump_move.x < 100);

   // cannot jump when ducking or in the air, stays there
   for (int i = 0; i < 2; i++)
   {
      e->v.origin = bot.jump_link.v_launch;
      e->v.origin.x += 10;
      bot.b_ducking = (i == 0);
      bot.b_on_ground = (i == 0);
      for (int j = 0; j < 10; j++)
      {
         ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
         ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
         e->v.v_angle.x = e->v.idealpitch;
         e->v.v_angle.y = e->v.ideal_yaw;
      }
      ASSERT_TRUE(bot.v_jump_move.x < 0);
   }
   bot.b_ducking = FALSE;
   bot.b_on_ground = TRUE;

   ASSERT_TRUE(run_jump(bot, 6));
   ASSERT_INT(bot.stats.jumps, 1);
   ASSERT_TRUE(e->v.origin.x > 300);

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
   bot.f_grenade_found_time = 0;

   for (int i = 0; i < 2; i++)
   {
      bot.curr_waypoint_index = 0;
      bot.f_jump_retry_time = 0;
      bot.b_in_water = bot.b_on_ladder = FALSE;
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      (i ? bot.b_in_water : bot.b_on_ladder) = TRUE;
      ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
      ASSERT_INT(bot.jump_state, JUMP_NONE);
   }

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
   bot.f_longjump_time = gpGlobals->time + 1;
   ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
   ASSERT_FLOAT(bot.f_longjump_time, 0);  // free to move
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_TRUE(bot.f_jump_retry_time > gpGlobals->time);

   PASS();
   return 0;
}

static int test_jump_landed_short(void)
{
   static const struct { float x, planned; qboolean wall, pit, landed; } cases[] = {
      { 310, 400, FALSE, FALSE, TRUE },
      { 310, 400, TRUE, FALSE, FALSE },
      { 310, 400, FALSE, TRUE, FALSE },
      { 310, 330, TRUE, FALSE, TRUE },
      { 560, 400, FALSE, FALSE, TRUE },   // too long
   };

   TEST("BotFollowJumpLink: jump is good when bot can walk the rest");
   for (const auto &c : cases)
   {
      bot_t &bot = setup_platforms(300, 0);
      find_links();
      BotJumpSelectRoute(bot, 3);
      bot.jump_link.v_land = Vector(c.planned, 0, 36);

      if (c.wall)
         add_box(350, -300, 0, 352, 300, 100);
      if (c.pit)
      {
         boxes[1].maxs[0] = 330;
         add_box(380, -300, -64, 900, 300, 0);
      }

      bot.jump_state = JUMP_FLYING;
      bot.f_jump_state_time = gpGlobals->time - 1;
      bot.f_longjump_time = gpGlobals->time;
      bot.pEdict->v.origin = Vector(c.x, 0, 36);
      BotFollowJumpLink(bot, FALSE);
      ASSERT_INT(bot.jump_state, JUMP_NONE);
      ASSERT_INT(bot.stats.jumps, c.landed);
      ASSERT_INT(bot.stats.jumps_failed, !c.landed);
      ASSERT_INT(bot.curr_waypoint_index, c.landed ? 1 : -1);
   }

   PASS();
   return 0;
}

static int test_jump_landed_ducked_or_wet(void)
{
   static const struct { float x; qboolean ducking, water, ground, landed; } cases[] = {
      { 310, FALSE, FALSE, TRUE, TRUE },
      { 310, TRUE, FALSE, TRUE, TRUE },
      { 400, FALSE, FALSE, TRUE, TRUE },   // at the waypoint
      { 390, FALSE, TRUE, FALSE, FALSE },
      { 390, FALSE, TRUE, TRUE, FALSE },
      { 390, FALSE, FALSE, FALSE, FALSE },   // on ladder
   };

   TEST("BotFollowJumpLink: walks the rest after landing ducked, not in water");
   for (const auto &c : cases)
   {
      bot_t &bot = setup_platforms(300, 0);
      find_links();
      BotJumpSelectRoute(bot, 3);
      bot.jump_link.v_land = Vector(500, 0, 36);
      add_box(330, -300, 0, 900, 300, 10);   // low step

      bot.jump_state = JUMP_FLYING;
      bot.f_jump_state_time = gpGlobals->time - 1;
      bot.f_longjump_time = gpGlobals->time;
      bot.b_ducking = c.ducking;
      bot.b_in_water = c.water;
      bot.b_on_ground = c.ground;
      bot.b_on_ladder = !c.ground && !c.water;
      bot.pEdict->v.origin = Vector(c.x, 0, (c.x > 330 ? 46 : 36) - (c.ducking ? 18 : 0));
      BotFollowJumpLink(bot, FALSE);
      ASSERT_INT(bot.stats.jumps, c.landed);
      ASSERT_INT(bot.stats.jumps_failed, !c.landed);
   }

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

// ============================================================
// Gauss jump
// ============================================================

static bot_t &setup_high_platform(float height)
{
   bot_t &bot = setup_platforms(100, height);
   waypoints[1].origin.x = 200;
   give_gauss(bot);
   bot.b_longjump = FALSE;
   return bot;
}

static qboolean is_gauss_charging(const bot_t &bot)
{
   return bot.f_gauss_charge_start > 0 && bot.gauss_charge_ammo == INT_MAX;
}

static int test_gauss_links(void)
{
   TEST("JumpLinksThink: gauss jump links to high places");

   setup_high_platform(300);
   find_links();
   ASSERT_TRUE(has_link(0, 1, JUMP_LINK_GAUSS));
   ASSERT_FALSE(has_link(1, 0, JUMP_LINK_GAUSS));
   float low_charge = find_link(0, 1, JUMP_LINK_GAUSS)->f_charge;
   ASSERT_TRUE(low_charge >= 0.5f && low_charge < 1.5f);

   setup_high_platform(400);
   find_links();
   ASSERT_TRUE(has_link(0, 1, JUMP_LINK_GAUSS));
   ASSERT_TRUE(find_link(0, 1, JUMP_LINK_GAUSS)->f_charge > low_charge);

   setup_high_platform(300);  // low ceiling
   add_box(-600, -300, 200, 90, 300, 210);
   find_links();
   ASSERT_FALSE(has_link(0, 1, JUMP_LINK_GAUSS));

   setup_high_platform(300);  // no floor around the landing place
   boxes[1].mins[1] = -4;
   boxes[1].maxs[1] = 4;
   find_links();
   ASSERT_FALSE(has_link(0, 1, JUMP_LINK_GAUSS));

   setup_high_platform(800);  // too high
   find_links();
   ASSERT_INT(jump_tables[JUMP_LINK_GAUSS].count, 0);

   PASS();
   return 0;
}

static int test_gauss_jump_lands(void)
{
   TEST("BotFollowJumpLink: gauss jump lands on high places");

   const float heights[] = { 150, 300, 400 };

   for (int i = 0; i < 3; i++)
      for (int skill = 0; skill < 3; skill++)
      {
         bot_t &bot = setup_high_platform(heights[i]);
         bot.bot_skill = skill;
         find_links();
         bot.pEdict->v.origin.x -= 60;

         ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
         ASSERT_TRUE(run_jump(bot, 8));
         ASSERT_INT(bot.jump_state, JUMP_NONE);
         ASSERT_TRUE(bot.pEdict->v.origin.x > 150);
         ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, heights[i] + 36, 1.0f);
         ASSERT_FLOAT_NEAR(gauss_released_charge, bot.jump_link.f_charge, 0.15f);
      }

   PASS();
   return 0;
}

static int test_gauss_route_conditions(void)
{
   TEST("BotJumpSelectRoute: gauss jump needs weapon, ammo and skill");
   bot_t &bot = setup_high_platform(300);
   find_links();

   bot.m_rgAmmo[GAUSS_AMMO_INDEX] = 11;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   bot.m_rgAmmo[GAUSS_AMMO_INDEX] = 50;

   bot.pEdict->v.weapons = 0;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   give_gauss(bot);

   skill_settings[0].can_taujump = FALSE;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   skill_settings[0].can_taujump = TRUE;

   submod_id = SUBMOD_BUBBLEMOD;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   submod_id = SUBMOD_HLDM;

   skill_settings[0].route_taujump_frequency = 0;
   bot.jump_goal = -1;
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 3);
   skill_settings[0].route_taujump_frequency = 100;
   bot.jump_goal = -1;

   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);

   PASS();
   return 0;
}

static int test_gauss_jump_blocked(void)
{
   TEST("BotFollowJumpLink: cancelled gauss jump shoots up");
   bot_t &bot = setup_high_platform(300);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   add_box(-600, -300, 200, 90, 300, 210);

   while (bot.jump_state != JUMP_NONE)
      ASSERT_FALSE(run_jump(bot, 0.02f));
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_TRUE(gauss_released_charge == 0);

   bot.f_move_speed = 320;
   ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
   ASSERT_FLOAT(bot.f_move_speed, 0);

   run_jump(bot, 1.5f);
   run_gauss(bot);
   ASSERT_TRUE(gauss_released_charge > 0);
   ASSERT_TRUE(bot.pEdict->v.v_angle.x < -70);
   ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, 36, 1.0f);

   PASS();
   return 0;
}

static int test_gauss_no_pitch(void)
{
   TEST("BotGaussJumpRunUp: no charging when jump is not possible");
   bot_t &bot = setup_high_platform(300);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   bot.current_weapon.iId = VALVE_WEAPON_GAUSS;
   bot.pEdict->v.v_angle = Vector(0, 180, 0);
   bot.pEdict->v.ideal_yaw = 180;
   bot.jump_link.v_land.x += 3000;

   ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
   ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
   ASSERT_FALSE(bot.pEdict->v.button & IN_ATTACK2);
   ASSERT_FLOAT(bot.f_gauss_charge_start, 0);

   PASS();
   return 0;
}

static int test_gauss_charge_ammo_pickup(void)
{
   TEST("BotJumpChargeGauss: picked up ammo does not restart charge");
   bot_t &bot = setup_high_platform(300);
   bot.current_weapon.iId = VALVE_WEAPON_GAUSS;

   ASSERT_FLOAT(BotJumpChargeGauss(bot), 0);
   gpGlobals->time += 0.1f;
   ASSERT_FLOAT(BotJumpChargeGauss(bot), 0);  // ammo not taken yet
   gpGlobals->time += 0.1f;
   bot.m_rgAmmo[GAUSS_AMMO_INDEX]--;
   float charge = BotJumpChargeGauss(bot);
   ASSERT_TRUE(charge > 0);

   gpGlobals->time += 0.2f;
   bot.m_rgAmmo[GAUSS_AMMO_INDEX] += 20;
   ASSERT_FLOAT_NEAR(BotJumpChargeGauss(bot), charge + 0.2f, 0.01f);

   PASS();
   return 0;
}

static int test_gauss_hold_ends(void)
{
   TEST("BotHoldChargedGauss: charging state is cleared at the end");
   bot_t &bot = setup_high_platform(300);
   bot.charging_weapon_id = VALVE_WEAPON_GAUSS;
   bot.f_secondary_charging = gpGlobals->time;
   bot.f_gauss_hold_time = gpGlobals->time + 1;
   ASSERT_TRUE(BotHoldChargedGauss(bot));
   ASSERT_TRUE(bot.pEdict->v.button & IN_ATTACK2);

   gpGlobals->time += 1;
   bot.pEdict->v.button = 0;
   ASSERT_FALSE(BotHoldChargedGauss(bot));
   ASSERT_FALSE(bot.pEdict->v.button & IN_ATTACK2);
   ASSERT_FLOAT(bot.f_secondary_charging, -1);

   ASSERT_FLOAT(bot.f_gauss_hold_time, 0);

   // shot up does not affect next charging in combat
   bot.f_secondary_charging = gpGlobals->time;
   bot.f_gauss_hold_time = gpGlobals->time + 1;
   bot.pEdict->v.v_angle.x = -80;
   ASSERT_FALSE(BotHoldChargedGauss(bot));
   ASSERT_FLOAT(bot.f_secondary_charging, -1);
   ASSERT_FLOAT(bot.f_gauss_hold_time, 0);
   bot.f_secondary_charging = gpGlobals->time + 0.5f;
   bot.f_move_speed = 320;
   ASSERT_FALSE(BotHoldChargedGauss(bot));
   ASSERT_FALSE(bot.pEdict->v.button & IN_ATTACK2);
   ASSERT_FLOAT(bot.f_move_speed, 320);
   ASSERT_FLOAT(bot.f_secondary_charging, gpGlobals->time + 0.5f);

   // not held in water or on ladder, bot has to move
   for (int i = 0; i < 2; i++)
   {
      bot_t &bot2 = setup_high_platform(300);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot2, 3), 1);
      while (!is_gauss_charging(bot2))
         run_jump(bot2, 0.02f);
      (i ? bot2.b_in_water : bot2.b_on_ladder) = TRUE;
      bot2.pEdict->v.button = 0;
      bot2.f_move_speed = 320;
      ASSERT_FALSE(BotFollowJumpLink(bot2, FALSE));
      ASSERT_INT(bot2.jump_state, JUMP_NONE);
      ASSERT_FALSE(bot2.pEdict->v.button & IN_ATTACK2);
      ASSERT_FLOAT(bot2.f_move_speed, 320);
      ASSERT_FLOAT(bot2.f_secondary_charging, -1);
   }

   PASS();
   return 0;
}

static int test_interrupt_jump(void)
{
   TEST("BotInterruptJump: charged shot is handed over to combat code");
   bot_t &bot = setup_high_platform(300);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   while (!is_gauss_charging(bot))
      run_jump(bot, 0.1f);
   bot.curr_waypoint_index = 1;
   BotInterruptJump(bot);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_FLOAT(bot.f_gauss_charge_start, 0);
   ASSERT_INT(bot.charging_weapon_id, VALVE_WEAPON_GAUSS);
   ASSERT_FLOAT(bot.f_secondary_charging, gpGlobals->time);
   ASSERT_INT(bot.curr_waypoint_index, 1);

   // nothing to hand over
   bot.f_secondary_charging = -1;
   BotInterruptJump(bot);
   ASSERT_FLOAT(bot.f_secondary_charging, -1);

   PASS();

   TEST("BotInterruptJump: gauss that is not ready yet is not held");
   for (int i = 0; i < 2; i++)
   {
      setup_high_platform(300);
      find_links();
      ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
      bot.current_weapon.iId = VALVE_WEAPON_GAUSS;
      bot.f_secondary_charging = -1;
      ASSERT_FLOAT(BotJumpChargeGauss(bot), 0);
      ASSERT_TRUE(bot.f_gauss_charge_start > 0);

      // second time charging has started
      gpGlobals->time += 0.03f;
      bot.m_rgAmmo[GAUSS_AMMO_INDEX] -= i;
      bot.pEdict->v.button = 0;
      bot.f_move_speed = 320;
      BotInterruptJump(bot);
      ASSERT_INT(BotFollowJumpLink(bot, FALSE), i);
      ASSERT_INT((bot.pEdict->v.button & IN_ATTACK2) != 0, i);
      ASSERT_FLOAT(bot.f_move_speed, i ? 0 : 320);
   }

   PASS();
   return 0;
}

static int test_gauss_jump_enemy(void)
{
   TEST("BotFollowJumpLink: charged shot is kept for enemy");
   bot_t &bot = setup_high_platform(300);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);
   while (!is_gauss_charging(bot))
      run_jump(bot, 0.1f);

   bot.pBotEnemy = mock_alloc_edict();
   bot.pEdict->v.button = 0;
   ASSERT_FALSE(BotFollowJumpLink(bot, TRUE));
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_INT(bot.charging_weapon_id, VALVE_WEAPON_GAUSS);
   ASSERT_TRUE(bot.f_secondary_charging > 0 && bot.f_secondary_charging <= gpGlobals->time);

   gpGlobals->time += 0.5f;
   bot.pEdict->v.button = 0;
   ASSERT_FALSE(BotFollowJumpLink(bot, TRUE));
   ASSERT_TRUE(bot.pEdict->v.button & IN_ATTACK2);

   // combat code released it
   bot.f_secondary_charging = -1;
   bot.pEdict->v.button = 0;
   BotFollowJumpLink(bot, TRUE);
   ASSERT_FALSE(bot.pEdict->v.button & IN_ATTACK2);

   PASS();
   return 0;
}

// ============================================================
// Gauss jump in combat
// ============================================================

static bot_t &setup_combat(float enemy_distance, float health)
{
   bot_t &bot = setup_platforms(300, 0);
   num_boxes = 0;
   add_box(-3000, -3000, -64, 3000, 3000, 0);
   give_gauss(bot);

   bot.pBotEnemy = mock_alloc_edict();
   bot.pEdict->v.origin = Vector(0, 0, 36);
   bot.pEdict->v.health = health;
   bot.pBotEnemy->v.origin = bot.v_bot_see_enemy_origin = Vector(enemy_distance, 0, 36);
   bot.pBotEnemy->v.flags = FL_CLIENT;
   bot.f_bot_see_enemy_time = gpGlobals->time;
   bot.b_longjump = FALSE;

   return bot;
}

static int test_gauss_attack(void)
{
   TEST("BotCombatJump: jumps towards far away enemy");
   bot_t &bot = setup_combat(1200, 100);

   ASSERT_TRUE(BotCombatJump(bot));
   ASSERT_INT(bot.jump_link.src, JUMP_ATTACK);
   ASSERT_TRUE(BotCombatJump(bot));

   // enemy is not seen when looking backwards
   bot.pBotEnemy = NULL;
   run_jump(bot, 4);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_TRUE(bot.pEdict->v.origin.x > 700 && bot.pEdict->v.origin.x < 1200);
   ASSERT_TRUE(fabs(bot.pEdict->v.ideal_yaw) < 1.0f);
   ASSERT_FLOAT(bot.f_longjump_time, 0);

   PASS();
   return 0;
}

static int test_gauss_attack_when_detonating(void)
{
   TEST("BotCombatJump: no gauss jump while detonating satchel");
   bot_t &bot = setup_combat(1200, 100);

   bot.b_satchel_detonating = TRUE;
   ASSERT_FALSE(BotCombatJump(bot));
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   bot.b_satchel_detonating = FALSE;
   bot.f_shoot_time = gpGlobals->time + 1;   // with other weapon
   ASSERT_TRUE(BotCombatJump(bot));

   // detonation starts during the run-up
   ASSERT_TRUE(BotFollowJumpLink(bot, TRUE));
   bot.b_satchel_detonating = TRUE;
   ASSERT_FALSE(BotFollowJumpLink(bot, TRUE));
   ASSERT_INT(bot.jump_state, JUMP_NONE);

   PASS();
   return 0;
}

static int test_longjump_when_detonating(void)
{
   TEST("BotFollowJumpLink: long jump does not wait for detonation");
   bot_t &bot = setup_platforms(300, 0);
   find_links();
   ASSERT_INT(BotJumpSelectRoute(bot, 3), 1);

   const float start = bot.f_jump_state_time;
   bot.b_satchel_detonating = TRUE;
   bot.f_frame_time = 0.1f;
   ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
   ASSERT_INT(bot.jump_state, JUMP_RUN_UP);
   ASSERT_FLOAT_NEAR(bot.f_jump_state_time, start, 0.001f);

   PASS();
   return 0;
}

static int test_gauss_flee(void)
{
   TEST("BotCombatJump: escapes when health is low");
   bot_t &bot = setup_combat(200, 15);

   ASSERT_TRUE(BotCombatJump(bot));
   ASSERT_INT(bot.jump_link.src, JUMP_FLEE);
   run_jump(bot, 4);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_TRUE(bot.pEdict->v.origin.x < -500);
   ASSERT_TRUE(fabs(bot.pEdict->v.v_angle.y) < 1.0f);  // looks at enemy

   PASS();
   return 0;
}

static int test_gauss_combat_conditions(void)
{
   TEST("BotCombatJump: not used when there is no need or room");

   ASSERT_FALSE(BotCombatJump(setup_combat(800, 100)));   // near enough
   ASSERT_FALSE(BotCombatJump(setup_combat(600, 15)));    // enemy is not close

   bot_t &bot = setup_combat(1200, 100);
   bot.f_combat_gaussjump_time = gpGlobals->time + 1;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat(1200, 100);
   bot.m_rgAmmo[GAUSS_AMMO_INDEX] = 3;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat(1200, 100);
   skill_settings[0].attack_taujump_frequency = 0;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat(200, 15);
   skill_settings[0].flee_taujump_frequency = 0;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat(200, 15);  // wall behind
   add_box(-120, -300, 0, -100, 300, 300);
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat(200, 15);  // pit behind
   boxes[0].mins[0] = -300;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat(1200, 100);
   bot.f_reaction_target_time = gpGlobals->time + 0.1f;
   ASSERT_FALSE(BotCombatJump(bot));
   bot.f_reaction_target_time = 0;
   bot.pBotEnemy->v.flags = 0;
   ASSERT_FALSE(BotCombatJump(bot));

   PASS();
   return 0;
}

static int test_gauss_combat_gives_up(void)
{
   TEST("BotCombatJump: stops at edge and gives up");
   bot_t &bot = setup_combat(1200, 100);
   ASSERT_TRUE(BotCombatJump(bot));
   boxes[0].maxs[0] = 100;

   run_jump(bot, 3);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_TRUE(bot.pEdict->v.origin.x < 116);
   ASSERT_FLOAT_NEAR(bot.pEdict->v.origin.z, 36, 1.0f);

   PASS();
   return 0;
}

static int test_find_landing(void)
{
   TEST("JumpFindLanding: wall, steep slope, water and long fall");
   bot_t &bot = setup_combat(1200, 100);
   Vector v_start(0, 0, 37), v_land;

   ASSERT_TRUE(JumpFindLanding(v_start, Vector(500, 0, 268), dont_ignore_monsters, bot.pEdict, v_land));
   ASSERT_FLOAT_NEAR(v_land.x, 335, 5);

   // slides down along the wall
   add_box(200, -300, 0, 220, 300, 300);
   ASSERT_TRUE(JumpFindLanding(v_start, Vector(500, 0, 268), dont_ignore_monsters, bot.pEdict, v_land));
   ASSERT_FLOAT_NEAR(v_land.x, 184, 1);
   ASSERT_FLOAT_NEAR(v_land.z, 36, 1);

   // start inside a wall
   ASSERT_FALSE(JumpFindLanding(Vector(210, 0, 37), Vector(500, 0, 268), dont_ignore_monsters, bot.pEdict, v_land));

   // too high fall
   ASSERT_FALSE(JumpFindLanding(v_start, Vector(0, 0, 700), dont_ignore_monsters, bot.pEdict, v_land));

   mock_point_contents_fn = water_on_right;
   boxes[1].mins[0] = 1000;
   ASSERT_FALSE(JumpFindLanding(v_start, Vector(500, 0, 268), dont_ignore_monsters, bot.pEdict, v_land));

   PASS();

   TEST("JumpFindLanding: fall along a wall must not hurt");
   setup_combat(1200, 100);
   v_start.z = 37;
   const Vector v_longjump(LONGJUMP_SPEED, 0, LONGJUMP_UP_SPEED);
   num_boxes = 0;
   add_box(-600, -300, -400, 0, 300, 0);
   add_box(480, -300, -400, 500, 300, 300);
   add_box(0, -300, -400, 480, 300, -140);
   ASSERT_TRUE(JumpFindLanding(v_start, v_longjump, dont_ignore_monsters, bot.pEdict, v_land));
   ASSERT_FLOAT_NEAR(v_land.x, 464, 1);
   ASSERT_FLOAT_NEAR(v_land.z, -104, 1);
   boxes[2].maxs[2] = -175;
   ASSERT_FALSE(JumpFindLanding(v_start, v_longjump, dont_ignore_monsters, bot.pEdict, v_land));

   // speed upwards is lost at the ceiling
   num_boxes = 0;
   add_box(-600, -300, -64, 600, 300, 0);
   add_box(-600, -300, 200, 600, 300, 264);
   ASSERT_TRUE(JumpFindLanding(v_start, Vector(300, 0, 700), dont_ignore_monsters, bot.pEdict, v_land));
   ASSERT_FLOAT_NEAR(v_land.z, 36, 1);

   PASS();
   return 0;
}

static struct { float x1, x2; int contents; } fall_liquid;

static int liquid_on_floor(const float *origin)
{
   return origin[0] > fall_liquid.x1 && origin[0] < fall_liquid.x2 && origin[2] < boxes[BOX_LOWER].maxs[2] + 40 ? fall_liquid.contents : CONTENTS_EMPTY;
}

static int test_fall_hurts(void)
{
   const struct { const char *name; float depth, up_speed; int hull; float wall; const char *entity; float x1, x2; int contents; qboolean hurts; } cases[] = {
      { "JumpFallHurts: high ledge",                    300, 0,   human_hull, 0,  NULL, 0,   0,   0, TRUE },
      { "JumpFallHurts: low ledge",                     180, 0,   human_hull, 0,  NULL, 0,   0,   0, FALSE },
      { "JumpFallHurts: jump from low ledge",           180, 268, human_hull, 0,  NULL, 0,   0,   0, TRUE },
      { "JumpFallHurts: high ledge, slides along wall", 300, 0,   human_hull, 90, NULL, 0,   0,   0, TRUE },
      { "JumpFallHurts: low ledge, slides along wall",  180, 0,   human_hull, 90, NULL, 0,   0,   0, FALSE },
      { "JumpFallHurts: high end of a duct",            300, 0,   head_hull,  0,  NULL, 0,   0,   0, TRUE },
      { "JumpFallHurts: low end of a duct",             180, 0,   head_hull,  0,  NULL, 0,   0,   0, FALSE },
      { "JumpFallHurts: water where bot lands",         300, 0,   human_hull, 0,  NULL, 200, 600, CONTENTS_WATER, FALSE },
      { "JumpFallHurts: flies over the water",          300, 0,   human_hull, 0,  NULL, 0,   200, CONTENTS_WATER, TRUE },
      { "JumpFallHurts: low fall to lava",              180, 0,   human_hull, 0,  NULL, 0,   600, CONTENTS_LAVA, TRUE },
      { "JumpFallHurts: low fall to trigger_hurt",      180, 0,   human_hull, 0,  "trigger_hurt",     0, 0, 0, TRUE },
      { "JumpFallHurts: ladder stops the fall",         300, 0,   human_hull, 0,  "func_ladder",      0, 0, 0, FALSE },
      { "JumpFallHurts: teleport stops the fall",       300, 0,   human_hull, 0,  "trigger_teleport", 0, 0, 0, FALSE },
      { "JumpFallHurts: push stops the fall",           300, 0,   human_hull, 0,  "trigger_push",     0, 0, 0, FALSE },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      setup_platforms(300, 0);
      num_boxes = 0;
      add_box(-600, -300, -1000, 0, 300, 0);
      add_box(0, -300, -1000, 900, 300, -c.depth);
      if (c.wall > 0)
         add_box(c.wall, -300, -1000, c.wall + 20, 300, 300);
      if (c.hull == head_hull)
         add_box(-600, -300, 40, 60, 300, 300);
      if (c.entity != NULL)
      {
         edict_t *pent = mock_alloc_edict();
         mock_set_classname(pent, c.entity);
         pent->v.solid = SOLID_TRIGGER;
         pent->v.absmin = Vector(0, -300, -150);
         pent->v.absmax = Vector(900, 300, -100);
      }
      fall_liquid = { c.x1, c.x2, c.contents };
      mock_point_contents_fn = liquid_on_floor;
      JumpLinksReset();

      ASSERT_INT(JumpFallHurts(Vector(20, 0, c.hull == head_hull ? 19 : 37), Vector(300, 0, c.up_speed), c.hull, NULL), c.hurts);
      PASS();
   }

   TEST("JumpFallHurts: no floor, and no way there");
   setup_platforms(300, 0);
   num_boxes = 0;
   add_box(-600, -300, -1000, 0, 300, 0);
   ASSERT_TRUE(JumpFallHurts(Vector(20, 0, 37), Vector(300, 0, 0), human_hull, NULL));
   ASSERT_FALSE(JumpFallHurts(Vector(-20, 0, 19), Vector(300, 0, 0), human_hull, NULL));
   PASS();
   return 0;
}

// ============================================================
// Long jump in combat
// ============================================================

static bot_t &setup_combat_longjump(float enemy_distance, float health)
{
   bot_t &bot = setup_combat(enemy_distance, health);

   bot.pEdict->v.weapons = 0;
   bot.pEdict->v.velocity = Vector(0, 100, 0);
   bot.b_longjump = TRUE;
   bot.b_low_health = health < 30;
   bot.current_opt_distance = 500;
   bot.pBotEnemy->v.view_ofs = Vector(0, 0, 28);
   for (int i = 0; i < 5; i++)
      skill_settings[i].random_longjump_frequency = 100;

   return bot;
}

static int test_longjump_dodge(void)
{
   TEST("BotCombatJump: long jump to side and turns back in air");
   bot_t &bot = setup_combat_longjump(500, 100);

   ASSERT_TRUE(BotCombatJump(bot));
   ASSERT_TRUE(BotIsTurningForCombatJump(bot));
   ASSERT_INT(bot.jump_link.src, JUMP_DODGE);
   ASSERT_TRUE(fabs(bot.v_combat_jump_dir.y) > 0.6f);
   float direction = bot.v_combat_jump_dir.y;

   while (bot.jump_state == JUMP_RUN_UP)
      run_jump(bot, 0.02f);
   ASSERT_INT(bot.jump_state, JUMP_FLYING);
   ASSERT_INT(bot.stats.combat_jumps, 1);
   ASSERT_FALSE(BotIsTurningForCombatJump(bot));
   ASSERT_TRUE(bot.f_longjump_time > gpGlobals->time);
   ASSERT_TRUE(bot.f_combat_longjump > gpGlobals->time + 0.5f);

   run_jump(bot, 0.4f);
   ASSERT_INT(bot.jump_state, JUMP_FLYING);
   Vector v_enemy = bot.pBotEnemy->v.origin - bot.pEdict->v.origin;
   ASSERT_TRUE(fabs(UTIL_WrapAngle(UTIL_VecToAngles(v_enemy).y - bot.pEdict->v.v_angle.y)) < 5.0f);

   run_jump(bot, 2);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_FLOAT(bot.f_longjump_time, 0);
   ASSERT_TRUE(bot.pEdict->v.origin.Make2D().Length() > 350);
   ASSERT_TRUE(bot.pEdict->v.origin.y * direction > 0);

   PASS();
   return 0;
}

static int test_longjump_clear_side(void)
{
   TEST("BotCombatJump: does not jump to wall, pit or explosives");

   for (int i = 0; i < 20; i++)
   {
      bot_t &bot = setup_combat_longjump(500, 100);
      add_box(-1000, 100, 0, 1000, 120, 300);
      ASSERT_TRUE(BotCombatJump(bot));
      ASSERT_TRUE(bot.v_combat_jump_dir.y < 0);

      setup_combat_longjump(500, 100);
      boxes[0].mins[1] = -150;
      ASSERT_TRUE(BotCombatJump(bot));
      ASSERT_TRUE(bot.v_combat_jump_dir.y > 0);

      const char *explosives[] = { "monster_satchel", "monster_tripmine", "grenade" };
      setup_combat_longjump(500, 100);
      edict_t *mine = mock_alloc_edict();
      mock_set_classname(mine, explosives[i % 3]);
      mine->v.origin = Vector(0, 400, 10);
      ASSERT_TRUE(BotCombatJump(bot));

      Vector v_land;
      ASSERT_TRUE(JumpFindLanding(bot.pEdict->v.origin + Vector(0, 0, 1), bot.v_combat_jump_dir * LONGJUMP_SPEED + Vector(0, 0, LONGJUMP_UP_SPEED), dont_ignore_monsters, bot.pEdict, v_land));
      ASSERT_FALSE(JumpIsNear(&mine->v.origin, 1, v_land, 200.0f));
   }

   PASS();
   return 0;
}

static int test_longjump_flee(void)
{
   TEST("BotCombatJump: long jump to cover when losing");

   for (int i = 0; i < 20; i++)
   {
      bot_t &bot = setup_combat_longjump(300, 20);
      add_box(150, 60, 0, 170, 1500, 300);
      ASSERT_TRUE(BotCombatJump(bot));
      ASSERT_INT(bot.jump_link.src, JUMP_FLEE);
      ASSERT_TRUE(bot.v_combat_jump_dir.y > 0 && bot.v_combat_jump_dir.x < 0.5f);

      // health is not low yet
      setup_combat_longjump(300, 45);
      bot.f_last_time_attacked = gpGlobals->time - 1;
      ASSERT_TRUE(BotCombatJump(bot));
      ASSERT_INT(bot.jump_link.src, JUMP_FLEE);
      ASSERT_TRUE(bot.v_combat_jump_dir.x < 0.1f);
   }

   PASS();
   return 0;
}

static int test_longjump_attack(void)
{
   TEST("BotCombatJump: long jump closer with short range weapon");
   bot_t &bot = setup_combat_longjump(900, 100);
   bot.current_opt_distance = 100;

   ASSERT_TRUE(BotCombatJump(bot));
   ASSERT_INT(bot.jump_link.src, JUMP_ATTACK);
   ASSERT_TRUE(bot.v_combat_jump_dir.x > 0.6f);

   // too difficult for less skilled, and they do not find a place for other jump every time
   int jumps = 0;
   for (int i = 0; i < 20; i++)
   {
      setup_combat_longjump(900, 100);
      bot.current_opt_distance = 100;
      bot.bot_skill = 2;
      if (BotCombatJump(bot))
      {
         ASSERT_INT(bot.jump_link.src, JUMP_DODGE);
         jumps++;
      }
   }
   ASSERT_TRUE(jumps >= 10);

   PASS();
   return 0;
}

static int test_longjump_items(void)
{
   TEST("BotCombatJump: long jump to side with useful item");

   for (int i = 0; i < 20; i++)
   {
      bot_t &bot = setup_combat_longjump(500, 70);
      bot.pEdict->v.armorvalue = 50;

      // all directions towards positive y
      const char *items[] = { "item_healthkit", "item_battery", "weapon_rpg" };
      edict_t *item[3];
      for (int k = 0; k < 3; k++)
      {
         float yaw = deg2rad(45.0f * (k + 1));
         item[k] = mock_alloc_edict();
         mock_set_classname(item[k], items[k]);
         item[k]->v.origin = Vector(420 * cosf(yaw), 420 * sinf(yaw), 10);
      }

      bot_t &b = bot;
      ASSERT_TRUE(BotWantsItemInCombat(b, item[0]));
      ASSERT_TRUE(BotWantsItemInCombat(b, item[1]));
      ASSERT_TRUE(BotWantsItemInCombat(b, item[2]));

      ASSERT_TRUE(BotCombatJump(bot));

      jump_places_t places;
      BotFindJumpPlaces(bot, places);
      ASSERT_INT(places.num_items, 3);

      // not needed or taken
      bot.pEdict->v.health = 100;
      bot.pEdict->v.armorvalue = 100;
      bot.pEdict->v.weapons |= 1 << VALVE_WEAPON_RPG;
      BotFindJumpPlaces(bot, places);
      ASSERT_INT(places.num_items, 0);
      bot.pEdict->v.health = 50;
      item[0]->v.effects = EF_NODRAW;
      BotFindJumpPlaces(bot, places);
      ASSERT_INT(places.num_items, 0);
      mock_set_classname(item[0], "func_wall");
      item[0]->v.effects = 0;
      ASSERT_FALSE(BotWantsItemInCombat(bot, item[0]));
   }

   PASS();
   return 0;
}

static int test_longjump_conditions(void)
{
   TEST("BotCombatJump: no long jump without module, skill or room");

   bot_t &bot = setup_combat_longjump(500, 100);
   bot.b_longjump = FALSE;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat_longjump(500, 100);
   skill_settings[0].can_longjump = FALSE;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat_longjump(500, 100);
   skill_settings[0].random_longjump_frequency = 0;
   ASSERT_FALSE(BotCombatJump(bot));
   ASSERT_TRUE(bot.f_combat_longjump > gpGlobals->time);

   setup_combat_longjump(500, 100);
   bot.pEdict->v.velocity = Vector(0, 0, 0);
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat_longjump(500, 100);
   bot.pBotEnemy->v.flags = FL_MONSTER;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat_longjump(500, 100);
   bot.f_secondary_charging = gpGlobals->time + 1;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat_longjump(500, 100);
   bot.b_on_ground = FALSE;
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat_longjump(500, 100);
   bot.camp_type = WPT_GOAL_SNIPE;  // also when still walking to the exact place
   ASSERT_FALSE(BotCombatJump(bot));

   setup_combat_longjump(500, 100);
   boxes[0].mins[0] = boxes[0].mins[1] = -100;
   boxes[0].maxs[0] = boxes[0].maxs[1] = 100;
   ASSERT_FALSE(BotCombatJump(bot));

   PASS();
   return 0;
}

static int test_longjump_cancel(void)
{
   TEST("BotCombatJump: gives up when it takes too long");
   bot_t &bot = setup_combat_longjump(500, 100);
   ASSERT_TRUE(BotCombatJump(bot));

   bot.b_ducking = TRUE;
   run_jump(bot, 1);
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   bot.b_ducking = FALSE;

   // interrupted jump delays only next combat jump
   setup_combat_longjump(500, 100);
   ASSERT_TRUE(BotCombatJump(bot));
   bot.f_grenade_found_time = gpGlobals->time;
   ASSERT_FALSE(BotFollowJumpLink(bot, FALSE));
   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_FLOAT(bot.f_jump_retry_time, 0);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   ASSERT_TRUE(bot.f_combat_longjump >= gpGlobals->time + JUMP_COMBAT_COOLDOWN);
   ASSERT_FALSE(BotCombatJump(bot));

   // enemy was lost long ago
   bot.jump_state = JUMP_FLYING;
   bot.f_jump_state_time = gpGlobals->time - 0.1f;
   bot.b_on_ground = FALSE;
   bot.f_grenade_found_time = 0;
   bot.f_bot_see_enemy_time = -1;
   bot.v_bot_see_enemy_origin = Vector(-99999, -99999, -99999);
   bot.pEdict->v.ideal_yaw = 77;
   ASSERT_TRUE(BotFollowJumpLink(bot, FALSE));
   ASSERT_FLOAT(bot.pEdict->v.ideal_yaw, 77);

   // place got blocked while turning
   setup_combat_longjump(500, 100);
   ASSERT_TRUE(BotCombatJump(bot));
   boxes[0].mins[0] = boxes[0].mins[1] = -200;
   boxes[0].maxs[0] = boxes[0].maxs[1] = 200;
   while (bot.jump_state == JUMP_RUN_UP)
   {
      run_jump(bot, 0.02f);
      ASSERT_FALSE(bot.b_longjump_do_jump);
   }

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
   fail |= test_links_ladders();
   fail |= test_drop_links();
   fail |= test_drop_height();
   fail |= test_drop_way_to_edge();
   fail |= test_drop_landing();
   fail |= test_links_moving_floor();
   fail |= test_links_wait_for_matrix();
   fail |= test_links_slow_steps();
   fail |= test_links_gravity_change();
   fail |= test_links_keep_best();

   fail |= test_route_uses_link();
   fail |= test_route_goes_to_link();
   fail |= test_wants_route_longjump();
   fail |= test_drop_route();
   fail |= test_drop_lands();
   fail |= test_drop_interrupted();
   fail |= test_failing_link();
   fail |= test_links_shown();
   fail |= test_runjump_links();
   fail |= test_runjump_route();
   fail |= test_runjump_lands();
   fail |= test_launch_place_is_forgotten();
   fail |= test_route_mine_at_launch();
   fail |= test_jump_waypoint_changed();
   fail |= test_jump_stuck_in_air();
   fail |= test_route_without_link();
   fail |= test_route_skill();

   fail |= test_jump_lands();
   fail |= test_jump_long_run_up();
   fail |= test_jump_past_launch();
   fail |= test_jump_blocked();
   fail |= test_jump_too_far();
   fail |= test_jump_interrupted();
   fail |= test_jump_missed();
   fail |= test_jump_landed_short();
   fail |= test_jump_landed_ducked_or_wet();
   fail |= test_jump_fell_before();

   fail |= test_gauss_links();
   fail |= test_gauss_jump_lands();
   fail |= test_gauss_route_conditions();
   fail |= test_gauss_jump_blocked();
   fail |= test_gauss_no_pitch();
   fail |= test_gauss_charge_ammo_pickup();
   fail |= test_gauss_hold_ends();
   fail |= test_interrupt_jump();
   fail |= test_gauss_jump_enemy();

   fail |= test_gauss_attack();
   fail |= test_gauss_attack_when_detonating();
   fail |= test_longjump_when_detonating();
   fail |= test_gauss_flee();
   fail |= test_gauss_combat_conditions();
   fail |= test_gauss_combat_gives_up();
   fail |= test_find_landing();
   fail |= test_fall_hurts();

   fail |= test_longjump_dodge();
   fail |= test_longjump_clear_side();
   fail |= test_longjump_flee();
   fail |= test_longjump_attack();
   fail |= test_longjump_items();
   fail |= test_longjump_conditions();
   fail |= test_longjump_cancel();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail;
}
