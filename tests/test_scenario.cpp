//
// JK_Botti - scenario tests, real bot modules together
//
// test_scenario.cpp
//
// Runs BotThink() over many frames in a simple world and checks what bot got done. Only engine and
// player movement (player_sim.h) are imitated. Set SCENARIO_TRACE=1 in environment to see bot_trace.
//

#include <stdlib.h>
#include <math.h>
#include <stdarg.h>

#include "../waypoint.cpp"

#include "engine_mock.h"
#include "test_common.h"

#include <shake.h>
#include <usercmd.h>
#include "bot_camp.h"
#include "bot_client.h"
#include "bot_func.h"
#include "bot_lift.h"
#include "bot_skill.h"
#include "bot_sound.h"
#include "bot_stats.h"
#include "bot_trace.h"
#include "bot_weapons.h"
#include "player_sim.h"

extern bot_weapon_t weapon_defs[MAX_WEAPONS];
extern int bot_shoot_breakables;
extern qboolean b_botdontshoot;

// dll.cpp and engine.cpp globals
int bot_add_level_tag = 0;
int bot_chat_percent = 0;
int bot_taunt_percent = 0;
int bot_whine_percent = 0;
int bot_endgame_percent = 0;
int bot_logo_percent = 0;
int bot_chat_tag_percent = 0;
int bot_chat_drop_percent = 0;
int bot_chat_swap_percent = 0;
int bot_chat_lower_percent = 0;
int default_bot_skill = 1;
int team_balancetype = 0;
char *team_blockedlist = NULL;
float bot_think_spf = 0.02f;
qboolean g_in_intermission = FALSE;

#define SEEDS 10   // each scenario is run with different random numbers

static Vector v_goal;
static float goal_radius;
static edict_t *const bot_edict = &mock_edicts[SIM_BOT];
static edict_t *const enemy_edict = &mock_edicts[SIM_ENEMY];
static bot_t &bot = bots[0];

// ============================================================
// Selecting weapons
// ============================================================

void FakeClientCommand(edict_t *pBot, const char *arg1, const char *arg2, const char *arg3)
{
   (void)pBot;
   (void)arg2;
   (void)arg3;
   for (int i = 1; i < 32; i++)
      if (strcmp(weapon_defs[i].szClassname, arg1) == 0)
         sim_select_weapon(bot, i);
}

static void sim_cmd_start(const edict_t *player, const struct usercmd_s *cmd, unsigned int seed)
{
   (void)player;
   (void)seed;
   if (cmd->weaponselect)
      sim_select_weapon(bot, cmd->weaponselect);
}

static void print_trace(ALERT_TYPE atype, char *szFmt, ...)
{
   va_list ap;

   if (atype != at_logged)
      return;
   printf("\n   %7.2f ", gpGlobals->time);
   va_start(ap, szFmt);
   vprintf(szFmt, ap);
   va_end(ap);
}

// ============================================================
// Building the map
// ============================================================

static void set_frame_rate(float fps)
{
   sim_frame_time = bot_think_spf = 1.0f / fps;
}

static void setup_world(int seed)
{
   sim_reset();
   bot_think_spf = sim_frame_time;
   WaypointInit();
   LiftsReset();
   TeleportsReset();
   pSoundEnt->Initialize();
   fast_random_seed(seed);
   ResetSkillsToDefault();
   InitWeaponSelect(SUBMOD_HLDM);

   for (int i = 0; i < 32; i++)
   {
      weapon_defs[i].iAmmo1 = sim_ammo_index(i);
      weapon_defs[i].iAmmo2 = -1;
   }
   for (int i = 0; weapon_select[i].iId; i++)
      safe_strcopy(weapon_defs[weapon_select[i].iId].szClassname, sizeof(weapon_defs[0].szClassname), weapon_select[i].weapon_name);
   safe_strcopy(weapon_defs[VALVE_WEAPON_TRIPMINE].szClassname, sizeof(weapon_defs[0].szClassname), "weapon_tripmine");

   gpGamedllFuncs->dllapi_table->pfnCmdStart = sim_cmd_start;

   bot_trace_level = BOT_TRACE_OFF;
   if (getenv("SCENARIO_TRACE") != NULL && atoi(getenv("SCENARIO_TRACE")) != 0)
   {
      bot_trace_level = BOT_TRACE_LOG;
      g_engfuncs.pfnAlertMessage = print_trace;
   }

   g_waypoint_paths = TRUE;
   goal_radius = 100;
}

static void add_waypoint(int index, float x, float y, float z, int flags = 0)
{
   waypoints[index].origin = Vector(x, y, z);
   waypoints[index].flags = flags;
   num_waypoints = MAX(num_waypoints, index + 1);
}

static void add_path(int from, int to)
{
   WaypointAddPath(from, to);
   WaypointAddPath(to, from);
}

// Bot wants the health kit, as it does not have full health
static void set_goal(int index)
{
   v_goal = waypoints[index].origin;
   waypoints[index].flags |= W_FL_HEALTH;

   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "item_healthkit");
   e->v.origin = v_goal - Vector(0, 0, (waypoints[index].flags & W_FL_CROUCH) ? 12 : 30);
}

// Bot joins as dead and spawns by pressing fire
static void start_bot(const Vector &v_spawn, qboolean random_moves = FALSE)
{
   WaypointRouteInit(TRUE);
   while (WaypointSlowFloyds() != -1) {}
   while (!JumpLinksThink(UTIL_GetSecs() + 10)) {}
   for (int i = 0; i < num_waypoints; i++)
      CampSpotsThink(UTIL_GetSecs() + 10);

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].snipe_frequency = skill_settings[i].camp_frequency = 0;
      skill_settings[i].can_longjump = skill_settings[i].can_taujump = TRUE;
      skill_settings[i].route_longjump_frequency = skill_settings[i].route_taujump_frequency = 100;
      skill_settings[i].route_jump_frequency = 100;

      if (random_moves)
         continue;

      skill_settings[i].normal_strafe = 0;
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].random_jump_frequency = skill_settings[i].random_longjump_frequency = 0;
   }

   bot.is_used = TRUE;
   bot.pEdict = bot_edict;
   bot.bot_skill = 0;
   bot.weapon_skill = 1;
   bot.camp_waypoint = -1;
   bot.need_to_initialize = TRUE;
   bot.f_bot_chat_time = gpGlobals->time;
   sim_add_enemy();
   sim_player(bot_edict).v_spawn = v_spawn;
   sim_kill(bot_edict);
   bot_edict->v.yaw_speed = 250;
   bot_edict->v.pitch_speed = 270;
}

// Bot takes the place of enemy. It does not have weapons to use.
static void start_second_bot(const Vector &v_spawn)
{
   bot_t &second = bots[1];

   second.is_used = TRUE;
   second.pEdict = enemy_edict;
   second.bot_skill = 0;
   second.weapon_skill = 1;
   second.camp_waypoint = -1;
   second.need_to_initialize = TRUE;
   second.f_bot_chat_time = gpGlobals->time;
   sim_player(enemy_edict).v_spawn = v_spawn;
   sim_kill(enemy_edict);
   enemy_edict->v.yaw_speed = 250;
   enemy_edict->v.pitch_speed = 270;
}

// ============================================================
// Running
// ============================================================

static qboolean run_until(qboolean (*done)(void), float seconds)
{
   for (float end = gpGlobals->time + seconds; gpGlobals->time < end; )
   {
      sim_frame();
      if (done())
         return TRUE;
   }
   return FALSE;
}

static void run_for(float seconds)
{
   for (float end = gpGlobals->time + seconds; gpGlobals->time < end; )
      sim_frame();
}

static qboolean is_alive(void) { return bot_edict->v.deadflag == DEAD_NO; }
static qboolean is_at_goal(void)
{
   Vector v_away = bot_edict->v.origin - v_goal;
   return is_alive() && fabs(v_away.z) < 60 && v_away.Make2D().Length() < goal_radius;
}
static qboolean is_flying(void) { return bot.jump_state == JUMP_FLYING; }
static qboolean is_running_up(void) { return bot.jump_state == JUMP_RUN_UP; }
static qboolean is_past_launch(void) { return bot_edict->v.origin.x > bot.jump_link.v_launch.x + 24; }
static qboolean is_not_jumping(void) { return bot.jump_state == JUMP_NONE; }
static qboolean is_enemy_dead(void) { return enemy_edict->v.deadflag != DEAD_NO; }
static qboolean is_on_ladder(void) { return bot_edict->v.movetype == MOVETYPE_FLY; }
static qboolean is_off_ladder(void) { return !is_on_ladder(); }
static qboolean is_deploying(void) { return bot.f_tripmine_deploy_end > 0 && bot.current_weapon.iId == VALVE_WEAPON_TRIPMINE; }
static qboolean is_charging(void) { return sim_player(bot_edict).gauss_start > 0; }
static qboolean is_waiting_for_lift(void) { return BotIsHoldingForLift(bot) && bot_edict->v.groundentity != sim_lift.pEdict; }
static qboolean is_riding(void) { return bot_edict->v.groundentity == sim_lift.pEdict && sim_lift.pEdict->v.velocity.z > 0; }
static qboolean is_camping(void) { return BotIsHoldingCampPlace(bot); }

// Nothing is left from the life before
static qboolean is_clean_after_death(void)
{
   return bot.jump_state == JUMP_NONE && !BotIsCamping(bot) && !BotIsHoldingForLift(bot) && !is_charging() &&
      bot.pLiftControl == NULL && bot.f_gauss_charge_start <= 0 && bot.f_gauss_hold_time <= 0 && bot.f_secondary_charging <= 0 && bot.f_tripmine_deploy_end <= 0 &&
      bot.f_longjump_time <= gpGlobals->time && !bot.b_longjump_do_jump && bot.pBotEnemy == NULL;
}

// Dies now, spawns and gets to the goal
static qboolean dies_and_reaches_goal(void)
{
   sim_kill(bot_edict);
   sim_frame();
   if (!is_clean_after_death() || !run_until(is_alive, 10) || !is_clean_after_death())
      return FALSE;
   return run_until(is_at_goal, 40);
}

// ============================================================
// Traces and friction of the imitated engine
// ============================================================

static int test_box_traces(void)
{
   TraceResult tr;

   for (int order = 0; order < 2; order++)
   {
      TEST("box world: surface that stops the trace first is hit");
      sim_reset();
      edict_t *pWall = mock_alloc_edict();
      pWall->v.solid = SOLID_BSP;
      for (int i = 0; i < 2; i++)
      {
         if (i != order)
            add_box(-100, -100, -10, 100, 100, 0);
         else
         {
            box_edicts[num_boxes] = pWall;
            add_box(50, -100, 0, 60, 100, 100);
         }
      }

      // reaches the wall at 0.5 and would reach floor at 0.505, but gets too near to floor before the wall
      UTIL_TraceLine(Vector(0, 0, 0.505f), Vector(100, 0, -0.495f), ignore_monsters, NULL, &tr);
      ASSERT_PTR_EQ(tr.pHit, &mock_edicts[0]);
      ASSERT_FLOAT(tr.vecPlaneNormal.z, 1);
      ASSERT_FLOAT_NEAR(tr.flFraction, 0.505f - TRACE_EPSILON, 0.001f);
      PASS();
   }

   TEST("box world: trace that starts in solid");
   sim_reset();
   add_box(-100, -100, -100, 0, 100, 100);
   add_box(200, -100, -100, 300, 100, 100);
   UTIL_TraceLine(Vector(-50, 0, 0), Vector(-10, 0, 0), ignore_monsters, NULL, &tr);
   ASSERT_TRUE(tr.fStartSolid && tr.fAllSolid);
   ASSERT_FLOAT(tr.flFraction, 1);
   ASSERT_PTR_EQ(tr.pHit, &mock_edicts[0]);

   UTIL_TraceLine(Vector(-50, 0, 0), Vector(50, 0, 0), ignore_monsters, NULL, &tr);
   ASSERT_TRUE(tr.fStartSolid && !tr.fAllSolid);
   ASSERT_FLOAT(tr.flFraction, 1);

   UTIL_TraceLine(Vector(-50, 0, 0), Vector(250, 0, 0), ignore_monsters, NULL, &tr);
   ASSERT_TRUE(tr.fStartSolid && !tr.fAllSolid);
   ASSERT_FLOAT_NEAR(tr.vecEndPos.x, 200, 0.1f);

   // surface that was hit before the solid is forgotten
   sim_reset();
   add_box(-30, -100, -100, -20, 100, 100);
   add_box(-100, -100, -100, 0, 100, 100);
   UTIL_TraceLine(Vector(-50, 0, 0), Vector(-10, 0, 0), ignore_monsters, NULL, &tr);
   ASSERT_TRUE(tr.fStartSolid && tr.fAllSolid);
   ASSERT_FLOAT(tr.flFraction, 1);
   ASSERT_VEC(tr.vecPlaneNormal, 0, 0, 0);

   // movement of player stays there
   sim_trace_player(bot_edict, Vector(-50, 0, 0), Vector(50, 0, 0), tr);
   ASSERT_FLOAT(tr.flFraction, 0);
   ASSERT_VEC(tr.vecEndPos, -50, 0, 0);
   PASS();

   return 0;
}

static int test_edge_friction(void)
{
   static const struct { float x, floor_z, friction; } places[] =
   {
      { -20, -1000, 1 },
      { -1, -1000, 1 },   // the point ahead is over the drop already
      { 1, -1000, SIM_EDGE_FRICTION },
      { 1, -60, 1 },      // floor below is near enough for the hull
   };

   for (const auto &place : places)
   {
      TEST("friction: more when center of player is past the edge");
      sim_reset();
      add_box(-500, -500, -10, 0, 500, 0);
      add_box(0, -500, place.floor_z - 10, 500, 500, place.floor_z);
      sim_set_hull(bot_edict, FALSE);
      bot_edict->v.origin = Vector(place.x, 0, 36.03f);
      bot_edict->v.velocity = Vector(300, 0, 0);
      sim_friction(bot_edict, 0.01f);
      ASSERT_FLOAT_NEAR(bot_edict->v.velocity.x, 300 - 300 * SIM_FRICTION * place.friction * 0.01f, 0.01f);
      PASS();
   }

   return 0;
}

// ============================================================
// Two platforms, bridge between them is far from the straight way over the gap
// ============================================================

#define GAP 350.0f

static void setup_gap_width(int seed, float gap)
{
   setup_world(seed);
   sim_longjump = TRUE;

   add_box(-700, -300, -64, 0, 1500, 0);
   add_box(0, 1100, -64, gap, 1500, 0);
   add_box(gap, -300, -64, gap + 700, 1500, 0);
   add_box(-2000, -2000, -1100, 4000, 3000, -1000);

   // walls beside the gap, open at the straight way and at the bridge
   add_box(-20, 150, 0, 0, 1110, 300);
   add_box(gap, 150, 0, gap + 20, 1110, 300);

   // to the launch place and from the landing place
   add_waypoint(0, -500, 0, 36);
   add_waypoint(1, -100, 0, 36);
   add_waypoint(2, gap + 100, 0, 36);
   add_waypoint(3, gap + 500, 0, 36);
   add_path(0, 1);
   add_path(2, 3);

   // over the bridge, without sharp turns
   add_waypoint(4, -500, 350, 36);
   add_waypoint(5, -500, 700, 36);
   add_waypoint(6, -450, 1000, 36);
   add_waypoint(7, -250, 1230, 36);
   add_waypoint(8, 0, 1300, 36);
   add_waypoint(9, gap, 1300, 36);
   add_waypoint(10, gap + 250, 1230, 36);
   add_waypoint(11, gap + 450, 1000, 36);
   add_waypoint(12, gap + 500, 700, 36);
   add_waypoint(13, gap + 500, 350, 36);
   add_path(0, 4);
   for (int i = 4; i < 13; i++)
      add_path(i, i + 1);
   add_path(13, 3);
   set_goal(3);
}

static void setup_gap(int seed)
{
   setup_gap_width(seed, GAP);
}

static qboolean is_over_gap(void) { return bot_edict->v.origin.x > 0; }
static qboolean is_near_jump(void) { return bot.jump_state == JUMP_RUN && bot_edict->v.origin.x > bot.jump_link.v_launch.x - 40; }

static qboolean is_getting_ready(void) { return bot.jump_state == JUMP_RUN_UP; }

static void setup_narrow_gap(int seed)
{
   setup_gap_width(seed, 130);
   sim_longjump = FALSE;
}

static int test_narrow_gap(void)
{
   static const int rates[] = { 60, 30, 20 };

   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (int rate : rates)
      {
         TEST("narrow gap: bot jumps over it without long jump");
         setup_narrow_gap(seed);
         set_frame_rate(rate);
         start_bot(Vector(-500, 0, 40));
         ASSERT_TRUE(run_until(is_at_goal, 12));
         ASSERT_INT(bot.stats.runjumps, 1);
         ASSERT_INT(bot.stats.jumps + bot.stats.runjumps_failed, 0);
         ASSERT_INT(sim_player(bot_edict).spawns, 1);
         PASS();
      }

      TEST("narrow gap: too low frame rate, bot uses the bridge");
      setup_narrow_gap(seed);
      set_frame_rate(15);
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_at_goal, 60));
      ASSERT_INT(bot.stats.runjumps + bot.stats.runjumps_failed, 0);
      PASS();

      TEST("narrow gap: frequency 0, bot uses the bridge");
      setup_narrow_gap(seed);
      start_bot(Vector(-500, 0, 40));
      skill_settings[0].route_jump_frequency = 0;
      ASSERT_TRUE(run_until(is_at_goal, 60));
      ASSERT_INT(bot.stats.runjumps + bot.stats.runjumps_failed, 0);
      PASS();

      TEST("narrow gap: too wide for normal jump, bot uses the bridge");
      setup_gap_width(seed, 200);
      sim_longjump = FALSE;
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_at_goal, 60));
      ASSERT_INT(bot.stats.runjumps + bot.stats.runjumps_failed, 0);
      PASS();

      for (int rate : rates)
      {
         TEST("narrow gap: only little wider than the bot");
         setup_gap_width(seed, 34 + seed % 10);
         sim_longjump = FALSE;
         set_frame_rate(rate);
         start_bot(Vector(-500, 0, 40));
         ASSERT_TRUE(run_until(is_at_goal, 60));
         ASSERT_INT(sim_player(bot_edict).spawns, 1);
         PASS();
      }

      TEST("narrow gap: way is free just when time runs out");
      for (int i = 0; i < 8; i++)
      {
         setup_narrow_gap(seed);
         set_frame_rate(100);
         start_bot(Vector(-500, 0, 40));
         ASSERT_TRUE(run_until(is_getting_ready, 20));
         add_box(50, -40, -20, 80, 40, 100);
         run_for(3.4f + i * 0.1f);
         num_boxes--;
         ASSERT_TRUE(run_until(is_at_goal, 60));
         ASSERT_INT(sim_player(bot_edict).spawns, 1);
      }
      PASS();

      TEST("narrow gap: enemy is seen just before the jump");
      setup_narrow_gap(seed);
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_near_jump, 20));
      sim_move_enemy(Vector(130 + 500, 100 - seed * 20, 36));
      ASSERT_TRUE(run_until(is_over_gap, 6));
      ASSERT_TRUE(run_until(is_not_jumping, 4));
      ASSERT_INT(bot.stats.runjumps, 1);
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();
   }
   return 0;
}

static int test_gap_basic(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("gap: bot jumps over it to the goal");
      setup_gap(seed);
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_at_goal, 20));
      ASSERT_INT(bot.stats.jumps, 1);
      PASS();

      TEST("gap: bot without long jump uses the bridge");
      setup_gap(seed);
      sim_longjump = FALSE;
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_at_goal, 60));
      ASSERT_INT(bot.stats.jumps + bot.stats.jumps_failed, 0);
      PASS();
   }
   return 0;
}

static int test_fast_run_up(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("gap: bot comes too fast to the launch place");
      setup_gap(seed);
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_running_up, 20));
      bot_edict->v.origin = Vector(-20, seed % 5 * 4 - 8, 36);
      bot_edict->v.velocity = Vector(300, 0, 0);
      bot_edict->v.v_angle.y = 22;   // not able to jump right away
      sim_link(bot_edict);
      ASSERT_TRUE(run_until(is_past_launch, 1));
      ASSERT_TRUE(is_running_up());
      ASSERT_TRUE(run_until(is_at_goal, 20));
      ASSERT_INT(bot.stats.jumps, 1);
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();

      TEST("gap: bot comes from the side of the launch place");
      setup_gap(seed);
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_running_up, 20));
      bot_edict->v.origin = Vector(-90, (seed & 1) ? -75 : 75, 36);
      bot_edict->v.velocity = Vector(200, 0, 0);
      sim_link(bot_edict);
      ASSERT_TRUE(run_until(is_at_goal, 20));
      ASSERT_INT(bot.stats.jumps, 1);
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();
   }
   return 0;
}

static int test_enemy_lost_in_air(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("gap: enemy lost during the jump, continues after landing");
      setup_gap(seed);
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_flying, 20));
      sim_move_enemy(Vector(GAP + 600, 200, 36));
      run_for(0.3f);
      ASSERT_PTR_EQ(bot.pBotEnemy, enemy_edict);
      sim_kill(enemy_edict);
      ASSERT_TRUE(run_until(is_not_jumping, 5));
      ASSERT_TRUE(bot_edict->v.origin.x > GAP);
      ASSERT_TRUE(bot.curr_waypoint_index >= 0 && bot.curr_waypoint_index < num_waypoints);
      ASSERT_TRUE(waypoints[bot.curr_waypoint_index].origin.x > GAP);
      ASSERT_TRUE(run_until(is_at_goal, 10));
      ASSERT_INT(bot.stats.jumps, 1);
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();
   }
   return 0;
}

static int test_mine_near_launch(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("gap: own tripmine near the launch place, uses the bridge");
      setup_gap(seed);
      start_bot(Vector(-500, 0, 40));

      edict_t *pMine = mock_alloc_edict();
      mock_set_classname(pMine, "monster_tripmine");
      pMine->v.origin = Vector(-50, -150, 50);
      pMine->v.owner = bot_edict;
      bot.own_tripmines[0].pEdict = pMine;
      bot.own_tripmines[0].v_origin = pMine->v.origin;
      bot.own_tripmines[0].v_end = Vector(-50, -300, 50);
      bot.own_tripmines[0].f_time = gpGlobals->time - 10;

      ASSERT_TRUE(run_until(is_at_goal, 60));
      ASSERT_INT(bot.stats.jumps, 0);
      ASSERT_INT(bot.stats.jumps_failed, 0);
      PASS();
   }
   return 0;
}

// ============================================================
// Two rooms, teleport from the first to the second
// ============================================================

static edict_t *trap;   // second teleport, moved to where bot is

static edict_t *add_teleport(const Vector &v_min, const Vector &v_max)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "trigger_teleport");
   e->v.target = sim_string("dest");
   e->v.solid = SOLID_TRIGGER;
   e->v.absmin = v_min;
   e->v.absmax = v_max;
   return e;
}

static void spring_trap(void)
{
   trap->v.absmin = bot_edict->v.absmin;
   trap->v.absmax = bot_edict->v.absmax;
   sim_frame();
   trap->v.absmin = trap->v.absmax = Vector(0, 0, -3000);
}

static qboolean is_in_second_room(void) { return bot_edict->v.origin.x > 2000; }

static void setup_teleport_rooms(int seed)
{
   setup_world(seed);

   // two corridors
   add_box(-200, -200, -64, 1500, 200, 0);
   add_box(-200, -220, 0, 1500, -100, 600);
   add_box(-200, 100, 0, 1500, 220, 600);
   add_box(-220, -200, 0, -200, 200, 600);
   add_box(1500, -200, -64, 1520, 200, 600);
   add_box(2000, -200, -64, 4000, 200, 0);
   add_box(2000, -220, 0, 4000, -100, 600);
   add_box(2000, 100, 0, 4000, 220, 600);
   add_box(1980, -200, 0, 2000, 200, 600);
   add_box(4000, -200, 0, 4020, 200, 600);

   edict_t *pDest = mock_alloc_edict();
   mock_set_classname(pDest, "info_teleport_destination");
   pDest->v.targetname = sim_string("dest");
   pDest->v.origin = Vector(2200, 0, 0);
   add_teleport(Vector(1400, -100, 0), Vector(1500, 100, 100));
   trap = add_teleport(Vector(0, 0, -3000), Vector(0, 0, -3000));
   TeleportsFind();

   for (int i = 0; i < 5; i++)
      add_waypoint(i, i * 300, 0, 36);
   add_waypoint(5, 1450, 0, 36, W_FL_TELEPORT);
   add_waypoint(6, 2200, 0, 36);
   add_waypoint(7, 2600, 0, 36);
   add_waypoint(8, 3000, 0, 36);
   add_waypoint(9, 3400, 0, 36);
   for (int i = 0; i < 4; i++)
      add_path(i, i + 1);
   WaypointAddPath(4, 5);
   WaypointAddPath(5, 6);
   for (int i = 6; i < 9; i++)
      add_path(i, i + 1);
   set_goal(9);
}

static int test_teleport_basic(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("teleport: bot goes through it to the goal");
      setup_teleport_rooms(seed);
      start_bot(Vector(0, 0, 37));
      ASSERT_TRUE(run_until(is_at_goal, 30));
      ASSERT_INT(bot.stats.teleports, 1);
      ASSERT_INT(bot.stats.teleports_failed, 0);
      PASS();
   }
   return 0;
}

static int test_teleported_with_tripmine(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("teleport: while placing a tripmine");
      setup_teleport_rooms(seed);
      sim_weapons |= 1u << VALVE_WEAPON_TRIPMINE;
      start_bot(Vector(0, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot.f_tripmine_search_time = 0;   // no need to wait after spawn
      ASSERT_TRUE(run_until(is_deploying, 10));
      ASSERT_INT(sim_player(bot_edict).mines, 0);
      spring_trap();
      ASSERT_TRUE(is_in_second_room());
      sim_frame();
      ASSERT_FALSE(bot.f_tripmine_deploy_end > 0);
      ASSERT_TRUE(run_until(is_at_goal, 20));
      ASSERT_INT(sim_player(bot_edict).mines, 0);
      ASSERT_TRUE(bot.current_weapon.iId != VALVE_WEAPON_TRIPMINE);
      PASS();
   }
   return 0;
}

// ============================================================
// High platform that is reached with gauss, or by a long way
// ============================================================

#define LEDGE 200.0f

static void setup_ledge(int seed)
{
   setup_world(seed);
   sim_weapons |= 1u << VALVE_WEAPON_GAUSS;

   add_box(-700, -200, -64, 1000, 200, 0);
   add_box(400, -200, 0, 1000, 200, LEDGE);
   add_box(-700, -220, -64, 1000, -200, 800);
   add_box(-700, 200, -64, 1000, 220, 800);
   add_box(-720, -200, -64, -700, 200, 800);
   add_box(1000, -200, -64, 1020, 200, 800);

   add_waypoint(0, -500, 0, 36);
   add_waypoint(1, -180, 0, 36);
   add_waypoint(2, 150, 0, 36);
   add_waypoint(3, 480, 0, LEDGE + 36);
   add_waypoint(4, 850, 0, LEDGE + 36);
   add_path(0, 1);
   add_path(1, 2);
   add_path(3, 4);
   WaypointAddPath(3, 2);

   // long way, outside of the room
   add_waypoint(5, -500, 380, 36);
   add_waypoint(6, -500, 760, 36);
   add_waypoint(7, -120, 760, 36);
   add_waypoint(8, 260, 760, 36);
   add_waypoint(9, 420, 560, LEDGE / 2 + 36);
   add_waypoint(10, 550, 380, LEDGE + 36);
   WaypointAddPath(0, 5);
   for (int i = 5; i < 10; i++)
      WaypointAddPath(i, i + 1);
   WaypointAddPath(10, 3);
   set_goal(4);

   edict_t *pDest = mock_alloc_edict();
   mock_set_classname(pDest, "info_teleport_destination");
   pDest->v.targetname = sim_string("dest");
   pDest->v.origin = Vector(550, 0, LEDGE);
   trap = add_teleport(Vector(0, 0, -3000), Vector(0, 0, -3000));
   TeleportsFind();
}

static int test_gauss_jump(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("ledge: bot jumps there with gauss");
      setup_ledge(seed);
      start_bot(Vector(-500, 0, 37));
      ASSERT_TRUE(run_until(is_at_goal, 15));
      ASSERT_INT(bot.stats.jumps, 1);
      ASSERT_INT(sim_player(bot_edict).shots, 1);
      PASS();

      TEST("ledge: teleported while charging gauss");
      setup_ledge(seed);
      start_bot(Vector(-500, 0, 37));
      ASSERT_TRUE(run_until(is_charging, 20));
      ASSERT_TRUE(bot.jump_state != JUMP_NONE);
      run_for(0.2f);
      spring_trap();
      ASSERT_TRUE(bot_edict->v.origin.z > LEDGE);
      sim_frame();
      ASSERT_INT(bot.jump_state, JUMP_NONE);
      ASSERT_TRUE(run_until(is_at_goal, 10));
      ASSERT_FALSE(is_charging());
      ASSERT_INT(bot.stats.jumps, 0);
      ASSERT_INT(bot.stats.jumps_failed, 0);
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();

      TEST("ledge: dies while charging gauss");
      setup_ledge(seed);
      start_bot(Vector(-500, 0, 37));
      ASSERT_TRUE(run_until(is_charging, 20));
      ASSERT_TRUE(dies_and_reaches_goal());
      PASS();
   }
   return 0;
}

// ============================================================
// Satchel is detonated while bot wants to jump with gauss
// ============================================================

static qboolean has_detonated(void) { return sim_player(bot_edict).detonations > 0; }
static qboolean has_forgotten_satchels(void) { return bot.f_satchel_detonate_time <= 0; }
static qboolean is_detonating(void) { return bot.b_satchel_detonating; }
static qboolean is_not_detonating(void) { return !bot.b_satchel_detonating; }
static qboolean is_using_other_weapon(void) { return bot.current_weapon.iId != VALVE_WEAPON_SATCHEL && (bot_edict->v.button & (IN_ATTACK | IN_ATTACK2)); }
static qboolean is_satchel_ready(void) { return sim_player(bot_edict).satchel_state == 0; }

// As if bot had thrown it before
static void deploy_satchel(const Vector &v_origin, float time_left)
{
   sim_throw_satchel(bot);

   edict_t *pSatchel = UTIL_FindEntityByClassname(NULL, "monster_satchel");
   pSatchel->v.origin = v_origin;
   bot.f_satchel_detonate_time = gpGlobals->time + time_left;
   bot.f_satchel_check_time = gpGlobals->time;
}

static int test_satchel_deadline_in_jump(void)
{
   static qboolean (*const moments[])(void) = { is_alive, is_running_up, is_charging, is_flying };

   for (int seed = 0; seed < SEEDS; seed++)
      for (int i = 0; i < 4; i++)
      {
         TEST("ledge: satchel deadline before and during gauss jump");
         setup_ledge(seed);
         sim_weapons |= 1u << VALVE_WEAPON_SATCHEL;
         start_bot(Vector(-500, 0, 37));
         ASSERT_TRUE(run_until(moments[i], 20));
         deploy_satchel(Vector(0, -600, 10), 0);
         ASSERT_TRUE(run_until(has_detonated, 4));
         if (moments[i] == is_charging)
            ASSERT_INT(sim_player(bot_edict).shots, 1);   // jump is ready sooner
         ASSERT_TRUE(run_until(is_satchel_ready, 2));
         ASSERT_TRUE(run_until(is_at_goal, 15));
         ASSERT_INT(bot.stats.jumps, 1);
         ASSERT_INT(bot.stats.jumps_failed, 0);
         ASSERT_INT(sim_player(bot_edict).shots, 1);
         ASSERT_INT(sim_player(bot_edict).satchels_thrown, 1);
         ASSERT_INT(sim_player(bot_edict).spawns, 1);
         PASS();
      }
   return 0;
}

static int test_satchel_and_waiting_jump(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
      for (int i = 0; i < 4; i++)
      {
         TEST("ledge: waiting for detonation is not a failed jump");
         setup_ledge(seed);
         sim_weapons |= 1u << VALVE_WEAPON_SATCHEL;
         start_bot(Vector(-500, 0, 37));
         ASSERT_TRUE(run_until(is_charging, 20));
         sim_broken_satchels = TRUE;
         run_for(0.15f * i);
         bot.f_jump_state_time -= 1.0f;   // slow start
         ASSERT_TRUE(is_charging());
         sim_move_enemy(Vector(0, -700, 36));
         deploy_satchel(Vector(0, -600, 10), 30);
         ASSERT_TRUE(run_until(is_detonating, 0.1f));
         ASSERT_TRUE(run_until(is_at_goal, 20));
         ASSERT_INT(bot.stats.jumps, 1);
         ASSERT_INT(bot.stats.jumps_failed, 0);
         PASS();
      }
   return 0;
}

static int test_satchel_enemy_when_charging(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("ledge: enemy at satchel is not ignored when charging");
      setup_ledge(seed);
      sim_weapons |= 1u << VALVE_WEAPON_SATCHEL;
      start_bot(Vector(-500, 0, 37));
      ASSERT_TRUE(run_until(is_charging, 20));
      sim_move_enemy(Vector(0, -700, 36));
      deploy_satchel(Vector(0, -600, 10), 0);
      ASSERT_TRUE(run_until(has_detonated, 1));
      ASSERT_INT(sim_player(bot_edict).shots, 0);
      ASSERT_TRUE(enemy_edict->v.health < 100);
      PASS();
   }
   return 0;
}

// Enemy is far away beside the satchel
static qboolean start_with_enemy_at_satchel(int seed)
{
   setup_world(seed);
   sim_weapons |= (1u << VALVE_WEAPON_GAUSS) | (1u << VALVE_WEAPON_SATCHEL);
   add_box(-2500, -600, -64, 2500, 600, 0);
   for (int i = 0; i < 6; i++)
   {
      add_waypoint(i, 300 * i - 1500, 0, 36);
      if (i > 0)
         add_path(i - 1, i);
   }
   start_bot(Vector(-1200, 0, 37));
   if (!run_until(is_alive, 10))
      return FALSE;

   // bots do not attack right after spawn
   run_for(2.5f);
   sim_move_enemy(Vector(bot_edict->v.origin.x + 1400, 0, 36));
   deploy_satchel(enemy_edict->v.origin + Vector(50, 50, -30), 30);
   return TRUE;
}

static qboolean run_until_with_enemy(qboolean (*done)(void), float seconds)
{
   for (float end = gpGlobals->time + seconds; gpGlobals->time < end; )
   {
      enemy_edict->v.health = 100;
      sim_frame();
      if (done())
         return TRUE;
   }
   return FALSE;
}

static int test_satchel_and_combat_gaussjump(void)
{
   for (int seed = 0; seed < 4 * SEEDS; seed++)
   {
      TEST("enemy at satchel: detonated before gauss jump to enemy");
      ASSERT_TRUE(start_with_enemy_at_satchel(seed));
      bot.f_satchel_check_time += 0.05f * seed;
      ASSERT_TRUE(run_until_with_enemy(has_detonated, 3.5f));
      ASSERT_TRUE(enemy_edict->v.health < 100);
      ASSERT_TRUE(run_until_with_enemy(is_satchel_ready, 2));
      ASSERT_INT(sim_player(bot_edict).satchels_thrown, 1);
      PASS();
   }
   return 0;
}


static int test_satchel_and_held_gauss(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("ledge: charge of interrupted jump does not throw satchel");
      setup_ledge(seed);
      sim_weapons |= 1u << VALVE_WEAPON_SATCHEL;
      start_bot(Vector(-500, 0, 37));
      ASSERT_TRUE(run_until(is_charging, 20));
      run_for(0.1f);
      ASSERT_TRUE(is_charging());
      sim_move_enemy(Vector(-500, 0, 36));
      bot.f_grenade_found_time = gpGlobals->time;
      deploy_satchel(Vector(-550, 50, 10), 30);
      ASSERT_TRUE(run_until_with_enemy(has_detonated, 1));
      ASSERT_INT(sim_player(bot_edict).satchels_thrown, 1);
      PASS();
   }
   return 0;
}

static qboolean is_holding_charge(void) { return bot.f_gauss_hold_time > gpGlobals->time && bot.f_secondary_charging > 0; }

static int test_satchel_after_held_gauss(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("ledge: held charge does not throw satchel");
      setup_ledge(seed);
      sim_weapons |= 1u << VALVE_WEAPON_SATCHEL;
      start_bot(Vector(-500, 0, 37));
      ASSERT_TRUE(run_until(is_charging, 20));
      run_for(0.1f);
      bot.f_grenade_found_time = gpGlobals->time;
      ASSERT_TRUE(run_until(is_holding_charge, 1));
      sim_move_enemy(Vector(-500, 0, 36));
      deploy_satchel(Vector(-550, 50, 10), 30);
      ASSERT_TRUE(run_until_with_enemy(has_detonated, 1));
      ASSERT_INT(sim_player(bot_edict).satchels_thrown, 1);
      PASS();
   }
   return 0;
}

static int test_broken_satchel(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("enemy at satchel that does not explode: bot gives up");
      ASSERT_TRUE(start_with_enemy_at_satchel(seed));
      sim_broken_satchels = TRUE;
      ASSERT_TRUE(run_until_with_enemy(is_detonating, 5));
      ASSERT_TRUE(run_until_with_enemy(is_not_detonating, 3));
      ASSERT_FALSE(has_forgotten_satchels());
      ASSERT_TRUE(run_until_with_enemy(is_using_other_weapon, 3));
      ASSERT_TRUE(run_until_with_enemy(is_detonating, 5));
      ASSERT_TRUE(run_until_with_enemy(has_forgotten_satchels, 60));
      PASS();

      TEST("satchel explodes at the second try");
      ASSERT_TRUE(start_with_enemy_at_satchel(seed));
      sim_broken_satchels = TRUE;
      ASSERT_TRUE(run_until_with_enemy(is_detonating, 5));
      ASSERT_TRUE(run_until_with_enemy(is_not_detonating, 3));
      sim_broken_satchels = FALSE;
      sim_player(bot_edict).satchel_state = 1;
      ASSERT_TRUE(run_until_with_enemy(has_detonated, 6));
      PASS();
   }
   return 0;
}

static qboolean is_glock_selected(void) { return bot.current_weapon.iId == VALVE_WEAPON_GLOCK; }

static int test_satchel_and_shot_tripmine(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("tripmine is shot after satchel, bot does not turn away");
      setup_world(seed);
      sim_weapons |= (1u << VALVE_WEAPON_SATCHEL) | (1u << VALVE_WEAPON_GLOCK);
      add_box(-2500, -600, -64, 2500, 600, 0);
      start_bot(Vector(-1200, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      deploy_satchel(bot_edict->v.origin + Vector(0, -400, -26), 0);
      ASSERT_TRUE(run_until(has_detonated, 4));

      edict_t *pMine = mock_alloc_edict();
      mock_set_classname(pMine, "monster_tripmine");
      pMine->v.origin = bot_edict->v.origin + UTIL_AnglesToForward(Vector(0, bot_edict->v.v_angle.y, 0)) * 500;
      ASSERT_TRUE(run_until(is_glock_selected, 2));
      ASSERT_INT(sim_player(bot_edict).satchel_state, 0);
      PASS();
   }
   return 0;
}

// ============================================================
// Upper floor that is left by walking off its edge, or by long stairs
// ============================================================

static qboolean is_running_to_edge(void) { return bot.jump_state == JUMP_RUN; }
static qboolean is_near_edge(void) { return is_running_to_edge() && bot_edict->v.origin.x > -45; }
static qboolean is_past_edge(void) { return bot_edict->v.origin.x > 0 && bot_edict->v.origin.z < 100; }

static void setup_drop(int seed, float height)
{
   setup_world(seed);

   add_box(-700, -300, -64, 0, 300, height);
   add_box(0, -300, -64, 900, 1500, 0);
   add_box(-20, 150, height, 0, 300, 600);
   add_box(-400, 300, -64, 0, 700, 600);
   add_box(-700, 1100, -64, 0, 1500, 600);
   add_box(900, -300, -64, 920, 1500, 600);
   add_box(-720, -300, -64, -700, 1500, 600);
   add_box(-720, -320, -64, 920, -300, 600);
   add_box(-720, 1500, -64, 920, 1520, 600);

   add_waypoint(0, -500, 0, height + 36);
   add_waypoint(1, -150, 0, height + 36);
   add_waypoint(2, 200, 0, 36);
   add_waypoint(3, 600, 0, 36);
   add_path(0, 1);
   add_path(2, 3);

   // stairs are outside of the rooms
   const int steps = (int)ceilf(height / 16);
   add_box(-700, 300, -64, -400, 1100, height);
   add_box(-400, 700, -64, 0, 1100, 0);
   for (int i = 0; i < steps; i++)
      add_box(-400 + i * 40, 900, 0, -360 + i * 40, 1100, height - i * 16);

   const Vector v_stairs[] = {
      Vector(-550, 330, height + 36), Vector(-550, 660, height + 36), Vector(-530, 980, height + 36), Vector(-420, 1000, height + 36),
      Vector(-400 + steps * 20, 1000, height / 2 + 44), Vector(MAX(0, steps * 40 - 380), 1000, 36), Vector(330, 1000, 36), Vector(560, 800, 36),
      Vector(600, 500, 36), Vector(600, 250, 36) };
   const int num_stairs = sizeof(v_stairs) / sizeof(v_stairs[0]);
   for (int i = 0; i < num_stairs; i++)
   {
      add_waypoint(4 + i, v_stairs[i].x, v_stairs[i].y, v_stairs[i].z);
      add_path(i ? 3 + i : 0, 4 + i);
   }
   add_path(3 + num_stairs, 3);
   set_goal(3);
}

static qboolean is_heading_to_launch(void) { return is_alive() && bot.curr_waypoint_index == 1 && bot_edict->v.origin.x > -330; }

static void add_own_mine(const Vector &v_origin, const Vector &v_end)
{
   edict_t *pMine = mock_alloc_edict();

   mock_set_classname(pMine, "monster_tripmine");
   pMine->v.origin = v_origin;
   pMine->v.owner = bot_edict;
   bot.own_tripmines[0].pEdict = pMine;
   bot.own_tripmines[0].v_origin = v_origin;
   bot.own_tripmines[0].v_end = v_end;
   bot.own_tripmines[0].f_time = gpGlobals->time - 10;
}

static int test_drop(void)
{
   static const float heights[] = { 48, 160, 190 };
   static const int rates[] = { 60, 30, 20 };

   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (float height : heights)
      {
         for (int rate : rates)
         {
            TEST("drop: bot walks off the ledge to the goal");
            setup_drop(seed, height);
            set_frame_rate(rate);
            start_bot(Vector(-500, 0, height + 37));
            ASSERT_TRUE(run_until(is_alive, 10));
            const float health = bot_edict->v.health;
            ASSERT_TRUE(run_until(is_at_goal, 12));
            ASSERT_INT(bot.stats.drops, 1);
            ASSERT_INT(bot.stats.drops_failed, 0);
            ASSERT_FLOAT(bot_edict->v.health, health);
            ASSERT_INT(sim_player(bot_edict).spawns, 1);
            PASS();
         }
      }

      TEST("drop: too high, bot uses the stairs");
      setup_drop(seed, 210);
      start_bot(Vector(-500, 0, 247));
      ASSERT_TRUE(run_until(is_at_goal, 40));
      ASSERT_INT(bot.stats.drops + bot.stats.drops_failed, 0);
      PASS();

      TEST("drop: frequency 0, bot uses the stairs");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      skill_settings[0].route_drop_frequency = 0;
      ASSERT_TRUE(run_until(is_at_goal, 40));
      ASSERT_INT(bot.stats.drops + bot.stats.drops_failed, 0);
      PASS();

      TEST("drop: bot comes from the side of the line");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      ASSERT_TRUE(run_until(is_running_up, 20));
      bot_edict->v.origin = Vector(-90, (seed & 1) ? -75 : 75, 197);
      bot_edict->v.velocity = Vector(200, 0, 0);
      sim_link(bot_edict);
      ASSERT_TRUE(run_until(is_at_goal, 12));
      ASSERT_INT(bot.stats.drops, 1);
      PASS();

      TEST("drop: enemy is seen before the edge");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      ASSERT_TRUE(run_until(is_running_to_edge, 20));
      sim_move_enemy(Vector(700, 100 - seed * 20, 36));
      ASSERT_TRUE(run_until(is_enemy_dead, 40));
      sim_move_enemy(Vector(0, 0, -3000));
      ASSERT_TRUE(run_until(is_at_goal, 40));
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();

      TEST("drop: enemy is seen at the edge, bot shoots and falls");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      ASSERT_TRUE(run_until(is_near_edge, 20));
      sim_move_enemy(Vector(700, 100 - seed * 20, 36));
      ASSERT_TRUE(run_until(is_past_edge, 2));
      ASSERT_TRUE(bot.pBotEnemy == enemy_edict || is_enemy_dead());
      ASSERT_TRUE(run_until(is_not_jumping, 2));
      ASSERT_INT(bot.stats.drops, 1);
      PASS();

      TEST("drop: pushed over the edge before the run");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      ASSERT_TRUE(run_until(is_running_up, 20));
      bot_edict->v.origin = Vector(-20, 40, 197);
      bot_edict->v.velocity = Vector(200, 200, 100);
      sim_link(bot_edict);
      ASSERT_TRUE(run_until(is_past_edge, 20));
      ASSERT_TRUE(run_until(is_at_goal, 20));
      PASS();

      TEST("drop: own tripmine on the way to the edge");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      add_own_mine(Vector(-330, -300, 210), Vector(-330, 300, 210));
      ASSERT_TRUE(run_until(is_at_goal, 12));
      ASSERT_INT(bot.stats.drops, 1);
      PASS();

      TEST("drop: bot that turns slowly passes the launch waypoint");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      bot.bot_skill = 4;
      ASSERT_TRUE(run_until(is_heading_to_launch, 20));
      bot_edict->v.origin = Vector(-260, 110, 197);
      bot_edict->v.velocity = Vector(-300, 0, 0);
      bot_edict->v.v_angle = bot_edict->v.angles = Vector(0, 180, 0);
      sim_link(bot_edict);
      ASSERT_TRUE(run_until(is_at_goal, 12));
      ASSERT_INT(bot.stats.drops, 1);
      PASS();

      TEST("drop: way to the edge is closed later, bot uses the stairs");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      {
         edict_t *pDoor = mock_alloc_edict();
         mock_set_classname(pDoor, "func_door");
         pDoor->v.solid = SOLID_BSP;
         pDoor->v.absmin = Vector(-60, -300, 160);
         pDoor->v.absmax = Vector(-50, 150, 360);
         box_edicts[num_boxes] = pDoor;
         add_box(-60, -300, 160, -50, 150, 360);
      }
      ASSERT_TRUE(run_until(is_at_goal, 90));
      ASSERT_INT(bot.stats.drops, 0);
      ASSERT_TRUE(bot.stats.drops_failed >= 1 && bot.stats.drops_failed <= 3);
      PASS();

      TEST("drop: dies during the fall");
      setup_drop(seed, 160);
      start_bot(Vector(-500, 0, 197));
      ASSERT_TRUE(run_until(is_flying, 20));
      ASSERT_TRUE(dies_and_reaches_goal());
      ASSERT_INT(bot.stats.drops_failed, 1);
      PASS();
   }
   return 0;
}

// ============================================================
// Waypoint paths over the edge
// ============================================================

static qboolean is_jumping_up(void) { return bot_edict->v.velocity.z > 100; }

static int test_path_down(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("path down a ledge: no jump that makes landing hurt");
      setup_drop(seed, 190);
      WaypointAddPath(1, 2);
      start_bot(Vector(-500, 0, 227));
      skill_settings[0].route_drop_frequency = 0;
      ASSERT_TRUE(run_until(is_alive, 10));
      const float health = bot_edict->v.health;
      ASSERT_TRUE(run_until(is_at_goal, 12));
      ASSERT_FLOAT(bot_edict->v.health, health);
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();

      TEST("path over a gap to a much lower floor: bot jumps");
      setup_world(seed);
      add_box(-700, -100, -1000, 0, 100, 180);
      add_box(200, -100, -1000, 900, 100, 0);
      add_box(-2000, -2000, -1100, 2000, 2000, -1000);
      add_waypoint(0, -500, 0, 216);
      add_waypoint(1, -100, 0, 216);
      add_waypoint(2, 260, 0, 36);
      add_waypoint(3, 600, 0, 36);
      add_path(0, 1);
      WaypointAddPath(1, 2);
      add_path(2, 3);
      set_goal(3);
      start_bot(Vector(-500, 0, 217));
      ASSERT_TRUE(run_until(is_over_gap, 20));
      ASSERT_TRUE(run_until(is_jumping_up, 0.2f));
      PASS();
   }
   return 0;
}

static int test_death_in_jump(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("gap: dies during the jump");
      setup_gap(seed);
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_flying, 20));
      ASSERT_TRUE(dies_and_reaches_goal());
      PASS();
   }
   return 0;
}

// ============================================================
// Lift with a button beside it
// ============================================================

#define LIFT_TRAVEL 160.0f

static void setup_lift(int seed)
{
   setup_world(seed);

   sim_add_lift(Vector(-64, -64, -16), Vector(64, 64, 0), LIFT_TRAVEL, Vector(0, 62, 48));
   add_box(64, -300, -64, 900, 300, 0);        // lower floor
   add_box(64, -300, 100, 900, 300, 160);      // upper floor
   add_box(-200, -300, -64, -64, 300, 500);
   add_box(-64, 64, -64, 64, 300, 500);
   add_box(-64, -300, -64, 64, -64, 500);
   add_box(64, -320, -64, 900, -300, 500);
   add_box(64, 300, -64, 900, 320, 500);
   add_box(900, -320, -64, 920, 320, 500);
   add_box(-64, -64, -100, 64, 64, -80);
   LiftAdd(sim_lift.pEdict, Vector(0, 0, 0), Vector(0, 0, LIFT_TRAVEL));

   add_waypoint(0, 700, 0, 36);
   add_waypoint(1, 350, 0, 36);
   add_waypoint(2, 0, 0, 38, W_FL_LIFT_START);
   add_waypoint(3, 0, 0, LIFT_TRAVEL + 38, W_FL_LIFT_END);
   add_waypoint(4, 300, 0, LIFT_TRAVEL + 36);
   add_waypoint(5, 650, 0, LIFT_TRAVEL + 36);
   for (int i = 0; i < 5; i++)
      WaypointAddPath(i, i + 1);
   WaypointAddPath(1, 0);
   WaypointAddPath(2, 1);
   WaypointAddPath(5, 4);
   set_goal(5);
   goal_radius = 570;   // anywhere on the upper floor
}

static int test_lift_basic(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("lift: bot rides it to the goal");
      setup_lift(seed);
      start_bot(Vector(700, 0, 37));
      ASSERT_TRUE(run_until(is_at_goal, 30));
      ASSERT_TRUE(sim_lift.uses > 0);
      ASSERT_TRUE(bot.stats.lifts > 0);
      PASS();
   }
   return 0;
}

static int test_enemy_at_lift(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("lift: enemy appears while waiting");
      setup_lift(seed);
      sim_lift.pEdict->v.origin.z = 0;
      start_bot(Vector(700, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      sim_send_lift_up();
      ASSERT_TRUE(run_until(is_waiting_for_lift, 20));
      sim_move_enemy(Vector(600, 100, 36));
      sim_damage(bot_edict, 1);   // turns to see who it was
      bot_edict->v.ideal_yaw = 20;
      bot_edict->v.v_angle.y = 20;
      ASSERT_TRUE(run_until(is_enemy_dead, 60));
      ASSERT_TRUE(run_until(is_at_goal, 60));
      PASS();

      TEST("lift: enemy appears during the ride");
      setup_lift(seed);
      start_bot(Vector(700, 0, 37));
      ASSERT_TRUE(run_until(is_riding, 20));
      sim_move_enemy(Vector(300, 40, LIFT_TRAVEL + 36));
      ASSERT_TRUE(run_until(is_enemy_dead, 60));
      ASSERT_TRUE(run_until(is_at_goal, 40));
      PASS();

      TEST("lift: dies during the ride");
      setup_lift(seed);
      start_bot(Vector(700, 0, 37));
      ASSERT_TRUE(run_until(is_riding, 20));
      ASSERT_TRUE(dies_and_reaches_goal());
      PASS();
   }
   return 0;
}

// ============================================================
// Room with a ladder to upper floor
// ============================================================

static void setup_ladder(int seed)
{
   setup_world(seed);

   add_box(-800, -300, -64, 0, 300, 0);
   add_box(0, -300, -64, 800, 300, 160);
   add_box(-800, -320, -64, 800, -300, 600);
   add_box(-800, 300, -64, 800, 320, 600);
   add_box(-820, -300, -64, -800, 300, 600);
   add_box(800, -300, -64, 820, 300, 600);
   mock_alloc_ladder(Vector(-4, -16, 10), Vector(0, 16, 170));

   add_waypoint(0, -600, 0, 36);
   add_waypoint(1, -300, 0, 36);
   add_waypoint(2, -18, 0, 46, W_FL_LADDER);
   add_waypoint(3, -18, 0, 196, W_FL_LADDER);
   add_waypoint(4, 80, 0, 196);
   add_waypoint(5, 400, 0, 196);
   for (int i = 0; i < 5; i++)
      add_path(i, i + 1);
   set_goal(5);
   goal_radius = 380;   // anywhere on the upper floor
}

// Goal is where the path starts, bot starts from the other end
static void reverse_path(void)
{
   for (int i = 0; i < num_waypoints; i++)
      waypoints[i].flags &= ~W_FL_HEALTH;
   waypoints[0].flags |= W_FL_HEALTH;
   v_goal = waypoints[0].origin;
   UTIL_FindEntityByClassname(NULL, "item_healthkit")->v.origin = v_goal - Vector(0, 0, 30);
   goal_radius = 100;
}

// Ladder on a pillar in the middle of room
static void setup_pillar(int seed)
{
   setup_world(seed);

   add_box(-600, -800, -64, 600, 800, 0);
   add_box(0, -20, -64, 40, 20, 400);
   add_box(40, -300, 268, 600, 300, 300);
   mock_alloc_ladder(Vector(-4, -16, 10), Vector(0, 16, 400));
   add_box(-620, -800, -64, -600, 800, 900);
   add_box(600, -800, -64, 620, 800, 900);
   add_box(-600, -820, -64, 600, -800, 900);
   add_box(-600, 800, -64, 600, 820, 900);

   add_waypoint(0, -100, -400, 36);
   add_waypoint(1, -80, -320, 36);
   add_waypoint(2, -21, 0, 46, W_FL_LADDER);
   add_waypoint(3, -21, 0, 130, W_FL_LADDER);
   add_waypoint(4, -21, 0, 250, W_FL_LADDER);
   add_waypoint(5, -21, 0, 390, W_FL_LADDER);
   for (int i = 0; i < 5; i++)
      add_path(i, i + 1);
   add_path(2, 4);
   set_goal(5);
}

static qboolean has_goal(void) { return bot.waypoint_goal != -1; }
static qboolean is_high_on_ladder(void) { return is_on_ladder() && bot_edict->v.origin.z > 90; }

static int test_ladder(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("ladder: bot climbs to the goal");
      setup_ladder(seed);
      start_bot(Vector(-600, 0, 37));
      ASSERT_TRUE(run_until(is_at_goal, 30));
      ASSERT_TRUE(bot.stats.f_ladder > 0);
      PASS();

      static const struct { float ladder_top, waypoint_height; int rate; } tops[] = {
         { 170, 196, 50 }, { 170, 196, 30 }, { 196, 196, 30 }, { 160, 196, 30 }, { 170, 180, 30 } };
      for (const auto &top : tops)
      {
         TEST("ladder: bot gets down from the top");
         setup_ladder(seed);
         edict_t *pLadder = UTIL_FindEntityByClassname(NULL, "func_ladder");
         pLadder->v.maxs.z = pLadder->v.absmax.z = top.ladder_top;
         waypoints[3].origin.z = top.waypoint_height;
         reverse_path();
         set_frame_rate(top.rate);
         start_bot(Vector(200, 0, 197), TRUE);
         bot.bot_skill = seed % 5;
         ASSERT_TRUE(run_until(is_at_goal, 120));
         PASS();
      }

      TEST("ladder: bot running fast in other direction gets on the ladder");
      setup_pillar(seed);
      start_bot(Vector(-100, -400, 37));
      bot.bot_skill = (seed % 3) * 2;
      ASSERT_TRUE(run_until(has_goal, 10));
      bot_edict->v.origin = Vector(-100, -120, 37);
      bot_edict->v.v_angle.y = bot_edict->v.ideal_yaw = 120;
      bot_edict->v.velocity = Vector(-150, 260, 0);
      bot.curr_waypoint_index = 2;
      bot.f_waypoint_time = gpGlobals->time;
      ASSERT_TRUE(run_until(is_high_on_ladder, 5));
      PASS();

      TEST("ladder: enemy is seen, gets off the ladder and fights");
      setup_ladder(seed);
      start_bot(Vector(-600, 0, 37));
      ASSERT_TRUE(run_until(is_on_ladder, 20));
      run_for(0.2f);
      sim_move_enemy(Vector(-400, 100, 36));
      bot_edict->v.v_angle = Vector(0, 166, 0);
      bot_edict->v.ideal_yaw = 166;
      ASSERT_TRUE(run_until(is_off_ladder, 2));
      ASSERT_TRUE(run_until(is_enemy_dead, 60));
      ASSERT_TRUE(run_until(is_at_goal, 40));
      PASS();
   }
   return 0;
}

static void add_breakable(const Vector &v_mins, const Vector &v_maxs, float health)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "func_breakable");
   e->v.solid = SOLID_BSP;
   e->v.takedamage = DAMAGE_YES;
   e->v.health = health;
   e->v.mins = e->v.absmin = v_mins;
   e->v.maxs = e->v.absmax = v_maxs;
   e->v.size = e->v.maxs - e->v.mins;
   box_edicts[num_boxes] = e;
   add_box(v_mins.x, v_mins.y, v_mins.z, v_maxs.x, v_maxs.y, v_maxs.z);
   mock_add_breakable(e, TRUE);
}

// Long ladder in a shaft, floor at the top is beside the ladder, across the shaft or on both of these sides
static void keep_goal(bot_t &pBot, int goal)
{
   pBot.waypoint_goal = goal;
   pBot.wpt_goal_type = WPT_GOAL_LOCATION;
   pBot.f_waypoint_goal_time = gpGlobals->time + 60;
   pBot.pBotPickupItem = NULL;
   pBot.f_find_item = gpGlobals->time + 1;
}

enum { FLOOR_BESIDE, FLOOR_ACROSS, FLOOR_CORNER };

struct shaft_t
{
   const char *name;
   int floor;
   float gap;
   float opening;       // height of the way off the ladder
   float ladder_end;    // above the floor
   float half_width;    // of the shaft, when floor is across it
   float side;          // of waypoint behind the shaft
   int skill;
   int min_rate;        // frames per second
   int max_misses;      // of all runs, when bot does not always make it at first try
};

static void setup_shaft_with_ladder(int seed, float ladder_end)
{
   setup_world(seed);

   add_box(-800, -300, -64, 0, 300, 0);
   add_box(0, -320, -64, 20, 320, 900);
   add_box(-800, -320, -64, 0, -300, 900);
   add_box(-800, 300, -64, 0, 320, 900);
   add_box(-820, -300, -64, -800, 300, 900);
   mock_alloc_ladder(Vector(-4, -16, 10), Vector(0, 16, 600 + ladder_end));

   add_waypoint(0, -600, 0, 36);
   add_waypoint(1, -200, 0, 36);
   add_waypoint(2, -21, 0, 46, W_FL_LADDER);
   add_waypoint(3, -21, 0, 340, W_FL_LADDER);
   add_waypoint(4, -21, 0, 636, W_FL_LADDER);
}

static void setup_shaft(int seed, const shaft_t &shaft)
{
   const int floor = shaft.floor;

   setup_shaft_with_ladder(seed, shaft.ladder_end);

   if (floor == FLOOR_ACROSS)
   {
      add_box(-800, -300, 568, -shaft.gap, 300, 600);
      add_box(-shaft.gap, shaft.half_width, 0, 0, 300, 900);
      add_box(-shaft.gap, -300, 0, 0, -shaft.half_width, 900);
      if (shaft.opening < 300)
         add_box(-800, -300, 600 + shaft.opening, -shaft.gap, 300, 900);
   }
   else
   {
      add_box(-800, -300, 568, 0, -20, 600);
      if (shaft.opening < 300)
         add_box(-800, -300, 600 + shaft.opening, 0, -20, 900);
   }

   if (floor == FLOOR_BESIDE)
      add_waypoint(5, -21, -60, 636);
   else if (floor == FLOOR_ACROSS)
      add_waypoint(5, -shaft.gap - 28, shaft.side, 636);
   else
      add_waypoint(5, -130, -50, 636);

   add_waypoint(6, -400, -160, 636);
   for (int i = 0; i < 6; i++)
      add_path(i, i + 1);
   set_goal(6);
   goal_radius = 200;
}

// Ladder between floors is in a narrow alcove, and the lower waypoint is behind its wall. It can be seen from the
// ladder, but bot has to go around the wall.
static void setup_alcove(int seed)
{
   setup_world(seed);

   add_box(-400, -400, -64, 500, 400, 0);
   add_box(-420, -400, -64, -400, 400, 600);
   add_box(500, -400, -64, 520, 400, 600);
   add_box(-400, -420, -64, 500, -400, 600);
   add_box(-400, 400, -64, 500, 420, 600);
   add_box(0, -24, 122, 500, 24, 144);
   add_box(0, -400, 0, 20, 24, 144);
   add_box(-28, -400, 0, 0, -24, 600);
   add_box(-28, 24, 0, 20, 56, 90);
   add_box(-28, 24, 90, 500, 400, 600);
   add_box(0, -400, 144, 500, -24, 600);
   mock_alloc_ladder(Vector(-4, -16, 32), Vector(4, 16, 144));

   add_waypoint(0, 300, 0, 180);
   add_waypoint(1, 7, 2, 180);
   add_waypoint(2, -19, -7, 125, W_FL_LADDER);
   add_waypoint(3, -17, 8, 37, W_FL_LADDER);
   add_waypoint(4, -260, 8, 36);
   add_waypoint(5, -86, 200, 36);
   add_waypoint(6, 116, 200, 36);
   for (int i = 0; i < 6; i++)
      add_path(i, i + 1);
   add_path(2, 6);
   set_goal(6);
   goal_radius = 60;
}

static int test_alcove(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (int skill = 0; skill < 5; skill += 2)
      {
         TEST("alcove: down the ladder and around its wall");
         setup_alcove(seed);
         start_bot(Vector(300, 0, 181));
         bot.bot_skill = skill;

         int climbs = 0;
         for (qboolean was_on = FALSE; !is_at_goal() && gpGlobals->time < 130; was_on = is_on_ladder())
         {
            sim_frame();
            climbs += (is_on_ladder() && !was_on);
         }
         ASSERT_TRUE(is_at_goal());
         ASSERT_INT(climbs, 1);
         PASS();
      }
   }
   return 0;
}

// Ladder is on the far wall of a hole in the floor. Bot falls when it is 16 units past the edge, and touches the ladder
// only after the gap.
static void setup_ladder_behind_hole(int seed, float gap, float ladder_end, float waypoint_x)
{
   const float edge = -36 - gap;

   setup_world(seed);

   add_box(-800, -300, -64, 0, 300, 0);
   add_box(0, -300, -64, 20, 300, 900);
   add_box(-800, -320, -64, 20, -300, 900);
   add_box(-800, 300, -64, 20, 320, 900);
   add_box(-820, -300, -64, -800, 300, 900);
   add_box(-800, -300, 440, edge, 300, 460);
   add_box(edge, -300, 440, 0, -24, 460);
   add_box(edge, 24, 440, 0, 300, 460);
   mock_alloc_ladder(Vector(-4, -16, 10), Vector(0, 16, 460 + ladder_end));

   add_waypoint(0, -600, 0, 36);
   add_waypoint(1, -200, 0, 36);
   add_waypoint(2, waypoint_x, 0, 46, W_FL_LADDER);
   add_waypoint(3, waypoint_x, 0, 240, W_FL_LADDER);
   add_waypoint(4, waypoint_x, 0, 480, W_FL_LADDER);
   add_waypoint(5, -200, 0, 496);
   add_waypoint(6, -400, 160, 496);
   for (int i = 0; i < 6; i++)
      add_path(i, i + 1);
   set_goal(6);
   reverse_path();
}

static qboolean is_below_hole(void) { return is_alive() && bot_edict->v.origin.z < 440; }
static qboolean is_on_lower_floor(void) { return bot_edict->v.origin.z < 40; }

static int test_ladder_behind_hole(void)
{
   static const struct { const char *name; float gap, ladder_end, waypoint_x; } holes[] = {
      { "ladder behind hole: narrow gap", 6, 0, -18 },
      { "ladder behind hole: waypoint is short of the ladder", 6, 0, -28 },
      { "ladder behind hole: narrow gap, ladder goes on above", 6, 100, -18 },
      { "ladder behind hole: wide gap", 28, 0, -18 },
      { "ladder behind hole: wide gap, ladder goes on above", 28, 100, -18 },
   };
   static const int rates[] = { 50, 30, 20, 10 };

   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (const auto &hole : holes)
      {
         for (int rate : rates)
         {
            TEST(hole.name);
            setup_ladder_behind_hole(seed, hole.gap, hole.ladder_end, hole.waypoint_x);
            set_frame_rate(rate);
            start_bot(Vector(-600, 100, 497), TRUE);
            bot.bot_skill = seed % 5;
            ASSERT_TRUE(run_until(is_below_hole, 60));
            ASSERT_TRUE(run_until(is_on_ladder, 1));
            ASSERT_TRUE(run_until(is_on_lower_floor, 10));
            ASSERT_FLOAT(bot_edict->v.health, 90);
            PASS();
         }
      }
   }
   return 0;
}

static qboolean is_first_up, is_second_down;

static qboolean have_swapped_floors(void)
{
   is_first_up = is_first_up || (bots[0].b_on_ground && bot_edict->v.origin.x > 50);
   is_second_down = is_second_down || (bots[1].b_on_ground && enemy_edict->v.origin.x < -150);
   keep_goal(bots[0], 5);
   keep_goal(bots[1], 0);
   return is_first_up && is_second_down;
}

static qboolean are_alive(void)
{
   have_swapped_floors();   // sets goals
   return is_alive() && enemy_edict->v.deadflag == DEAD_NO;
}

// One bot goes up and the other down
static int test_shared_ladder(void)
{
   static const char *const names[] = {
      "shared ladder: bots arrive at the same time", "shared ladder: first one is climbing already", "shared ladder: bots meet on it"
   };

   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (int i = 0; i < 3; i++)
      {
         TEST(names[i]);
         setup_ladder(seed);
         start_bot(Vector(-250 - 10 * (seed % 10), 0, 37));
         start_second_bot(Vector(200, 0, 197));
         b_botdontshoot = TRUE;
         ASSERT_TRUE(run_until(are_alive, 10));
         if (i > 0)
         {
            bot_edict->v.origin = Vector(-21, 0, 45 + 2 * (seed % 10));
            bots[0].curr_waypoint_index = 3;
            bots[0].f_waypoint_time = gpGlobals->time;
         }
         if (i > 1)
         {
            enemy_edict->v.origin = Vector(-21, 0, 160);
            bots[1].curr_waypoint_index = 2;
            bots[1].f_waypoint_time = gpGlobals->time;
         }
         is_first_up = is_second_down = FALSE;
         ASSERT_TRUE(run_until(have_swapped_floors, 15));
         PASS();
      }
   }
   return 0;
}

struct duct_t
{
   const char *name;
   float edge;       // from center of the ladder
   float opening;
   float grate;      // health of breakable that closes the duct
   float item;       // how far in the duct is an extra item
   int skill;
   int shoot_breakables;
   qboolean fast_duck_climb;
   int max_misses;   // of all runs
};

// The same shaft with a duct beside the ladder
static void setup_duct(int seed, const duct_t &duct)
{
   setup_shaft_with_ladder(seed, 40);

   add_box(-800, -300, 568, 0, -duct.edge, 600);
   add_box(-800, -300, 600 + duct.opening, 0, -duct.edge, 900);
   add_box(-800, -300, 600, -64, -duct.edge, 600 + duct.opening);
   if (duct.grate > 0)
      add_breakable(Vector(-64, -duct.edge - 8, 600), Vector(0, -duct.edge, 600 + duct.opening), duct.grate);
   if (duct.item > 0)
   {
      edict_t *e = mock_alloc_edict();
      mock_set_classname(e, "item_healthkit");
      e->v.origin = Vector(-32, -duct.edge - duct.item, 606);
   }

   add_waypoint(5, -32, -60, 618, W_FL_CROUCH);
   add_waypoint(6, -32, -240, 618, W_FL_CROUCH);
   for (int i = 0; i < 6; i++)
      add_path(i, i + 1);
   set_goal(6);

   bot_shoot_breakables = duct.shoot_breakables;
}

static qboolean was_at_top;
static qboolean is_at_goal_or_fallen(void)
{
   was_at_top |= bot_edict->v.origin.z > 600;
   return is_at_goal() || (was_at_top && bot_edict->v.origin.z < 500);
}

static qboolean is_shooting_hatch(void)
{
   keep_goal(bot, 6);
   return is_on_ladder() && (bot_edict->v.button & IN_ATTACK);
}

static qboolean is_through_hatch(void)
{
   keep_goal(bot, 6);   // shooting makes bot forget it
   return bot_edict->v.origin.z > 636;
}

static qboolean is_below_hatch(void)
{
   keep_goal(bot, 0);
   return bot_edict->v.origin.z < 500 && bot_edict->v.deadflag == DEAD_NO;
}

// Hatch closes the shaft, its center is not above the ladder
static void setup_hatch(int seed)
{
   static const shaft_t shaft = { "", FLOOR_ACROSS, 62, 300, 16, 60, 0, 0, 0 };

   setup_shaft(seed, shaft);
   add_breakable(Vector(-62, -20, 592), Vector(-5, 60, 600), 50);
   bot_shoot_breakables = 2;
}

static int test_hatch(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (int skill = 0; skill < 5; skill += 2)
      {
         TEST("hatch: at the top of ladder");
         setup_hatch(seed);
         start_bot(Vector(-600, 0, 37));
         bot.bot_skill = skill;
         ASSERT_TRUE(run_until(is_on_ladder, 20));
         ASSERT_TRUE(run_until(is_shooting_hatch, 5));
         ASSERT_TRUE(run_until(is_through_hatch, 8));
         PASS();
      }

      TEST("hatch: on the way down");
      setup_hatch(seed);
      for (int i = 0; i < 6; i++)
         add_path(i + 1, i);
      start_bot(Vector(-400, -160, 637));
      ASSERT_TRUE(run_until(is_below_hatch, 20));
      ASSERT_FALSE(UTIL_LookupBreakable(box_edicts[num_boxes - 1]));
      PASS();
   }
   return 0;
}

static qboolean is_on_way_up(void)
{
   keep_goal(bot, 6);
   return is_on_ladder();
}

// Bot that does not look for things to shoot, unless it was hurt, does not stay below the hatch
static int test_hatch_not_shot(void)
{
   static const char *names[] = {
      "hatch: bots do not shoot", "hatch: bot is weak", "hatch: bot has only crowbar" };

   for (int seed = 0; seed < 4; seed++)
   {
      for (int i = 0; i < 3; i++)
      {
         TEST(names[i]);
         setup_hatch(seed);
         if (i == 2)
            sim_weapons = 1u << VALVE_WEAPON_CROWBAR;
         start_bot(Vector(-600, 0, 37));
         ASSERT_TRUE(run_until(is_on_way_up, 20));
         b_botdontshoot = (i == 0);

         float longest = 0.0f, start = gpGlobals->time;
         for (float end = gpGlobals->time + 60; gpGlobals->time < end; )
         {
            if (i == 1)
            {
               bot_edict->v.health = 30;
               bot_edict->v.armorvalue = 0;
            }
            sim_frame();
            if (!is_on_ladder())
               start = gpGlobals->time;
            longest = fmaxf(longest, gpGlobals->time - start);
         }
         b_botdontshoot = FALSE;
         ASSERT_TRUE(longest < (i == 0 ? 8.0f : 15.0f));
         if (i == 0)
            ASSERT_PTR_NOT_NULL(UTIL_LookupBreakable(box_edicts[num_boxes - 1]));
         PASS();
      }
   }
   return 0;
}

static int test_shaft(void)
{
   static const shaft_t shafts[] = {
      { "shaft: floor beside the ladder", FLOOR_BESIDE, 0, 300, 40, 0, 0, 0, 0 },
      { "shaft: floor beside the ladder, low way off", FLOOR_BESIDE, 0, 80, 40, 0, 0, 0, 30 },
      { "shaft: floor beside the ladder, low way off, average bot", FLOOR_BESIDE, 0, 80, 40, 0, 0, 2, 30 },
      { "shaft: floor beside the ladder, ladder ends at the floor", FLOOR_BESIDE, 0, 300, 0, 0, 0, 0, 0 },
      { "shaft: floor beside the ladder, ladder ends below it", FLOOR_BESIDE, 0, 300, -2, 0, 0, 0, 0 },
      { "shaft: floor across the shaft", FLOOR_ACROSS, 62, 300, 40, 300, 20, 0, 0 },
      { "shaft: floor across the shaft, average bot", FLOOR_ACROSS, 62, 300, 40, 300, 20, 2, 0 },
      { "shaft: floor across a wide shaft", FLOOR_ACROSS, 80, 300, 40, 300, 20, 0, 0 },
      { "shaft: floor across the shaft, short ladder", FLOOR_ACROSS, 62, 300, 16, 300, 20, 0, 0, 4 },
      { "shaft: floor across the shaft, very short ladder", FLOOR_ACROSS, 62, 300, 12, 300, 20, 2, 30, 4 },
      { "shaft: floor across a narrow shaft, waypoint aside", FLOOR_ACROSS, 62, 300, 40, 24, 60, 0, 0 },
      { "shaft: floor across a narrow shaft, worst bot", FLOOR_ACROSS, 62, 300, 40, 24, 0, 4, 0 },
      { "shaft: waypoint is behind the shaft, floor beside ladder", FLOOR_CORNER, 0, 300, 40, 0, 0, 0, 0 },
   };
   static const int rates[] = { 50, 30, 20 };   // 30 is the default
   int misses[sizeof(shafts) / sizeof(shafts[0])] = {};

   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (size_t i = 0; i < sizeof(shafts) / sizeof(shafts[0]); i++)
      {
         for (int rate : rates)
         {
            if (rate < shafts[i].min_rate)
               continue;

            TEST(shafts[i].name);
            setup_shaft(seed, shafts[i]);
            set_frame_rate(rate);
            start_bot(Vector(-600, 0, 37), shafts[i].skill == 4);   // worst bot could circle around the ladder
            bot.bot_skill = shafts[i].skill;
            if (!run_until(is_on_ladder, shafts[i].skill == 4 ? 180 : 60))
            {
               ASSERT_TRUE(++misses[i] <= shafts[i].max_misses);
               PASS();
               continue;
            }
            bot_edict->v.origin.z += seed;   // gets to the top at different heights
            was_at_top = FALSE;
            ASSERT_TRUE(run_until(is_at_goal_or_fallen, shafts[i].skill == 4 ? 180 : 15));
            ASSERT_TRUE(is_at_goal() || ++misses[i] <= shafts[i].max_misses);
            PASS();
         }
      }

      for (int rate : rates)
      {
         TEST("shaft: waypoint right in front of the ladder");
         static const shaft_t shaft = { "", FLOOR_ACROSS, 38, 300, 40, 300, 0, 0, 0 };
         setup_shaft(seed, shaft);
         waypoints[5].origin = Vector(-35, 10, 636);
         waypoints[6].origin.x = -350;
         set_frame_rate(rate);
         start_bot(Vector(-600, 0, 37));
         ASSERT_TRUE(run_until(is_alive, 10));
         bot_edict->v.origin = Vector(-21, 0, 500 + seed);
         bot.curr_waypoint_index = 4;
         bot.f_waypoint_time = gpGlobals->time;
         keep_goal(bot, 6);
         ASSERT_TRUE(run_until(is_at_goal, 5));
         PASS();
      }

      for (int rate : rates)
      {
         TEST("shaft: from a landing just below the floor");
         static const shaft_t shaft = { "", FLOOR_BESIDE, 0, 300, 40, 0, 0, 0, 0 };
         setup_shaft(seed, shaft);
         add_box(-62, -20, 0, 0, 300, 560);
         set_frame_rate(rate);
         start_bot(Vector(-30, 20 + seed, 597));
         ASSERT_TRUE(run_until(is_at_goal, 20));
         PASS();
      }
   }
   return 0;
}

static qboolean is_shooting_on_ladder(void) { return is_on_ladder() && (bot_edict->v.button & IN_ATTACK) && bot_edict->v.origin.z > 500; }
static qboolean is_at_goal_or_off_ladder(void)
{
   return is_at_goal_or_fallen() || (is_on_ladder() && (bot_edict->v.button & IN_JUMP));
}

static int test_duct(void)
{
   static const duct_t ducts[] = {
      { "duct: beside the ladder", 20, 48, 0, 0, 0, 2 },
      { "duct: farther from the ladder", 24, 48, 0, 0, 0, 2 },
      { "duct: far from the ladder", 32, 48, 0, 0, 0, 2 },
      { "duct: higher", 20, 56, 0, 0, 0, 2 },
      { "duct: item in it", 20, 48, 0, 40, 0, 2 },
      { "duct: with grate", 20, 48, 40, 0, 0, 2 },
      { "duct: with grate, average bot", 20, 48, 40, 0, 2, 2, FALSE, 2 },
      { "duct: higher, with grate", 20, 56, 40, 0, 0, 2 },
      { "duct: with grate, bot_shoot_breakables 1", 28, 48, 40, 0, 0, 1 },
      { "duct: with grate, climbs fast also when ducked", 20, 48, 40, 0, 0, 2, TRUE, 5 },
   };
   static const int rates[] = { 50, 30, 20 };
   int misses[sizeof(ducts) / sizeof(ducts[0])] = {};

   for (int seed = 0; seed < SEEDS; seed++)
   {
      for (size_t i = 0; i < sizeof(ducts) / sizeof(ducts[0]); i++)
      {
         for (int rate : rates)
         {
            TEST(ducts[i].name);
            setup_duct(seed, ducts[i]);
            sim_fast_duck_climb = ducts[i].fast_duck_climb;
            set_frame_rate(rate);
            start_bot(Vector(-600, 0, 37));
            bot.bot_skill = ducts[i].skill;
            ASSERT_TRUE(run_until(is_on_ladder, 20));
            bot_edict->v.origin.z += seed;
            was_at_top = FALSE;
            ASSERT_TRUE(run_until(is_at_goal_or_off_ladder, 15));
            ASSERT_TRUE(is_at_goal() || ++misses[i] <= ducts[i].max_misses);
            // bot that missed the duct climbs back
            ASSERT_TRUE(is_at_goal() || run_until(is_at_goal, 10));
            PASS();
         }
      }

      TEST("duct: from it down the ladder");
      static const duct_t open = { "", 24, 48, 0, 0, 0, 2 };
      setup_duct(seed, open);
      reverse_path();
      set_frame_rate(30);
      start_bot(Vector(-32, -200, 619));
      bot.bot_skill = seed % 5;
      ASSERT_TRUE(run_until(is_at_goal, 20));
      PASS();

      TEST("duct: with grate, bot_shoot_breakables 0");
      static const duct_t closed = { "", 20, 48, 40, 0, 0, 0 };
      setup_duct(seed, closed);
      start_bot(Vector(-600, 0, 37));
      ASSERT_FALSE(run_until(is_at_goal, 20));
      ASSERT_INT(sim_player(bot_edict).shots, 0);
      PASS();

      TEST("duct: grate does not break, bot does not stay there");
      static const duct_t strong = { "", 20, 48, 7000, 0, 0, 2 };
      setup_duct(seed, strong);
      start_bot(Vector(-600, 0, 37));
      ASSERT_TRUE(run_until(is_on_ladder, 20));
      ASSERT_TRUE(run_until(is_shooting_on_ladder, 15));
      ASSERT_TRUE(run_until(is_off_ladder, 20));
      PASS();
   }
   return 0;
}

// ============================================================
// Room with breakable wall in the middle
// ============================================================

static void setup_breakable(int seed)
{
   setup_world(seed);

   add_box(-800, -300, -64, 800, 300, 0);
   add_box(-800, -320, -64, 800, -300, 300);
   add_box(-800, 300, -64, 800, 320, 300);
   add_box(-820, -300, -64, -800, 300, 300);
   add_box(800, -300, -64, 820, 300, 300);

   add_breakable(Vector(0, -300, 0), Vector(8, 300, 300), 50);

   for (int i = 0; i < 4; i++)
      add_waypoint(i, -700 + i * 200, 0, 36);
   for (int i = 0; i < 3; i++)
      add_path(i, i + 1);
   set_goal(3);
}

static int test_breakable(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("breakable: enemy behind it, bot_shoot_breakables 0");
      setup_breakable(seed);
      bot_shoot_breakables = 0;
      start_bot(Vector(-700, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      sim_move_enemy(Vector(600, 0, 36));
      run_for(15);
      ASSERT_INT(sim_player(bot_edict).shots, 0);
      PASS();

      TEST("breakable: enemy behind it, bot_shoot_breakables 1");
      setup_breakable(seed);
      bot_shoot_breakables = 1;
      start_bot(Vector(-700, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      sim_move_enemy(Vector(600, 0, 36));
      ASSERT_TRUE(run_until(is_enemy_dead, 60));
      PASS();
   }
   return 0;
}

// ============================================================
// Camping
// ============================================================

static int test_death_in_camp(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("camp: dies at the place");
      setup_teleport_rooms(seed);
      sim_weapons |= 1u << VALVE_WEAPON_CROSSBOW;
      start_bot(Vector(0, 0, 37));
      skill_settings[0].snipe_frequency = 100;
      skill_settings[0].snipe_time = 60;
      ASSERT_TRUE(run_until(is_camping, 40));
      skill_settings[0].snipe_frequency = 0;
      ASSERT_TRUE(dies_and_reaches_goal());
      PASS();
   }
   return 0;
}

// ============================================================
// Default settings, with random strafing, jumping and pauses
// ============================================================

static void setup_ladder_down(int seed)
{
   setup_ladder(seed);
   reverse_path();
}

static void setup_drop_160(int seed)
{
   setup_drop(seed, 160);
}

static int test_random_moves(void)
{
   static const struct
   {
      const char *name;
      void (*setup)(int seed);
      Vector v_spawn;
      float seconds;   // at least 1.5 times of what the slowest one needs
      int jumps;
      int max_falls;
   } maps[] = {
      { "random moves: gap", setup_gap, Vector(-500, 0, 40), 18, 1, 1 },
      { "random moves: ledge", setup_ledge, Vector(-500, 0, 37), 24, 1, 1 },
      { "random moves: teleport", setup_teleport_rooms, Vector(0, 0, 37), 24, 0, 0 },
      { "random moves: lift", setup_lift, Vector(700, 0, 37), 30, 0, 0 },
      { "random moves: ladder", setup_ladder, Vector(-600, 0, 37), 22, 0, 0 },
      { "random moves: ladder down", setup_ladder_down, Vector(200, 0, 197), 30, 0, 0 },
      { "random moves: narrow gap", setup_narrow_gap, Vector(-500, 0, 40), 40, 0, 1 },
      { "random moves: drop", setup_drop_160, Vector(-500, 0, 197), 14, 0, 0 },
   };
   static const struct { int skill; float fps; } bots_like[] = { { 0, 30 }, { 2, 30 }, { 4, 30 }, { 0, 20 } };
   int falls[ARRAYSIZE(maps)] = { 0 };

   for (int seed = 0; seed < SEEDS; seed++)
      for (const auto &map : maps)
         for (const auto &like : bots_like)
         {
            TEST(map.name);
            map.setup(seed);
            set_frame_rate(like.fps);
            start_bot(map.v_spawn, TRUE);
            bot.bot_skill = like.skill;
            ASSERT_TRUE(run_until(is_at_goal, map.seconds));
            // random move after a jump takes the bot down now and then
            int &map_falls = falls[&map - maps];
            map_falls += sim_player(bot_edict).spawns - 1;
            ASSERT_TRUE(map_falls <= map.max_falls);
            ASSERT_INT(bot.stats.jumps, map.jumps);
            PASS();
         }
   return 0;
}

// ============================================================

// Item right after a sharp turn
// ============================================================

static edict_t *pItem;

static qboolean is_item_taken(void) { return (pItem->v.effects & EF_NODRAW) != 0; }

static void setup_corner(int seed)
{
   setup_world(seed);

   add_box(-900, -900, -64, 900, 900, 0);
   add_box(-900, 100, 0, 200, 900, 300);
   add_box(-900, -200, 0, 900, -100, 300);

   add_waypoint(0, -600, 0, 36);
   add_waypoint(1, -200, 0, 36);
   add_waypoint(2, 260, 0, 36);
   add_waypoint(3, 260, 130 + seed % 5 * 20, 36);
   add_waypoint(4, 260, 600, 36);
   for (int i = 0; i < 4; i++)
      add_path(i, i + 1);
   set_goal(3);
   pItem = UTIL_FindEntityByClassname(NULL, "item_healthkit");
}

// Waypoint route with random sharp turns
static void setup_zigzag(int seed)
{
   setup_world(seed);
   add_box(-3000, -3000, -64, 3000, 3000, 0);

   Vector v_place(0, 0, 36);
   float yaw = 0;
   for (int i = 0; i < 10; i++)
   {
      add_waypoint(i, v_place.x, v_place.y, v_place.z);
      if (i > 0)
         add_path(i - 1, i);
      yaw += RANDOM_FLOAT2(-120, 120);
      v_place = v_place + UTIL_AnglesToForward(Vector(0, yaw, 0)) * RANDOM_FLOAT2(70, 250);
   }
   set_goal(9);
   pItem = UTIL_FindEntityByClassname(NULL, "item_healthkit");
}

static int test_zigzag(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("zigzag: slow turner does not circle around waypoints");
      setup_zigzag(seed);
      start_bot(Vector(0, 0, 37));
      bot.bot_skill = 2 + seed % 3;
      ASSERT_TRUE(run_until(is_item_taken, 40));
      ASSERT_TRUE(bot.stats.nav_timeouts <= 1);
      PASS();
   }
   return 0;
}

static qboolean is_getting_item(void) { return bot.pBotPickupItem == pItem; }

static int test_grenade_on_narrow_path(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("narrow path: bot backs away from a grenade");
      setup_world(seed);
      add_box(-700, -24, -64, 700, 24, 0);
      add_box(-2000, -2000, -1100, 2000, 2000, -1000);
      for (int i = 0; i < 4; i++)
      {
         add_waypoint(i, -600 + 350 * i, 0, 36);
         if (i > 0)
            add_path(i - 1, i);
      }
      set_goal(3);
      start_bot(Vector(-600, 0, 37));
      ASSERT_TRUE(run_until([]() -> qboolean { return is_alive() && bot_edict->v.origin.x > -100; }, 20));
      ASSERT_TRUE(bot.b_narrow_path);

      edict_t *pGrenade = mock_alloc_edict();
      mock_set_classname(pGrenade, "grenade");
      pGrenade->v.origin = bot_edict->v.origin + Vector(200, 0, -30);
      run_for(1.0f);
      ASSERT_TRUE(bot_edict->v.origin.x < -140);

      mock_set_classname(pGrenade, "info_target");
      ASSERT_TRUE(run_until(is_at_goal, 20));
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();
   }
   return 0;
}

static int test_unreachable_item(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("unreachable item: bot does not stay there, dies in the middle");
      setup_world(seed);
      add_box(-900, -900, -64, 900, 900, 0);
      add_waypoint(0, -600, 0, 36);
      add_waypoint(1, -300, 0, 36);
      add_waypoint(2, 0, 0, 36);
      add_waypoint(3, -300, 300, 36);
      add_path(0, 1);
      add_path(1, 2);
      add_path(1, 3);
      pItem = mock_alloc_edict();
      mock_set_classname(pItem, "item_healthkit");
      pItem->v.origin = Vector(0, 0, 130);
      start_bot(Vector(-300, 0, 37));
      ASSERT_TRUE(run_until(is_getting_item, 20));
      sim_kill(bot_edict);
      ASSERT_TRUE(run_until(is_alive, 10));
      ASSERT_PTR_NULL(bot.pBotPickupItem);

      float time = 0;
      for (float end = gpGlobals->time + 60; gpGlobals->time < end; )
      {
         sim_frame();
         time += is_getting_item() ? sim_frame_time : 0;
      }
      ASSERT_TRUE(time < 16);
      PASS();
   }
   return 0;
}


static int test_moved_in_fight(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("enemy lost: bot does not run to its old waypoint behind a wall");
      setup_world(seed);
      add_box(-900, -900, -64, 900, 900, 0);
      add_box(-900, -20, 0, 600, 20, 40);
      add_waypoint(0, -600, -300, 36);
      add_waypoint(1, -200, -300, 36);
      add_waypoint(2, -300, 300, 36);
      add_waypoint(3, 0, 300, 36);
      add_waypoint(4, 300, 300, 36);
      add_path(0, 1);
      add_path(2, 3);
      add_path(3, 4);
      set_goal(4);
      start_bot(Vector(-300, 270, 37));
      bot.bot_skill = seed % 5;
      ASSERT_TRUE(run_until(is_alive, 10));

      // was going to this one when the fight started
      bot.curr_waypoint_index = 1;
      BotRemoveEnemy(bot, FALSE, "test");
      ASSERT_INT(bot.curr_waypoint_index, 2);

      ASSERT_TRUE(run_until(is_at_goal, 10));
      ASSERT_INT(bot.stats.nav_timeouts, 0);
      ASSERT_INT(bot.stats.stuck, 0);
      PASS();
   }
   return 0;
}

// Row of waypoints on open floor, goal is the last one
static void setup_row(int seed, float distance)
{
   setup_world(seed);
   add_box(-200, -900, -64, 3000, 900, 0);
   for (int i = 0; i < 8; i++)
   {
      add_waypoint(i, i * distance, 0, 36);
      if (i > 0)
         add_path(i - 1, i);
   }
   set_goal(7);
   start_bot(Vector(0, 0, 37));
   bot.bot_skill = seed % 5;
}

static int test_no_shooting(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("botdontshoot: bot gets forward");
      setup_row(seed, 350);
      b_botdontshoot = TRUE;
      qboolean is_there = run_until(is_at_goal, 30);
      b_botdontshoot = FALSE;
      ASSERT_TRUE(is_there);
      PASS();
   }
   return 0;
}

static int test_item_at_corner(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("corner: bot gets the item beside the route");
      setup_corner(seed);
      start_bot(Vector(-600, 0, 37));
      bot.bot_skill = seed % 5;
      ASSERT_TRUE(run_until(is_item_taken, 25));
      ASSERT_INT(bot.stats.nav_timeouts, 0);
      PASS();
   }
   return 0;
}

static void send_fade(int flags, int alpha)
{
   int values[] = { 4096, 0, flags, 0, 0, 0, alpha };   // takes one second

   BotClient_MessageBegin();
   for (int i = 0; i < 7; i++)
      BotClient_Valve_ScreenFade(&values[i], 0);
}

// Distance from the place where blinded bot stopped
static float moved_while_blind(float seconds)
{
   run_for(1);
   Vector v_origin = bot_edict->v.origin;
   run_for(seconds);
   return (bot_edict->v.origin - v_origin).Length();
}

static qboolean is_running(void) { return bot_edict->v.velocity.Make2D().Length() > 100; }

static int test_black_screen(void)
{
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("black screen: bot waits until fade-in or death");
      setup_corner(seed);
      start_bot(Vector(-600, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      run_for(0.5f);

      send_fade(FFADE_OUT | FFADE_STAYOUT, 255);
      ASSERT_TRUE(moved_while_blind(30) < 1);
      send_fade(FFADE_IN, 255);
      ASSERT_TRUE(run_until(is_running, 2));

      // death ends it
      send_fade(FFADE_OUT | FFADE_STAYOUT, 255);
      sim_kill(bot_edict);
      ASSERT_TRUE(run_until(is_alive, 10));
      ASSERT_TRUE(bot.blinded_time <= gpGlobals->time);

      // fade that comes after death stays, like for a client, but only until the next death
      sim_kill(bot_edict);
      sim_frame();
      send_fade(FFADE_OUT | FFADE_STAYOUT, 255);
      ASSERT_TRUE(run_until(is_alive, 10));
      ASSERT_TRUE(moved_while_blind(5) < 1);
      sim_kill(bot_edict);
      ASSERT_TRUE(run_until(is_alive, 10));
      ASSERT_TRUE(run_until(is_running, 2));
      PASS();
   }
   return 0;
}

static int test_hearing_scenarios(void)
{
   // 1. Gunshot during long-jump launch approach must not interrupt into the pit
   for (int seed = 0; seed < SEEDS; seed++)
   {
      TEST("hearing: gunshot during jump launch approach does not fall");
      setup_gap(seed);
      pSoundEnt->m_nextthink = 0;
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot_edict->v.health = 100;
      waypoints[3].flags = 0;
      bot.waypoint_goal = 3;
      bot.wpt_goal_type = WPT_GOAL_LOCATION;
      bot.f_waypoint_goal_time = gpGlobals->time + 100;
      ASSERT_TRUE(run_until([]() -> qboolean { return BotIsGoingToJumpLaunch(bot); }, 10));
      run_for(0.02f * (seed % 10));
      CSoundEnt::InsertSound(enemy_edict, CHAN_WEAPON, waypoints[0].origin, 1000, 5.0f, -1, SOUND_TYPE_GUNFIRE, ATTN_NORM);
      for (int k = 0; k < 60; k++)
         sim_frame();
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      ASSERT_TRUE(bot_edict->v.origin.z > -100 && bot_edict->v.deadflag == DEAD_NO);
      PASS();
   }

   // 2. Unreachable combat sound never hijacks navigation
   for (int seed = 0; seed < 4; seed++)
   {
      TEST("hearing: unreachable gunfire ignored");
      setup_world(seed);
      pSoundEnt->m_nextthink = 0;
      add_box(-300, -900, -64, 4000, 900, 0);
      for (int i = 0; i < 8; i++)
      {
         add_waypoint(i, i * 250, 0, 36);
         if (i > 0)
            add_path(i - 1, i);
      }
      add_box(1000, 500, 150, 1400, 890, 200);
      add_waypoint(8, 1200, 700, 236);
      start_bot(Vector(0, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot_edict->v.health = 100;
      bot_edict->v.armorvalue = 100;
      ASSERT_TRUE(run_until([]() -> qboolean { return bot.wpt_goal_type == WPT_GOAL_LOCATION && bot.waypoint_goal != -1; }, 10));
      CSoundEnt::InsertSound(enemy_edict, CHAN_WEAPON, Vector(1200, 700, 236), 1000, 5.0f, -1, SOUND_TYPE_GUNFIRE, ATTN_NORM);
      for (float end = gpGlobals->time + 3.0f; gpGlobals->time < end; )
      {
         sim_frame();
         ASSERT_FALSE(bot.waypoint_goal == 8 && bot.wpt_goal_type == WPT_GOAL_TRACK_SOUND);
      }
      PASS();
   }

   // 3. Expired explosion followed by a door sound keeps the explosion goal
   for (int seed = 0; seed < 4; seed++)
   {
      TEST("hearing: expired explosion does not switch to door");
      setup_world(seed);
      pSoundEnt->m_nextthink = 0;
      add_box(-300, -900, -64, 4000, 900, 0);
      for (int i = 0; i < 12; i++)
      {
         add_waypoint(i, i * 250, 0, 36);
         if (i > 0)
            add_path(i - 1, i);
      }
      start_bot(Vector(0, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot_edict->v.health = 100;
      bot_edict->v.armorvalue = 100;
      bot.bot_skill = 0;
      ASSERT_TRUE(run_until([]() -> qboolean { return bot.wpt_goal_type == WPT_GOAL_LOCATION && bot.waypoint_goal != -1; }, 10));
      CSoundEnt::InsertSound(NULL, CHAN_AUTO, Vector(2500, 0, 36), 1000, 5.0f, -1, SOUND_TYPE_EXPLOSION, ATTN_NORM);
      run_for(0.6f);
      ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_TRACK_SOUND);
      ASSERT_PTR_NULL(bot.pTrackSoundEdict);
      edict_t *door = mock_alloc_edict();
      mock_set_classname(door, "func_door");
      run_for(4.0f);
      int explosion_goal = bot.waypoint_goal;
      CSoundEnt::InsertSound(door, CHAN_BODY, Vector(1000, 0, 36), 1000, 5.0f, -1, SOUND_TYPE_WORLD, ATTN_NORM);
      run_for(1.0f);
      ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_TRACK_SOUND);
      ASSERT_INT(bot.waypoint_goal, explosion_goal);
      ASSERT_PTR_NULL(bot.pTrackSoundEdict);
      PASS();
   }

   // 4. Bot ignores its own explosion
   for (int seed = 0; seed < 4; seed++)
   {
      TEST("hearing: bot ignores its own explosion");
      setup_world(seed);
      pSoundEnt->m_nextthink = 0;
      add_box(-300, -900, -64, 4000, 900, 0);
      for (int i = 0; i < 8; i++)
      {
         add_waypoint(i, i * 250, 0, 36);
         if (i > 0)
            add_path(i - 1, i);
      }
      start_bot(Vector(0, 0, 37));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot_edict->v.health = 100;
      bot_edict->v.armorvalue = 100;
      ASSERT_TRUE(run_until([]() -> qboolean { return bot.wpt_goal_type == WPT_GOAL_LOCATION && bot.waypoint_goal != -1; }, 10));
      SaveSound(NULL, Vector(1000, 0, 36), 1000, CHAN_AUTO, 5.0f, SOUND_TYPE_EXPLOSION, ATTN_NORM, bot_edict);
      run_for(1.0f);
      ASSERT_TRUE(bot.wpt_goal_type != WPT_GOAL_TRACK_SOUND);
      PASS();
   }

   // 5. Moving tracked sound during jump launch approach must not change goal
   for (int seed = 0; seed < 8; seed++)
   {
      TEST("hearing: moving tracked sound during jump launch keeps goal");
      setup_gap(seed);
      pSoundEnt->m_nextthink = 0;
      start_bot(Vector(-500, 0, 40));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot_edict->v.health = 100;
      waypoints[3].flags = 0;
      BotSetTrackSoundGoal(bot, 3, enemy_edict);
      bot.f_waypoint_goal_time = gpGlobals->time + 100;
      ASSERT_TRUE(run_until([]() -> qboolean { return BotIsGoingToJumpLaunch(bot); }, 10));
      CSoundEnt::InsertSound(enemy_edict, CHAN_WEAPON, waypoints[0].origin, 1000, 5.0f, -1, SOUND_TYPE_GUNFIRE, ATTN_NORM);
      for (int k = 0; k < 60; k++)
      {
         sim_frame();
         if (BotIsGoingToJumpLaunch(bot))
            ASSERT_INT(bot.waypoint_goal, 3);
      }
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      ASSERT_TRUE(bot_edict->v.origin.z > -100 && bot_edict->v.deadflag == DEAD_NO);
      PASS();
   }

   return 0;
}

// ============================================================
// High platform without a way down
// ============================================================

static qboolean has_fallen(void) { return bot_edict->v.origin.z < 200; }

static void setup_platform(int seed)
{
   setup_world(seed);
   add_box(-900, -300, -1000, 0, 300, 300);
   add_box(-2000, -2000, -1000, 2000, 2000, 0);
   for (int i = 0; i < 4; i++)
   {
      add_waypoint(i, -800 + 200 * i, 0, 336);
      if (i > 0)
         add_path(i - 1, i);
   }
}

static int test_fall_hurts_ahead(void)
{
   const struct { const char *name; float depth, ceiling, wall; qboolean ducked, hurts; } cases[] = {
      { "BotFallHurtsAhead: high ledge -> TRUE",               300, 0,  0,  FALSE, TRUE },
      { "BotFallHurtsAhead: high ledge, ducked -> TRUE",       300, 0,  0,  TRUE,  TRUE },
      { "BotFallHurtsAhead: low ledge -> FALSE",               150, 0,  0,  FALSE, FALSE },
      { "BotFallHurtsAhead: low ledge, ducked -> FALSE",       150, 0,  0,  TRUE,  FALSE },
      { "BotFallHurtsAhead: high end of a duct -> TRUE",       300, 40, 0,  TRUE,  TRUE },
      { "BotFallHurtsAhead: low end of a duct -> FALSE",       150, 40, 0,  TRUE,  FALSE },
      { "BotFallHurtsAhead: floor one step lower -> FALSE",    17,  0,  0,  FALSE, FALSE },
      { "BotFallHurtsAhead: one step lower, ducked -> FALSE",  17,  0,  0,  TRUE,  FALSE },
      { "BotFallHurtsAhead: edge is behind a wall -> FALSE",   300, 0,  20, FALSE, FALSE },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      setup_world(0);
      add_box(-400, -200, -1100, 10, 200, 0);
      add_box(10, -200, -1100, 800, 200, -c.depth);
      if (c.ceiling > 0)
         add_box(-400, -200, c.ceiling, 60, 200, 200);
      if (c.wall > 0)
         add_box(c.wall, -200, 0, c.wall + 2, 200, 100);
      start_bot(Vector(0, 0, c.ducked ? 18 : 36));
      bot_edict->v.origin = Vector(0, 0, c.ducked ? 18.1f : 36.1f);
      bot_edict->v.flags = (bot_edict->v.flags & ~FL_DUCKING) | (c.ducked ? FL_DUCKING : 0);

      const Vector v_offset(c.wall > 0 ? 60 : 32, 0, 0);
      ASSERT_INT(BotFallHurtsAhead(bot, v_offset, Vector(320, 0, 0)), c.hurts);
      ASSERT_FALSE(BotFallHurtsAhead(bot, v_offset * -1.0f, Vector(-320, 0, 0)));
      PASS();
   }
   return 0;
}

static int test_enemy_below(void)
{
   for (int seed = 0; seed < 4 * SEEDS; seed++)
   {
      TEST("enemy below: bot does not get hurt by falling to it");
      setup_platform(seed);
      if (seed >= SEEDS)
         set_frame_rate(10);
      start_bot(Vector(-300, 0, 337));
      bot.bot_skill = seed % 5;
      skill_settings[bot.bot_skill].random_duck_frequency = 0;
      sim_move_enemy(Vector(1500, 0, 36));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot_edict->v.v_angle = bot_edict->v.angles = Vector(0, 0, 0);

      float time = 0;
      for (float end = gpGlobals->time + 15; gpGlobals->time < end; )
      {
         enemy_edict->v.health = 100;
         sim_frame();
         ASSERT_FALSE(has_fallen());
         time += (bot.pBotEnemy == enemy_edict) ? sim_frame_time : 0;
      }
      ASSERT_TRUE(time > 1);
      PASS();
   }
   return 0;
}

// Walkway high above the floor, turns at the middle
static void setup_walkway(int seed, float width, float turn)
{
   const Vector v_dir = UTIL_AnglesToForward(Vector(0, turn, 0));

   setup_world(seed);
   add_box(-3000, -3000, -1100, 3000, 3000, -1000);
   add_box(-900, -width / 2, -64, width / 2, width / 2, 0);
   for (int i = 0; i < 20; i++)
      add_box(v_dir.x * i * 38 - width / 2, v_dir.y * i * 38 - width / 2, -64, v_dir.x * i * 38 + width / 2, v_dir.y * i * 38 + width / 2, 0);

   add_waypoint(0, -600, 0, 36);
   add_waypoint(1, 0, 0, 36);
   add_waypoint(2, v_dir.x * 300, v_dir.y * 300, 36);
   add_waypoint(3, v_dir.x * 700, v_dir.y * 700, 36);
   for (int i = 0; i < 3; i++)
      add_path(i, i + 1);
   set_goal(3);
}

// Bot stays on the walkway in turns of 90 and 135 degrees. It slides more often when it thinks faster than the default 30 fps.
static int test_turn_on_walkway(void)
{
   static const struct { const char *name; float fps; int max_falls; } cases[] = {
      { "walkway turns: 10 fps", 10, 5 },
      { "walkway turns: 30 fps", 30, 3 },
      { "walkway turns: 60 fps", 60, 7 },
   };

   for (const auto &c : cases)
   {
      int num_falls = 0;

      TEST(c.name);
      for (int seed = 0; seed < 20; seed++)
      {
         setup_walkway(seed, (seed & 1) ? 56 : 90, (seed & 2) ? 90 : -135);
         set_frame_rate(c.fps);
         start_bot(Vector(-600 + 10 * (seed % 10), 0, 37));
         bot.bot_skill = seed % 5;
         num_falls += !run_until(is_at_goal, 12) || sim_player(bot_edict).spawns != 1;
      }
      ASSERT_TRUE(num_falls <= c.max_falls);
      PASS();
   }
   return 0;
}

// Bot turns just before the edge that it has to go over. Many jumps are missed, steering must not make it worse.
static int test_turn_before_edge(void)
{
   static const struct { const char *name; float gap, floor_z, to_edge, turn_x, turn_y; int min_ok; } cases[] = {
      { "turn before edge: jumps over a gap", 100,    0, 60, 220, 381, 28 },
      { "turn before edge: goes down a ledge",  0, -300, 90, 212, 212, 12 },
   };

   for (const auto &c : cases)
   {
      int num_ok = 0;

      TEST(c.name);
      for (int seed = 0; seed < 40; seed++)
      {
         const float side = (seed & 1) ? 1 : -1;

         setup_world(seed);
         add_box(-3000, -3000, -1100, 3000, 3000, -1000);
         add_box(-800, -1000, -64, 0, 1000, 0);
         add_box(c.gap, -1000, c.floor_z - 64, 1000, 1000, c.floor_z);
         add_waypoint(0, -c.to_edge - 400, (c.gap > 0) ? -200 * side : 0, 36);
         add_waypoint(1, -c.to_edge, 0, 36);
         add_waypoint(2, -c.to_edge + c.turn_x, c.turn_y * side, c.floor_z + 36);
         add_waypoint(3, -c.to_edge + c.turn_x + 440, c.turn_y * side, c.floor_z + 36);
         for (int i = 0; i < 3; i++)
            add_path(i, i + 1);
         set_goal(3);
         start_bot(waypoints[0].origin + Vector(3 * (seed % 10), 0, 1), c.floor_z < 0);
         bot.bot_skill = seed % 5;
         num_ok += run_until(is_at_goal, 20) && sim_player(bot_edict).spawns == 1;
      }
      ASSERT_TRUE(num_ok >= c.min_ok);
      PASS();
   }
   return 0;
}

// ============================================================
// Grenades near edges
// ============================================================

// Path along a platform that ends this far behind the bot
static void setup_edge_behind(int seed, float distance)
{
   setup_world(seed);
   add_box(-distance, -300, -1000, 2500, 300, 300);
   add_box(-3000, -3000, -1000, 4000, 3000, 0);
   for (int i = 0; i < 9; i++)
   {
      add_waypoint(i, 250 * i, 0, 336);
      if (i > 0)
         add_path(i - 1, i);
   }
   set_goal(8);
}

static qboolean has_thrown(void) { return sim_player(bot_edict).handgrenades > 0; }

static void add_grenade(const Vector &v_origin, const Vector &v_velocity, float fuse)
{
   edict_t *pGrenade = mock_alloc_edict();
   mock_set_classname(pGrenade, "grenade");
   pGrenade->v.owner = enemy_edict;
   pGrenade->v.origin = v_origin;
   pGrenade->v.velocity = v_velocity;
   pGrenade->v.dmgtime = gpGlobals->time + fuse;
}

static int test_own_grenade(void)
{
   for (int seed = 0; seed < 2 * SEEDS; seed++)
   {
      TEST("own hand grenade: retreat does not go over the edge behind");
      setup_edge_behind(seed, (seed & 1) ? 60 : 130);
      start_bot(Vector(0, 0, 337));
      ASSERT_TRUE(run_until(is_alive, 10));
      bot_edict->v.weapons |= 1u << VALVE_WEAPON_HANDGRENADE;
      bot.m_rgAmmo[sim_ammo_index(VALVE_WEAPON_HANDGRENADE)] = 1;
      bot.v_bot_see_enemy_origin = bot_edict->v.origin + Vector(400 + 30 * seed, 0, 0);
      bot.f_enemy_hidden_time = gpGlobals->time;
      ASSERT_TRUE(run_until(has_thrown, 4));

      const float health = bot_edict->v.health;
      run_for(0.1f);
      ASSERT_TRUE(bot.f_grenade_found_time + 1.0f > gpGlobals->time);
      for (float end = gpGlobals->time + 4; gpGlobals->time < end; )
      {
         sim_frame();
         ASSERT_FALSE(has_fallen());
         ASSERT_TRUE(bot_edict->v.health >= health);
      }
      PASS();
   }
   return 0;
}

static int test_grenade_with_edge_behind(void)
{
   for (int seed = 0; seed < 4 * SEEDS; seed++)
   {
      const qboolean is_flying_at_bot = seed & 1;

      TEST(is_flying_at_bot ? "edge behind: gets away from a flying grenade" : "edge behind: gets away from a grenade on the floor");
      setup_edge_behind(seed, (seed & 2) ? 60 : 220);
      start_bot(Vector(0, 0, 337), (seed & 4) != 0);
      ASSERT_TRUE(run_until(is_alive, 10));
      run_for(0.2f);

      const Vector v_ahead = bot_edict->v.origin + Vector(80 + 6 * seed, 0, -30);
      if (is_flying_at_bot)
         add_grenade(v_ahead + Vector(300, 20, 50), Vector(-350, 0, 0), 2.0f);
      else
         add_grenade(v_ahead, Vector(0, 0, 0), 1.5f);

      for (float end = gpGlobals->time + 3; gpGlobals->time < end; )
      {
         sim_frame();
         ASSERT_FALSE(has_fallen());
      }
      ASSERT_TRUE(bot_edict->v.health > 80);
      PASS();
   }
   return 0;
}

static int test_satchel_below(void)
{
   const int runs = 6 * SEEDS;
   int down = 0;

   TEST("satchel below a high ledge: bots go down the path");
   for (int seed = 0; seed < runs; seed++)
   {
      setup_world(seed);
      add_box(-700, -300, -1000, 0, 300, 260);
      add_box(-2000, -2000, -1000, 3000, 2000, 0);
      add_waypoint(0, -500, 0, 296);
      add_waypoint(1, -100, 0, 296);
      add_waypoint(2, 200, 0, 36);
      add_waypoint(3, 700, 0, 36);
      for (int i = 1; i < 4; i++)
         add_path(i - 1, i);
      set_goal(3);
      start_bot(Vector(-500, 0, 297), (seed & 1) != 0);
      ASSERT_TRUE(run_until(is_alive, 10));

      edict_t *pSatchel = mock_alloc_edict();
      mock_set_classname(pSatchel, "monster_satchel");
      pSatchel->v.origin = Vector(250, 60, 4);
      pSatchel->v.owner = enemy_edict;
      down += run_until([]() -> qboolean { return bot_edict->v.origin.z < 60; }, 30);
   }
   // some look for another way also without the satchel
   ASSERT_TRUE(down > runs / 2);
   PASS();
   return 0;
}

static int test_grenade_after_gap(void)
{
   for (int seed = 0; seed < 4 * SEEDS; seed++)
   {
      const qboolean is_long = seed & 1, is_in_air = (seed & 2) != 0;

      TEST(is_in_air ? "gap: grenade on the other side does not stop the jump" : "gap: bot does not back into it from a grenade");
      if (is_long)
         setup_gap(seed);
      else
         setup_narrow_gap(seed);
      start_bot(Vector(-500, 0, 40));
      if (is_in_air)
         ASSERT_TRUE(run_until([]() -> qboolean { return is_flying() && bot_edict->v.origin.x > (sim_longjump ? 120 : 30); }, 20));
      else
         ASSERT_TRUE(run_until([]() -> qboolean { return bot.stats.runjumps + bot.stats.jumps > 0; }, 20));

      add_grenade(bot_edict->v.origin + Vector(300, 0, 0), Vector(0, 0, 0), 1.6f);
      ASSERT_TRUE(run_until(is_at_goal, 10));
      ASSERT_INT(sim_player(bot_edict).spawns, 1);
      PASS();
   }
   return 0;
}

// ============================================================

int main(void)
{
   int fail = 0;

   printf("=== scenario tests ===\n");
   fail |= test_box_traces();
   fail |= test_edge_friction();
   fail |= test_gap_basic();
   fail |= test_narrow_gap();
   fail |= test_fast_run_up();
   fail |= test_enemy_lost_in_air();
   fail |= test_mine_near_launch();
   fail |= test_teleport_basic();
   fail |= test_teleported_with_tripmine();
   fail |= test_gauss_jump();
   fail |= test_satchel_deadline_in_jump();
   fail |= test_satchel_and_waiting_jump();
   fail |= test_satchel_enemy_when_charging();
   fail |= test_satchel_and_combat_gaussjump();
   fail |= test_satchel_and_held_gauss();
   fail |= test_satchel_after_held_gauss();
   fail |= test_broken_satchel();
   fail |= test_satchel_and_shot_tripmine();
   fail |= test_drop();
   fail |= test_path_down();
   fail |= test_death_in_jump();
   fail |= test_lift_basic();
   fail |= test_enemy_at_lift();
   fail |= test_ladder();
   fail |= test_shaft();
   fail |= test_hatch();
   fail |= test_hatch_not_shot();
   fail |= test_alcove();
   fail |= test_ladder_behind_hole();
   fail |= test_shared_ladder();
   fail |= test_duct();
   fail |= test_breakable();
   fail |= test_death_in_camp();
   fail |= test_item_at_corner();
   fail |= test_zigzag();
   fail |= test_turn_on_walkway();
   fail |= test_turn_before_edge();
   fail |= test_grenade_on_narrow_path();
   fail |= test_unreachable_item();
   fail |= test_moved_in_fight();
   fail |= test_no_shooting();
   fail |= test_black_screen();
   fail |= test_fall_hurts_ahead();
   fail |= test_enemy_below();
   fail |= test_own_grenade();
   fail |= test_grenade_with_edge_behind();
   fail |= test_grenade_after_gap();
   fail |= test_satchel_below();
   fail |= test_hearing_scenarios();
   fail |= test_random_moves();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail;
}
