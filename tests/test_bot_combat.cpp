//
// JK_Botti - unit tests for bot_combat.cpp
//
// test_bot_combat.cpp
//
// Uses the #include-the-.cpp approach to access static functions directly.
//

#include <stdlib.h>
#include <math.h>

// Mock RANDOM functions for deterministic testing
static int mock_random_long_ret = 0;
static float mock_random_float_ret = 0.0f;

#define RANDOM_LONG2 mock_RANDOM_LONG2
#define RANDOM_FLOAT2 mock_RANDOM_FLOAT2

// Include the source file under test (brings in all its headers + static functions)
#include "../bot_combat.cpp"

#undef RANDOM_LONG2
#undef RANDOM_FLOAT2

// Mock implementations - return clamped mock_random_*_ret values
int mock_RANDOM_LONG2(int low, int high)
{
   if (low >= high) return low;
   int val = mock_random_long_ret;
   if (val < low) val = low;
   if (val > high) val = high;
   return val;
}

float mock_RANDOM_FLOAT2(float low, float high)
{
   if (low >= high) return low;
   float val = mock_random_float_ret;
   if (val < low) val = low;
   if (val > high) val = high;
   return val;
}

// Test infrastructure
#include "engine_mock.h"
#include "test_common.h"
#include "box_world.h"

// ============================================================
// Test helpers
// ============================================================

// Weapon that bot has switched to
static char last_selected_item[64];

void FakeClientCommand(edict_t *, const char *arg1, const char *, const char *)
{
   safe_strcopy(last_selected_item, sizeof(last_selected_item), arg1);
}

static qboolean mock_is_leaving_water = FALSE;
qboolean BotIsLeavingWater(const bot_t &) { return mock_is_leaving_water; }

void BotSetTrackSoundGoal(bot_t &pBot, int waypoint, edict_t *pTrackSoundEdict)
{
   float track_time = mock_RANDOM_FLOAT2(skill_settings[pBot.bot_skill].track_sound_time_min, skill_settings[pBot.bot_skill].track_sound_time_max);
   pBot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   pBot.waypoint_goal = waypoint;
   pBot.pTrackSoundEdict = pTrackSoundEdict;
   pBot.f_track_sound_time = gpGlobals->time + track_time;
}

static void setup_skill_settings(void)
{
   mock_random_long_ret = 0;
   mock_random_float_ret = 0.0f;

   InitWeaponSelect(SUBMOD_HLDM);

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].turn_skill = 3.0 + i;
      skill_settings[i].turn_slowness = 2.0;
      skill_settings[i].updown_turn_ration = 2.0;
      skill_settings[i].react_delay_min = 0.1;
      skill_settings[i].react_delay_max = 0.3;
      skill_settings[i].hearing_sensitivity = 1.0 - i * 0.15;
      skill_settings[i].ping_emu_latency = 0.05 + i * 0.05;
      skill_settings[i].ping_emu_speed_varitation = 0.1;
      skill_settings[i].ping_emu_position_varitation = 5.0;
      skill_settings[i].respawn_react_delay = 1.0;
      skill_settings[i].shootcone_diameter = 20.0;
      skill_settings[i].shootcone_minangle = 10.0;
      skill_settings[i].weaponchange_rate_min = 0.5;
      skill_settings[i].weaponchange_rate_max = 1.0;
      skill_settings[i].track_sound_time_min = 2.0;
      skill_settings[i].track_sound_time_max = 5.0;
   }
}

// Is bot told to look at the point? HL pitch is positive downwards.
static qboolean is_aiming_at(const bot_t &pBot, const Vector &v_point)
{
   const Vector v_aim = v_point - GetGunPosition(pBot.pEdict);
   const double pitch = -atan2(v_aim.z, hypot(v_aim.x, v_aim.y)) * 180 / M_PI;
   const double yaw = atan2(v_aim.y, v_aim.x) * 180 / M_PI;

   return fabs(pBot.pEdict->v.idealpitch - pitch) < 0.1 && fabs(pBot.pEdict->v.ideal_yaw - yaw) < 0.1;
}

// Turns bot for one frame, starting without motion from angles 0, 0
static void turn_from_rest(bot_t &pBot, float ideal_pitch, float ideal_yaw)
{
   entvars_t &v = pBot.pEdict->v;

   v.v_angle = Vector(0, 0, 0);
   v.pitch_speed = v.yaw_speed = 0;
   v.idealpitch = ideal_pitch;
   v.ideal_yaw = ideal_yaw;
   BotPointGun(pBot);
}

static int weapon_index(int iId);

static void setup_bot_for_test(bot_t &pBot, edict_t *pEdict)
{
   memset(&pBot, 0, sizeof(pBot));
   pBot.pEdict = pEdict;
   pBot.is_used = TRUE;
   pBot.bot_skill = 2; // mid skill
   pBot.curr_waypoint_index = -1;
   pBot.waypoint_goal = -1;
   pBot.current_weapon_index = -1;
   pBot.f_primary_charging = -1;
   pBot.f_secondary_charging = -1;
   pBot.f_bot_see_enemy_time = -1;
   pBot.v_bot_see_enemy_origin = Vector(-99999, -99999, -99999);
   pBot.f_frame_time = 0.01;
   pBot.f_max_speed = 320.0;

   pEdict->v.origin = Vector(0, 0, 0);
   pEdict->v.v_angle = Vector(0, 0, 0);
   pEdict->v.view_ofs = Vector(0, 0, 28);
   pEdict->v.health = 100;
   pEdict->v.deadflag = DEAD_NO;
   pEdict->v.takedamage = DAMAGE_YES;
   pEdict->v.solid = SOLID_BBOX;
   pEdict->v.flags = FL_CLIENT | FL_FAKECLIENT;
}

static edict_t *create_enemy_player(const Vector &origin)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "player");
   e->v.origin = origin;
   e->v.health = 100;
   e->v.deadflag = DEAD_NO;
   e->v.takedamage = DAMAGE_YES;
   e->v.solid = SOLID_BBOX;
   e->v.flags = FL_CLIENT;
   e->v.view_ofs = Vector(0, 0, 28);

   // Set player data so IsPlayerChatProtected returns FALSE
   int pidx = ENTINDEX(e) - 1;
   if (pidx >= 0 && pidx < 32)
      players[pidx].last_time_not_facing_wall = gpGlobals->time;

   return e;
}

static edict_t *create_breakable(const Vector &origin, float health)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "func_breakable");
   e->v.origin = origin;
   e->v.health = health;
   e->v.takedamage = DAMAGE_YES;
   e->v.solid = SOLID_BSP;
   e->v.deadflag = DEAD_NO;
   e->v.absmin = origin - Vector(16, 16, 16);
   e->v.size = Vector(32, 32, 32);
   e->v.mins = origin - Vector(16, 16, 16);
   e->v.maxs = origin + Vector(16, 16, 16);
   return e;
}

// Trace function that always reports "no hit"
static void trace_nohit(const float *v1, const float *v2,
                        int fNoMonsters, int hullNumber,
                        edict_t *pentToSkip, TraceResult *ptr)
{
   (void)v1; (void)v2; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   ptr->flFraction = 1.0f;
   ptr->pHit = NULL;
   ptr->vecEndPos[0] = v2[0];
   ptr->vecEndPos[1] = v2[1];
   ptr->vecEndPos[2] = v2[2];
}

// Trace context for targeted breakable
static edict_t *g_trace_hit_edict = NULL;

// Trace function that reports hitting a specific edict on hull traces
static void trace_hit_breakable_hull(const float *v1, const float *v2,
                                     int fNoMonsters, int hullNumber,
                                     edict_t *pentToSkip, TraceResult *ptr)
{
   (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   ptr->flFraction = 0.5f;
   ptr->pHit = g_trace_hit_edict;
   ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
   ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
   ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
}

// Trace function that reports a partial hit (for feet/center blocked scenarios)
static void trace_partial_hit(const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
{
   (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   ptr->flFraction = 0.5f;
   ptr->pHit = NULL;
   ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
   ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
   ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
}

// Give a bot a weapon
static void give_bot_weapon(bot_t &pBot, int weapon_id, int clip, int ammo1, int ammo2)
{
   pBot.current_weapon.iId = weapon_id;
   pBot.current_weapon.iClip = clip;
   pBot.current_weapon.iAmmo1 = ammo1;
   pBot.current_weapon.iAmmo2 = ammo2;

   // Set the weapon_defs entry
   weapon_defs[weapon_id].iId = weapon_id;

   // Also set ammo in the ammo array
   if (weapon_id < MAX_WEAPONS)
   {
      // Set ammo indices based on weapon_defs
      int ammo1_idx = weapon_defs[weapon_id].iAmmo1;
      int ammo2_idx = weapon_defs[weapon_id].iAmmo2;
      if (ammo1_idx >= 0 && ammo1_idx < MAX_AMMO_SLOTS)
         pBot.m_rgAmmo[ammo1_idx] = ammo1;
      if (ammo2_idx >= 0 && ammo2_idx < MAX_AMMO_SLOTS)
         pBot.m_rgAmmo[ammo2_idx] = ammo2;
   }
}

// ============================================================
// Group 7: Small remaining functions
// ============================================================

static int test_get_modified_enemy_distance(void)
{
   printf("GetModifiedEnemyDistance:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("z component scaled by updown_turn_ration");
   Vector dist(100, 200, 50);
   Vector result = GetModifiedEnemyDistance(testbot, dist);
   ASSERT_FLOAT_NEAR(result.x, 100.0, 0.01);
   ASSERT_FLOAT_NEAR(result.y, 200.0, 0.01);
   ASSERT_FLOAT_NEAR(result.z, 50.0 * skill_settings[testbot.bot_skill].updown_turn_ration, 0.01);
   PASS();

   return 0;
}

static int test_bot_reset_reaction_time(void)
{
   printf("BotResetReactionTime:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("normal reaction time set");
   BotResetReactionTime(testbot, FALSE);
   ASSERT_TRUE(testbot.f_reaction_target_time > gpGlobals->time);
   (void)testbot.f_reaction_target_time;
   PASS();

   TEST("slow reaction time is longer");
   BotResetReactionTime(testbot, TRUE);
   // slow reaction multiplies delay by 4
   // With RANDOM_FLOAT2 returning low, slow should be 4x the min delay
   ASSERT_TRUE(testbot.f_reaction_target_time > gpGlobals->time);
   PASS();

   TEST("f_next_find_visible_sound_enemy_time set");
   ASSERT_FLOAT_NEAR(testbot.f_next_find_visible_sound_enemy_time, gpGlobals->time + 0.2f, 0.01);
   PASS();

   return 0;
}

// ============================================================
// Group 1: Position data & prediction
// ============================================================

static int test_free_posdata_list(void)
{
   printf("free_posdata_list:\n");
   mock_reset();
   setup_skill_settings();

   TEST("clears player posdata");
   // Set up some posdata for player index 0
   players[0].posdata_mem[0].inuse = TRUE;
   players[0].posdata_mem[0].time = 5.0;
   players[0].posdata_mem[0].origin = Vector(100, 0, 0);
   players[0].posdata_mem[0].older = NULL;
   players[0].posdata_mem[0].newer = NULL;
   players[0].position_latest = &players[0].posdata_mem[0];
   players[0].position_oldest = &players[0].posdata_mem[0];

   free_posdata_list(0);

   ASSERT_PTR_NULL(players[0].position_latest);
   ASSERT_PTR_NULL(players[0].position_oldest);
   PASS();

   return 0;
}

static int test_gather_player_data(void)
{
   printf("GatherPlayerData:\n");
   mock_reset();
   setup_skill_settings();

   TEST("NULL edict skipped");
   GatherPlayerData(NULL);
   for (int i = 0; i < 32; i++)
      ASSERT_PTR_NULL(players[i].position_latest);
   PASS();

   TEST("FL_PROXY edict skipped");
   edict_t *proxy = mock_alloc_edict();
   proxy->v.flags = FL_CLIENT | FL_PROXY;
   GatherPlayerData(proxy);
   // player index = ENTINDEX(proxy) - 1
   int pidx = ENTINDEX(proxy) - 1;
   ASSERT_PTR_NULL(players[pidx].position_latest);
   PASS();

   mock_reset();
   setup_skill_settings();

   TEST("normal player data gathered");
   edict_t *player = mock_alloc_edict();
   player->v.flags = FL_CLIENT;
   player->v.origin = Vector(100, 200, 300);
   player->v.velocity = Vector(10, 20, 0);
   player->v.health = 100;
   player->v.deadflag = DEAD_NO;
   pidx = ENTINDEX(player) - 1;

   GatherPlayerData(player);

   ASSERT_PTR_NOT_NULL(players[pidx].position_latest);
   ASSERT_FLOAT_NEAR(players[pidx].position_latest->origin.x, 100.0, 0.01);
   ASSERT_FLOAT_NEAR(players[pidx].position_latest->origin.y, 200.0, 0.01);
   ASSERT_FLOAT_NEAR(players[pidx].position_latest->time, gpGlobals->time, 0.01);
   PASS();

   TEST("time trimming removes old entries");
   // Advance time far enough that old data gets trimmed
   gpGlobals->time = 100.0;
   player->v.origin = Vector(500, 600, 700);
   GatherPlayerData(player);
   // The old entry (at time 10.0) should be trimmed since cutoff is 100.0 - (max latency + 0.1)
   ASSERT_PTR_NOT_NULL(players[pidx].position_latest);
   ASSERT_FLOAT_NEAR(players[pidx].position_latest->time, 100.0, 0.01);
   PASS();

   return 0;
}

static int test_prediction_velocity_variation(void)
{
   printf("AddPredictionVelocityVaritation:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("zero velocity returns unchanged");
   Vector zero(0, 0, 0);
   Vector result = AddPredictionVelocityVaritation(testbot, zero);
   ASSERT_FLOAT_NEAR(result.x, 0.0, 0.01);
   ASSERT_FLOAT_NEAR(result.y, 0.0, 0.01);
   ASSERT_FLOAT_NEAR(result.z, 0.0, 0.01);
   PASS();

   TEST("nonzero velocity applies variance");
   Vector vel(100, 0, 0);
   result = AddPredictionVelocityVaritation(testbot, vel);
   // Result should be vel normalized * (length * random(minvar, maxvar))
   // With mock random returning low, minvar = 1.0 - variation
   ASSERT_TRUE(result.Length() > 0);
   PASS();

   return 0;
}

static int test_prediction_position_variation(void)
{
   printf("AddPredictionPositionVaritation:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("returns non-zero vector when position_varitation > 0");
   Vector result = AddPredictionPositionVaritation(testbot);
   // With non-zero ping_emu_position_varitation, result should not be zero
   // (unless random angles happen to produce a zero forward vector, which is extremely unlikely)
   ASSERT_TRUE(result.Length() > 0 || skill_settings[testbot.bot_skill].ping_emu_position_varitation == 0);
   PASS();

   return 0;
}

static int test_trace_predicted_movement(void)
{
   printf("TracePredictedMovement:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));

   mock_trace_hull_fn = trace_nohit;

   TEST("without_velocity returns v_src unchanged");
   Vector src(100, 200, 300);
   Vector vel(50, 0, 0);
   Vector result = TracePredictedMovement(testbot, pEnemy, src, vel, 1.0, FALSE, TRUE);
   ASSERT_FLOAT_NEAR(result.x, 100.0, 0.01);
   ASSERT_FLOAT_NEAR(result.y, 200.0, 0.01);
   ASSERT_FLOAT_NEAR(result.z, 300.0, 0.01);
   PASS();

   TEST("with velocity adjusts position");
   result = TracePredictedMovement(testbot, pEnemy, src, vel, 1.0, FALSE, FALSE);
   // Result should differ from src since velocity is applied
   ASSERT_TRUE(fabs(result.x - src.x) > 0.1 || fabs(result.y - src.y) > 0.1 || fabs(result.z - src.z) > 0.1);
   PASS();

   TEST("trace hit adjusts z only");
   // Use a trace that reports a hit partway
   mock_trace_hull_fn = trace_partial_hit;
   result = TracePredictedMovement(testbot, pEnemy, src, Vector(0, 0, -100), 1.0, FALSE, FALSE);
   // Vertical speed does not vary, position varies (5, 0, 0): moves to (105, 200, 200), trace ends half way
   ASSERT_FLOAT_NEAR(result.x, 105.0, 0.01);
   ASSERT_FLOAT_NEAR(result.y, 200.0, 0.01);
   ASSERT_FLOAT_NEAR(result.z, 250.0, 0.01);
   PASS();

   return 0;
}

static int test_get_predicted_player_position(void)
{
   printf("GetPredictedPlayerPosition:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_hull_fn = trace_nohit;
   mock_trace_line_fn = trace_nohit;

   TEST("FNullEnt returns zero vector");
   Vector result = GetPredictedPlayerPosition(testbot, NULL);
   ASSERT_FLOAT_NEAR(result.x, 0.0, 0.01);
   ASSERT_FLOAT_NEAR(result.y, 0.0, 0.01);
   PASS();

   TEST("no posdata returns UTIL_GetOrigin");
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   result = GetPredictedPlayerPosition(testbot, pEnemy);
   ASSERT_FLOAT_NEAR(result.x, 200.0, 0.01);
   PASS();

   // Set up posdata for the enemy
   int pidx = ENTINDEX(pEnemy) - 1;

   TEST("exact time match returns traced position");
   memset(players[pidx].posdata_mem, 0, sizeof(players[pidx].posdata_mem));
   posdata_t *node = &players[pidx].posdata_mem[0];
   node->inuse = TRUE;
   node->time = gpGlobals->time - skill_settings[testbot.bot_skill].ping_emu_latency;
   node->origin = Vector(180, 0, 0);
   node->velocity = Vector(10, 0, 0);
   node->was_alive = TRUE;
   node->older = NULL;
   node->newer = NULL;
   players[pidx].position_latest = node;
   players[pidx].position_oldest = node;

   result = GetPredictedPlayerPosition(testbot, pEnemy, TRUE); // without_velocity
   ASSERT_FLOAT_NEAR(result.x, 180.0, 0.01); // without_velocity returns position as-is
   PASS();

   TEST("older==NULL uses position_oldest");
   // Both nodes have a time newer than prediction time
   node->time = gpGlobals->time - 0.01;
   posdata_t *latest = &players[pidx].posdata_mem[1];
   latest->inuse = TRUE;
   latest->time = gpGlobals->time;
   latest->origin = Vector(190, 0, 0);
   latest->was_alive = TRUE;
   latest->older = node;
   node->newer = latest;
   players[pidx].position_latest = latest;
   result = GetPredictedPlayerPosition(testbot, pEnemy, TRUE);
   ASSERT_FLOAT_NEAR(result.x, 180.0, 0.01);
   PASS();

   TEST("newer==NULL creates temp from current edict state");
   // Set up two nodes: one very old
   posdata_t *node2 = &players[pidx].posdata_mem[1];
   memset(node2, 0, sizeof(*node2));
   node2->inuse = TRUE;
   node2->time = gpGlobals->time - 5.0; // very old, older than prediction time
   node2->origin = Vector(100, 0, 0);
   node2->velocity = Vector(5, 0, 0);
   node2->was_alive = TRUE;
   node2->older = NULL;
   node2->newer = NULL; // newer is NULL => triggers newertmp path

   node->time = gpGlobals->time - 5.0; // also old
   node->older = node2;
   node->newer = NULL;
   node2->newer = node;

   players[pidx].position_latest = node;
   players[pidx].position_oldest = node2;

   // Prediction time is gpGlobals->time - latency, which is newer than both nodes
   // Loop: newer = position_latest (node), node->time < prediction_time? yes (both are old)
   // so older = node, newer = node->newer = NULL => triggers newertmp path
   result = GetPredictedPlayerPosition(testbot, pEnemy, TRUE);
   // From 180 at 5 seconds ago to 200 now, latency is 0.15 seconds
   ASSERT_FLOAT_NEAR(result.x, 180.0 + 20.0 * (5.0 - 0.15) / 5.0, 0.01);
   PASS();

   TEST("dead/alive mixing: newer dead, older alive uses newer");
   memset(players[pidx].posdata_mem, 0, sizeof(players[pidx].posdata_mem));
   posdata_t *nodeA = &players[pidx].posdata_mem[0];
   posdata_t *nodeB = &players[pidx].posdata_mem[1];

   float pred_time = gpGlobals->time - skill_settings[testbot.bot_skill].ping_emu_latency;

   // nodeA (latest) is newer than pred_time, nodeB (oldest) is older
   nodeA->inuse = TRUE;
   nodeA->time = pred_time + 0.01;
   nodeA->origin = Vector(200, 0, 0);
   nodeA->velocity = Vector(0, 0, 0);
   nodeA->was_alive = FALSE; // dead newer
   nodeA->newer = NULL;
   nodeA->older = nodeB;

   nodeB->inuse = TRUE;
   nodeB->time = pred_time - 0.01;
   nodeB->origin = Vector(150, 0, 0);
   nodeB->velocity = Vector(0, 0, 0);
   nodeB->was_alive = TRUE; // alive older
   nodeB->newer = nodeA;
   nodeB->older = NULL;

   players[pidx].position_latest = nodeA;
   players[pidx].position_oldest = nodeB;

   result = GetPredictedPlayerPosition(testbot, pEnemy, TRUE);
   // newer dead, older alive => uses newer origin
   ASSERT_FLOAT_NEAR(result.x, 200.0, 1.0);
   PASS();

   TEST("dead/alive mixing: older dead, newer alive uses older");
   nodeA->was_alive = TRUE;  // alive newer
   nodeB->was_alive = FALSE; // dead older
   result = GetPredictedPlayerPosition(testbot, pEnemy, TRUE);
   // older dead, newer alive => uses older origin
   ASSERT_FLOAT_NEAR(result.x, 150.0, 1.0);
   PASS();

   TEST("total_diff==0 uses newer");
   // Called directly, search of time slots handles exact match by itself
   nodeA->time = pred_time;
   nodeB->time = pred_time;
   result = GetPredictedPlayerPosition_Interpolate(testbot, pEnemy, nodeA, nodeB, pred_time, TRUE);
   ASSERT_FLOAT_NEAR(result.x, 200.0, 0.01);
   PASS();

   TEST("self-cycle in posdata does not hang");
   memset(players[pidx].posdata_mem, 0, sizeof(players[pidx].posdata_mem));
   posdata_t *selfnode = &players[pidx].posdata_mem[0];
   selfnode->inuse = TRUE;
   selfnode->time = gpGlobals->time + 100; // far in the future
   selfnode->origin = Vector(170, 0, 0);
   selfnode->older = selfnode; // SELF-CYCLE
   selfnode->newer = NULL;
   players[pidx].position_latest = selfnode;
   players[pidx].position_oldest = selfnode;

   result = GetPredictedPlayerPosition(testbot, pEnemy, TRUE);
   ASSERT_FLOAT_NEAR(result.x, 170.0, 0.01);
   PASS();

   return 0;
}

// ============================================================
// Group 2: Aiming
// ============================================================

static int test_bot_aims_at_something(void)
{
   printf("BotAimsAtSomething:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("no enemy returns FALSE");
   testbot.pBotEnemy = NULL;
   ASSERT_INT(BotAimsAtSomething(testbot), FALSE);
   PASS();

   TEST("with visible enemy returns TRUE");
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   mock_trace_line_fn = trace_nohit;
   // Need posdata for GetPredictedPlayerPosition
   ASSERT_INT(BotAimsAtSomething(testbot), TRUE);
   PASS();

   return 0;
}

static int test_bot_point_gun(void)
{
   printf("BotPointGun:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("turns fast for combat longjump");
   pBotEdict->v.idealpitch = 0.0;
   pBotEdict->v.ideal_yaw = 90.0;
   BotPointGun(testbot);
   float slow_yaw = pBotEdict->v.v_angle.y;
   pBotEdict->v.v_angle = Vector(0, 0, 0);
   pBotEdict->v.yaw_speed = pBotEdict->v.pitch_speed = 0;
   testbot.jump_state = JUMP_RUN_UP;
   testbot.jump_link.src = JUMP_DODGE;
   BotPointGun(testbot);
   ASSERT_TRUE(pBotEdict->v.v_angle.y > slow_yaw);
   testbot.jump_state = JUMP_NONE;
   PASS();

   TEST("aim speed at enemy depends on weapon aim_speed");
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   mock_trace_line_fn = trace_nohit;
   give_bot_weapon(testbot, VALVE_WEAPON_GLOCK, 17, 50, 0);
   // turn settings of best skill and default bot think rate
   skill_settings[testbot.bot_skill].turn_skill = 4.0;
   skill_settings[testbot.bot_skill].turn_slowness = 1.0;
   testbot.f_frame_time = 1.0 / 30.0;
   bot_weapon_select_t *pSelect = GetWeaponSelect(VALVE_WEAPON_GLOCK);
   ASSERT_PTR_NOT_NULL(pSelect);
   pSelect->aim_speed = 0.0;
   turn_from_rest(testbot, 5.0, 10.0);
   float lazy_yaw = pBotEdict->v.v_angle.y;
   pSelect->aim_speed = 0.5;
   turn_from_rest(testbot, 5.0, 10.0);
   float half_yaw = pBotEdict->v.v_angle.y;
   pSelect->aim_speed = 1.0;
   turn_from_rest(testbot, 5.0, 10.0);
   float enemy_yaw = pBotEdict->v.v_angle.y;
   ASSERT_TRUE(lazy_yaw > 0);
   ASSERT_TRUE(half_yaw > lazy_yaw);
   ASSERT_TRUE(enemy_yaw > half_yaw);
   PASS();

   TEST("turns to waypoint slower than to enemy");
   testbot.pBotEnemy = NULL;
   testbot.curr_waypoint_index = 5;
   turn_from_rest(testbot, 5.0, 10.0);
   float waypoint_yaw = pBotEdict->v.v_angle.y;
   ASSERT_TRUE(waypoint_yaw > 0);
   ASSERT_TRUE(waypoint_yaw < enemy_yaw);
   PASS();

   TEST("turns slowest without enemy, waypoint and item");
   testbot.curr_waypoint_index = -1;
   testbot.pBotPickupItem = NULL;
   turn_from_rest(testbot, 5.0, 10.0);
   ASSERT_TRUE(pBotEdict->v.v_angle.y > 0);
   ASSERT_TRUE(pBotEdict->v.v_angle.y < waypoint_yaw);
   testbot.pBotPickupItem = pEnemy;
   turn_from_rest(testbot, 5.0, 10.0);
   ASSERT_FLOAT(pBotEdict->v.v_angle.y, waypoint_yaw);
   PASS();

   return 0;
}

static int test_bot_aim_pre(void)
{
   printf("BotAimPre:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("normal path wraps angles");
   pBotEdict->v.idealpitch = 400.0; // should be wrapped
   pBotEdict->v.ideal_yaw = -400.0;
   BotAimPre(testbot);
   ASSERT_TRUE(pBotEdict->v.idealpitch >= -180.0 && pBotEdict->v.idealpitch <= 180.0);
   ASSERT_TRUE(pBotEdict->v.ideal_yaw >= -180.0 && pBotEdict->v.ideal_yaw <= 180.0);
   PASS();

   TEST("special shoot angle swap");
   testbot.b_set_special_shoot_angle = TRUE;
   testbot.f_special_shoot_angle = 45.0;
   pBotEdict->v.v_angle = Vector(10.0, 0, 0);
   pBotEdict->v.idealpitch = 10.0;
   pBotEdict->v.ideal_yaw = 0;
   pBotEdict->v.pitch_speed = 0;
   pBotEdict->v.yaw_speed = 0;
   BotAimPre(testbot);
   // After swap: v_angle.x = 45.0, f_special_shoot_angle = 10.0
   ASSERT_FLOAT_NEAR(pBotEdict->v.v_angle.x, 45.0, 0.01);
   ASSERT_FLOAT_NEAR(pBotEdict->v.v_angle.z, 0.0, 0.01);
   ASSERT_FLOAT_NEAR(pBotEdict->v.angles.x, -15.0, 0.01);
   ASSERT_FLOAT_NEAR(testbot.f_special_shoot_angle, 10.0, 0.01);
   PASS();

   return 0;
}

static int test_bot_aim_post(void)
{
   printf("BotAimPost:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("M249 ducking recoil");
   testbot.current_weapon.iId = GEARBOX_WEAPON_M249;
   testbot.f_recoil = 8.0;
   pBotEdict->v.flags |= FL_DUCKING;
   BotAimPost(testbot);
   // recoil was 8.0, ducking divides by 4 = 2.0, then added to punchangle
   ASSERT_FLOAT_NEAR(pBotEdict->v.punchangle.x, 2.0, 0.01);
   ASSERT_FLOAT_NEAR(testbot.f_recoil, 0.0, 0.01);
   PASS();

   TEST("eagle recoil with secondary state");
   pBotEdict->v.punchangle.x = 0;
   testbot.current_weapon.iId = GEARBOX_WEAPON_EAGLE;
   testbot.eagle_secondary_state = 1;
   testbot.f_recoil = 15.0;
   pBotEdict->v.flags &= ~FL_DUCKING;
   BotAimPost(testbot);
   // recoil 15.0 / 15 = 1.0
   ASSERT_FLOAT_NEAR(pBotEdict->v.punchangle.x, 1.0, 0.01);
   PASS();

   TEST("normal recoil (no special weapon)");
   pBotEdict->v.punchangle.x = 0;
   testbot.current_weapon.iId = VALVE_WEAPON_GLOCK;
   testbot.f_recoil = 5.0;
   BotAimPost(testbot);
   ASSERT_FLOAT_NEAR(pBotEdict->v.punchangle.x, 5.0, 0.01);
   PASS();

   TEST("special angle restore");
   pBotEdict->v.punchangle.x = 0;
   testbot.b_set_special_shoot_angle = TRUE;
   testbot.f_special_shoot_angle = 30.0;
   pBotEdict->v.v_angle = Vector(5.0, 0, 0);
   testbot.current_weapon.iId = VALVE_WEAPON_GLOCK;
   testbot.f_recoil = 0;
   BotAimPost(testbot);
   // After restore: v_angle.x = 30.0, b_set_special_shoot_angle = FALSE
   ASSERT_FLOAT_NEAR(pBotEdict->v.v_angle.x, 30.0, 0.01);
   ASSERT_FLOAT_NEAR(pBotEdict->v.v_angle.z, 0.0, 0.01);
   ASSERT_FLOAT_NEAR(pBotEdict->v.angles.x, -10.0, 0.01);
   ASSERT_INT(testbot.b_set_special_shoot_angle, FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_special_shoot_angle, 0.0, 0.01);
   PASS();

   return 0;
}

// ============================================================
// Group 3: Hearing & sound enemy
// ============================================================

static int test_hearing_sensitivity(void)
{
   printf("BotUpdateHearingSensitivity / BotGetHearingSensitivity:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   testbot.f_current_hearing_sensitivity = skill_settings[BEST_BOT_LEVEL].hearing_sensitivity;

   TEST("with enemy: set to best");
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   BotUpdateHearingSensitivity(testbot);
   ASSERT_FLOAT_NEAR(testbot.f_current_hearing_sensitivity,
                      skill_settings[BEST_BOT_LEVEL].hearing_sensitivity, 0.01);
   PASS();

   TEST("without enemy: decrease + clamp");
   testbot.pBotEnemy = NULL;
   testbot.f_frame_time = 10.0; // very large frame time to force below clamp
   BotUpdateHearingSensitivity(testbot);
   // Should be clamped to skill level
   ASSERT_FLOAT_NEAR(testbot.f_current_hearing_sensitivity,
                      skill_settings[testbot.bot_skill].hearing_sensitivity, 0.01);
   PASS();

   TEST("BotGetHearingSensitivity returns at least skill level");
   testbot.f_current_hearing_sensitivity = 0; // below skill level
   float sens = BotGetHearingSensitivity(testbot);
   ASSERT_FLOAT_NEAR(sens, skill_settings[testbot.bot_skill].hearing_sensitivity, 0.01);
   PASS();

   TEST("BotGetHearingSensitivity returns current if above skill level");
   testbot.f_current_hearing_sensitivity = skill_settings[testbot.bot_skill].hearing_sensitivity + 0.5;
   sens = BotGetHearingSensitivity(testbot);
   ASSERT_FLOAT_NEAR(sens, skill_settings[testbot.bot_skill].hearing_sensitivity + 0.5, 0.01);
   PASS();

   return 0;
}

static int test_find_visible_sound_enemy(void)
{
   printf("BotFindVisibleSoundEnemy:\n");
   mock_reset();
   setup_skill_settings();

   // Set up sound entity
   static CSoundEnt soundEnt;
   pSoundEnt = &soundEnt;
   pSoundEnt->Initialize();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   // Put bot in bots[] array so iBotOwner check works
   int bot_idx = 0;
   bots[bot_idx] = testbot;
   bots[bot_idx].pEdict = pBotEdict;

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   // Create an enemy player near a sound
   edict_t *pEnemy = create_enemy_player(Vector(300, 0, 0));

   TEST("enemy near sound detected");
   // Insert a sound near the enemy (channel must be != 0 for allocation)
   CSoundEnt::InsertSound(pEnemy, 1, Vector(300, 0, 0), 2000, 5.0, -1);
   edict_t *found = BotFindVisibleSoundEnemy(bots[bot_idx]);
   ASSERT_PTR_EQ(found, pEnemy);
   PASS();

   TEST("bot's own sound ignored");
   pSoundEnt->Initialize(); // clear sounds
   CSoundEnt::InsertSound(pEnemy, 1, Vector(300, 0, 0), 2000, 5.0, bot_idx); // owner = this bot
   found = BotFindVisibleSoundEnemy(bots[bot_idx]);
   ASSERT_PTR_NULL(found);
   PASS();

   TEST("sound too far not heard");
   pSoundEnt->Initialize();
   // volume=1, sensitivity ~1.0 => hearable range = 1.0
   // distance = 300 >> 1
   CSoundEnt::InsertSound(pEnemy, 1, Vector(300, 0, 0), 1, 5.0, -1);
   found = BotFindVisibleSoundEnemy(bots[bot_idx]);
   ASSERT_PTR_NULL(found);
   PASS();

   TEST("no enemy near sound location");
   pSoundEnt->Initialize();
   // Sound at (5000, 5000, 0), no enemy within 512 units
   CSoundEnt::InsertSound(pEnemy, 1, Vector(5000, 5000, 0), 99999, 5.0, -1);
   found = BotFindVisibleSoundEnemy(bots[bot_idx]);
   ASSERT_PTR_NULL(found);
   PASS();

   TEST("farther sound skipped when closer already found");
   pSoundEnt->Initialize();
   // Insert a close sound first
   CSoundEnt::InsertSound(pEnemy, 1, Vector(300, 0, 0), 2000, 5.0, -1);
   // Insert a farther sound
   CSoundEnt::InsertSound(pEnemy, 2, Vector(800, 0, 0), 2000, 5.0, -1);
   found = BotFindVisibleSoundEnemy(bots[bot_idx]);
   // Should find enemy from closer sound
   ASSERT_PTR_EQ(found, pEnemy);
   PASS();

   TEST("enemy not visible from bot skipped");
   pSoundEnt->Initialize();
   CSoundEnt::InsertSound(pEnemy, 1, Vector(300, 0, 0), 2000, 5.0, -1);
   // Make enemy not visible
   mock_trace_line_fn = trace_partial_hit;
   found = BotFindVisibleSoundEnemy(bots[bot_idx]);
   ASSERT_PTR_NULL(found);
   mock_trace_line_fn = trace_nohit;
   PASS();

   TEST("visible sound enemy keeps 1x range (no combat multiplier)");
   pSoundEnt->Initialize();
   edict_t *pFarEnemy = create_enemy_player(Vector(1500, 0, 0));
   // With sensitivity=1.0 and volume=1000, 1x range is 1000 (2x gunfire would be 2000)
   bots[bot_idx].f_current_hearing_sensitivity = 1.0f;
   skill_settings[bots[bot_idx].bot_skill].hearing_sensitivity = 1.0f;
   CSoundEnt::InsertSound(pFarEnemy, CHAN_WEAPON, Vector(1500, 0, 0), 1000, 5.0, -1, SOUND_TYPE_GUNFIRE, ATTN_NORM);
   found = BotFindVisibleSoundEnemy(bots[bot_idx]);
   ASSERT_PTR_NULL(found);
   PASS();

   pSoundEnt = NULL;
   return 0;
}

// ============================================================
// Group 4: Enemy detection expanded
// ============================================================

static int test_are_team_mates(void)
{
   printf("AreTeamMates:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *p1 = mock_alloc_edict();
   edict_t *p2 = mock_alloc_edict();
   p1->v.flags = FL_CLIENT;
   p2->v.flags = FL_CLIENT;

   TEST("teamplay off returns FALSE");
   is_team_play = FALSE;
   ASSERT_INT(AreTeamMates(p1, p2), FALSE);
   PASS();

   TEST("teamplay on, same team returns TRUE");
   is_team_play = TRUE;
   // mock_pfnInfoKeyValue returns "" for all keys, so both have empty team => same => TRUE
   ASSERT_INT(AreTeamMates(p1, p2), TRUE);
   PASS();

   return 0;
}

static int test_f_can_shoot_in_head(void)
{
   printf("FCanShootInHead:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBot = mock_alloc_edict();
   pBot->v.flags = FL_CLIENT;
   pBot->v.origin = Vector(0, 0, 0);

   mock_trace_line_fn = trace_nohit;

   TEST("non-player returns FALSE");
   edict_t *pMonster = mock_alloc_edict();
   mock_set_classname(pMonster, "monster_zombie");
   pMonster->v.origin = Vector(100, 0, 0);
   pMonster->v.view_ofs = Vector(0, 0, 20);
   ASSERT_INT(FCanShootInHead(pBot, pMonster, pMonster->v.origin), FALSE);
   PASS();

   TEST("player with head-only visible returns TRUE");
   edict_t *pEnemy = create_enemy_player(Vector(100, 0, 0));
   // Need head visible but center/feet not visible
   // Use a custom trace that makes head visible but center/feet blocked
   struct TraceHelper {
      static void trace_head_only(const float *v1, const float *v2,
                                  int fNoMonsters, int hullNumber,
                                  edict_t *pentToSkip, TraceResult *ptr)
      {
         (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
         // Head position check: v2.z should be higher (origin + view_ofs - 2)
         float dest_z = v2[2];
         if (dest_z > 20.0) // head check
         {
            ptr->flFraction = 1.0f;
            ptr->pHit = NULL;
         }
         else // center or feet check - blocked
         {
            ptr->flFraction = 0.5f;
            ptr->pHit = NULL;
         }
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };
   mock_trace_line_fn = TraceHelper::trace_head_only;
   ASSERT_INT(FCanShootInHead(pBot, pEnemy, pEnemy->v.origin), TRUE);
   PASS();

   TEST("player far away (angle check) returns FALSE");
   mock_trace_line_fn = trace_nohit;
   // All visible, but at large distance the angle is too small
   pEnemy->v.origin = Vector(5000, 0, 0);
   ASSERT_INT(FCanShootInHead(pBot, pEnemy, pEnemy->v.origin), FALSE);
   PASS();

   return 0;
}

static int test_find_enemy_nearest_to_point(void)
{
   printf("BotFindEnemyNearestToPoint:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;

   TEST("found nearby enemy");
   edict_t *pEnemy = create_enemy_player(Vector(100, 0, 0));
   Vector v_found;
   edict_t *found = BotFindEnemyNearestToPoint(testbot, Vector(100, 0, 0), 500.0, &v_found);
   ASSERT_PTR_EQ(found, pEnemy);
   PASS();

   TEST("self-skip");
   // Move enemy to bot's position, it should still find the enemy (not skip self)
   // But bot edict should be skipped
   found = BotFindEnemyNearestToPoint(testbot, pBotEdict->v.origin, 500.0, &v_found);
   // pEnemy is at (100,0,0), bot at (0,0,0), search from (0,0,0) - enemy within range
   ASSERT_PTR_EQ(found, pEnemy);
   PASS();

   TEST("observer mode skips non-bots");
   b_observer_mode = TRUE;
   // pEnemy has FL_CLIENT but not FL_FAKECLIENT or FL_THIRDPARTYBOT
   found = BotFindEnemyNearestToPoint(testbot, Vector(100, 0, 0), 500.0, NULL);
   ASSERT_PTR_NULL(found);
   b_observer_mode = FALSE;
   PASS();

   TEST("dead player skipped");
   pEnemy->v.deadflag = DEAD_DEAD;
   pEnemy->v.health = 0;
   found = BotFindEnemyNearestToPoint(testbot, Vector(100, 0, 0), 500.0, NULL);
   ASSERT_PTR_NULL(found);
   pEnemy->v.deadflag = DEAD_NO;
   pEnemy->v.health = 100;
   PASS();

   TEST("chat protected player skipped");
   // IsPlayerChatProtected checks players[idx].last_time_not_facing_wall + 2.0 < gpGlobals->time
   // Set last_time_not_facing_wall to old value so player is chat protected
   {
      int pidx = ENTINDEX(pEnemy) - 1;
      players[pidx].last_time_not_facing_wall = gpGlobals->time - 100;
      found = BotFindEnemyNearestToPoint(testbot, Vector(100, 0, 0), 500.0, NULL);
      ASSERT_PTR_NULL(found);
      players[pidx].last_time_not_facing_wall = gpGlobals->time; // restore
   }
   PASS();

   TEST("teammates skipped in teamplay");
   is_team_play = TRUE;
   // Both have empty team (same team)
   found = BotFindEnemyNearestToPoint(testbot, Vector(100, 0, 0), 500.0, NULL);
   ASSERT_PTR_NULL(found);
   is_team_play = FALSE;
   PASS();

   TEST("beyond radius not found");
   found = BotFindEnemyNearestToPoint(testbot, Vector(100, 0, 0), 10.0, NULL);
   // enemy at (100,0,0), search from (100,0,0) radius 10 => distance 0, should be found
   // Actually the search compares distance from v_point to player origin
   // Enemy is at (100,0,0), v_point is (100,0,0), distance = 0 < 10, should find
   // Let's search from far away instead
   found = BotFindEnemyNearestToPoint(testbot, Vector(5000, 5000, 0), 10.0, NULL);
   ASSERT_PTR_NULL(found);
   PASS();

   TEST("respawn delay skipped");
   // Set respawn time to very recent
   int pidx = ENTINDEX(pEnemy) - 1;
   players[pidx].last_time_dead = gpGlobals->time - 0.1; // died 0.1s ago
   found = BotFindEnemyNearestToPoint(testbot, Vector(100, 0, 0), 500.0, NULL);
   ASSERT_PTR_NULL(found);
   players[pidx].last_time_dead = 0;
   PASS();

   return 0;
}

static qboolean mock_using_lift = FALSE;
qboolean BotIsUsingLift(const bot_t &) { return mock_using_lift; }
static qboolean mock_using_teleport = FALSE;
qboolean BotIsUsingTeleport(const bot_t &) { return mock_using_teleport; }

static int mock_nearest_waypoint = -1;
int WaypointFindNearest(const Vector &, const Vector &, edict_t *, float, qboolean) { return mock_nearest_waypoint; }

static int test_bot_remove_enemy_tracking(void)
{
   printf("BotRemoveEnemy:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   mock_trace_line_fn = trace_nohit;

   TEST("b_keep_tracking=TRUE sets WPT_GOAL_TRACK_SOUND");
   BotRemoveEnemy(testbot, TRUE, "test");
   ASSERT_INT(testbot.wpt_goal_type, WPT_GOAL_TRACK_SOUND);
   ASSERT_PTR_EQ(testbot.pTrackSoundEdict, pEnemy);
   ASSERT_PTR_NULL(testbot.pBotEnemy); // enemy cleared
   PASS();

   TEST("b_keep_tracking=FALSE does not set tracking");
   testbot.pBotEnemy = pEnemy;
   testbot.wpt_goal_type = WPT_GOAL_NONE;
   BotRemoveEnemy(testbot, FALSE, "test");
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   ASSERT_INT(testbot.wpt_goal_type, WPT_GOAL_NONE);
   PASS();

   TEST("waypoint is kept when going to teleport");
   testbot.pBotEnemy = pEnemy;
   testbot.curr_waypoint_index = 5;
   mock_using_teleport = TRUE;
   BotRemoveEnemy(testbot, FALSE, "test");
   mock_using_teleport = FALSE;
   ASSERT_INT(testbot.curr_waypoint_index, 5);
   PASS();

   TEST("waypoint is kept on lift");
   testbot.pBotEnemy = pEnemy;
   testbot.curr_waypoint_index = 5;
   mock_using_lift = TRUE;
   BotRemoveEnemy(testbot, FALSE, "test");
   mock_using_lift = FALSE;
   ASSERT_INT(testbot.curr_waypoint_index, 5);
   testbot.pBotEnemy = pEnemy;
   BotRemoveEnemy(testbot, FALSE, "test");
   ASSERT_TRUE(testbot.curr_waypoint_index != 5);
   PASS();

   TEST("bot goes to nearest waypoint after a fight");
   mock_nearest_waypoint = 3;
   testbot.pBotEnemy = pEnemy;
   testbot.curr_waypoint_index = 5;
   BotRemoveEnemy(testbot, FALSE, "test");
   ASSERT_INT(testbot.curr_waypoint_index, 3);
   PASS();

   TEST("botdontshoot: waypoint is kept when there is no enemy");
   mock_nearest_waypoint = 3;
   testbot.pBotEnemy = NULL;
   testbot.curr_waypoint_index = 5;
   b_botdontshoot = TRUE;
   BotFindEnemy(testbot);
   b_botdontshoot = FALSE;
   mock_nearest_waypoint = -1;
   ASSERT_INT(testbot.curr_waypoint_index, 5);
   PASS();

   return 0;
}

static int test_fpredicted_visible(void)
{
   printf("FPredictedVisible:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("no enemy returns FALSE");
   testbot.pBotEnemy = NULL;
   ASSERT_INT(FPredictedVisible(testbot), FALSE);
   PASS();

   TEST("visible enemy returns TRUE");
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   mock_trace_line_fn = trace_nohit;
   ASSERT_INT(FPredictedVisible(testbot), TRUE);
   PASS();

   return 0;
}

// ============================================================
// Group 4 continued: BotFindEnemy expanded
// ============================================================

static int test_bot_find_enemy_expanded(void)
{
   printf("BotFindEnemy expanded:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("b_botdontshoot clears enemy and reloads");
   b_botdontshoot = TRUE;
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   ASSERT_TRUE((pBotEdict->v.button & IN_RELOAD) != 0);
   b_botdontshoot = FALSE;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("enemy dead -> removed");
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   pEnemy->v.deadflag = DEAD_DEAD;
   pEnemy->v.health = 0;
   testbot.pBotEnemy = pEnemy;
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   TEST("enemy dead -> jump for joy, but not off the ladder");
   for (int i = 0; i < 2; i++)
   {
      pBotEdict->v.button = 0;
      testbot.b_on_ladder = i;
      testbot.pBotEnemy = pEnemy;
      BotFindEnemy(testbot);
      ASSERT_INT((pBotEdict->v.button & IN_JUMP) != 0, i == 0);
   }
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("enemy still visible -> kept");
   pEnemy = create_enemy_player(Vector(100, 0, 0));
   testbot.pBotEnemy = pEnemy;
   // Need the enemy to be in view cone and visible
   pBotEdict->v.v_angle = Vector(0, 0, 0); // facing +X
   BotFindEnemy(testbot);
   // The enemy should be kept since it's visible (trace_nohit)
   // Actually, the existing enemy path calls FInViewCone + FVisibleEnemy
   // with predicted position, which with no posdata returns UTIL_GetOrigin
   ASSERT_PTR_NOT_NULL(testbot.pBotEnemy);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);

   TEST("lost sight + recent -> tracking");
   pEnemy = create_enemy_player(Vector(100, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_bot_see_enemy_time = gpGlobals->time - 0.3; // seen 0.3s ago (within 0.5s window)
   // Make enemy not visible by using a trace that blocks
   mock_trace_line_fn = trace_partial_hit;
   mock_trace_hull_fn = trace_partial_hit;
   BotFindEnemy(testbot);
   // Should have started tracking
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   ASSERT_INT(testbot.wpt_goal_type, WPT_GOAL_TRACK_SOUND);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("mode 2 sticky breakable targeting");
   bot_shoot_breakables = 2;
   edict_t *pBreakable = create_breakable(Vector(50, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);
   // Set last_time_not_facing_wall for breakable's player slot so IsPlayerChatProtected returns FALSE
   {
      int bpidx = ENTINDEX(pBreakable) - 1;
      if (bpidx >= 0 && bpidx < 32)
         players[bpidx].last_time_not_facing_wall = gpGlobals->time;
   }
   testbot.pBotEnemy = pBreakable;
   testbot.f_bot_see_enemy_time = gpGlobals->time;
   BotFindEnemy(testbot);
   // Breakable should be kept as enemy (sticky targeting)
   ASSERT_PTR_EQ(testbot.pBotEnemy, pBreakable);
   bot_shoot_breakables = 0;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("breakable that blocks the path is shot also from ladder, when near and not for long");
   for (int i = 0; i < 6; i++)
   {
      // mode, on ladder, distance, time from finding it, is kept
      static const float cases[6][5] = {
         { 2, 1, 50, 5, 1 }, { 2, 1, 200, 5, 0 }, { 2, 0, 200, 5, 1 }, { 2, 1, 50, 11, 0 }, { 2, 0, 50, 11, 1 }, { 1, 1, 200, 5, 0 } };

      mock_reset();
      setup_skill_settings();
      pBotEdict = mock_alloc_edict();
      setup_bot_for_test(testbot, pBotEdict);
      mock_trace_line_fn = trace_nohit;
      mock_trace_hull_fn = trace_nohit;
      gpGlobals->time = 100;
      gpGlobals->maxClients = 1;
      bot_shoot_breakables = (int)cases[i][0];
      testbot.b_on_ladder = (cases[i][1] != 0);
      testbot.pBotEnemy = create_breakable(Vector(cases[i][2], 0, 0), 50);
      testbot.f_enemy_found_time = gpGlobals->time - cases[i][3];
      mock_add_breakable(testbot.pBotEnemy, TRUE);
      players[ENTINDEX(testbot.pBotEnemy) - 1].last_time_not_facing_wall = gpGlobals->time;
      BotFindEnemy(testbot);
      ASSERT_INT(testbot.pBotEnemy != NULL, cases[i][4] != 0);
      ASSERT_INT((pBotEdict->v.button & IN_JUMP) != 0, i == 3);
   }
   PASS();

   TEST("breakable that does not break is not found again before leaving the ladder");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   gpGlobals->time = 100;
   gpGlobals->maxClients = 1;
   bot_shoot_breakables = 2;
   testbot.b_on_ladder = TRUE;
   testbot.waypoint_goal = 5;
   g_trace_hit_edict = create_breakable(Vector(50, 0, 0), 50);
   mock_add_breakable(g_trace_hit_edict, TRUE);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_hit_breakable_hull;
   testbot.pBotEnemy = g_trace_hit_edict;
   testbot.f_enemy_found_time = gpGlobals->time - 11;
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   ASSERT_INT(testbot.waypoint_goal, 5);
   ASSERT_TRUE((pBotEdict->v.button & IN_JUMP) != 0);
   // trace does hit it
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, g_trace_hit_edict);
   PASS();

   TEST("time of finding the enemy, breakable elsewhere is not selected on ladder");
   for (int i = 0; i < 2; i++)
   {
      mock_reset();
      setup_skill_settings();
      pBotEdict = mock_alloc_edict();
      setup_bot_for_test(testbot, pBotEdict);
      mock_trace_line_fn = trace_nohit;
      mock_trace_hull_fn = trace_nohit;
      gpGlobals->time = 100;
      gpGlobals->maxClients = 1;
      bot_shoot_breakables = 1;
      testbot.b_on_ladder = i;
      mock_add_breakable(create_breakable(Vector(300, 0, 0), 50), TRUE);
      BotFindEnemy(testbot);
      ASSERT_INT(testbot.pBotEnemy != NULL, i == 0);
      ASSERT_FLOAT(testbot.f_enemy_found_time, i ? 0.0f : 100.0f);
   }
   bot_shoot_breakables = 0;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("mode 2 sticky breakable dropped when not visible");
   bot_shoot_breakables = 2;
   pBreakable = create_breakable(Vector(50, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);
   {
      int bpidx = ENTINDEX(pBreakable) - 1;
      if (bpidx >= 0 && bpidx < 32)
         players[bpidx].last_time_not_facing_wall = gpGlobals->time;
   }
   testbot.pBotEnemy = pBreakable;
   testbot.f_bot_see_enemy_time = gpGlobals->time;
   // Make breakable not visible
   mock_trace_line_fn = trace_partial_hit;
   BotFindEnemy(testbot);
   // Should have dropped the breakable
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   bot_shoot_breakables = 0;
   mock_trace_line_fn = trace_nohit;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("mode 1 breakable: zero origin skipped");
   bot_shoot_breakables = 1;
   pBreakable = create_breakable(Vector(0, 0, 0), 50); // zero origin
   pBreakable->v.absmin = Vector(0, 0, 0);
   pBreakable->v.size = Vector(0, 0, 0);
   pBreakable->v.mins = Vector(0, 0, 0);
   pBreakable->v.maxs = Vector(0, 0, 0);
   mock_add_breakable(pBreakable, TRUE);
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   bot_shoot_breakables = 0;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("mode 1 breakable: far away skipped");
   bot_shoot_breakables = 1;
   pBreakable = create_breakable(Vector(50, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);
   // Create a second closer breakable to be found first
   edict_t *pClose = create_breakable(Vector(30, 0, 0), 50);
   mock_add_breakable(pClose, TRUE);
   BotFindEnemy(testbot);
   // Should find the closer one, not the farther
   ASSERT_PTR_EQ(testbot.pBotEnemy, pClose);
   bot_shoot_breakables = 0;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("mode 1 breakable: not visible skipped");
   bot_shoot_breakables = 1;
   pBreakable = create_breakable(Vector(100, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);
   // Make breakable not visible
   mock_trace_line_fn = trace_partial_hit;
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   bot_shoot_breakables = 0;
   mock_trace_line_fn = trace_nohit;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("monster: zero origin skipped");
   {
      edict_t *pM = mock_alloc_edict();
      mock_set_classname(pM, "monster_alien_grunt");
      pM->v.origin = Vector(0, 0, 0); // zero origin
      pM->v.health = 100;
      pM->v.flags = FL_MONSTER;
      pM->v.takedamage = DAMAGE_YES;
      pM->v.deadflag = DEAD_NO;
      pM->v.solid = SOLID_BBOX;
      pM->v.view_ofs = Vector(0, 0, 20);
      BotFindEnemy(testbot);
      ASSERT_PTR_NULL(testbot.pBotEnemy);
   }
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("monster: hornet skipped");
   {
      edict_t *pM = mock_alloc_edict();
      mock_set_classname(pM, "hornet");
      pM->v.origin = Vector(100, 0, 0);
      pM->v.health = 10;
      pM->v.flags = FL_MONSTER;
      pM->v.takedamage = DAMAGE_YES;
      pM->v.deadflag = DEAD_NO;
      pM->v.solid = SOLID_BBOX;
      pM->v.view_ofs = Vector(0, 0, 5);
      BotFindEnemy(testbot);
      ASSERT_PTR_NULL(testbot.pBotEnemy);
   }
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("monster: snark skipped");
   {
      edict_t *pM = mock_alloc_edict();
      mock_set_classname(pM, "monster_snark");
      pM->v.origin = Vector(100, 0, 0);
      pM->v.health = 10;
      pM->v.flags = FL_MONSTER;
      pM->v.takedamage = DAMAGE_YES;
      pM->v.deadflag = DEAD_NO;
      pM->v.solid = SOLID_BBOX;
      pM->v.view_ofs = Vector(0, 0, 5);
      BotFindEnemy(testbot);
      ASSERT_PTR_NULL(testbot.pBotEnemy);
   }
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("monster: penguin skipped");
   {
      edict_t *pM = mock_alloc_edict();
      mock_set_classname(pM, "monster_penguin");
      pM->v.origin = Vector(100, 0, 0);
      pM->v.health = 10;
      pM->v.flags = FL_MONSTER;
      pM->v.takedamage = DAMAGE_YES;
      pM->v.deadflag = DEAD_NO;
      pM->v.solid = SOLID_BBOX;
      pM->v.view_ofs = Vector(0, 0, 5);
      BotFindEnemy(testbot);
      ASSERT_PTR_NULL(testbot.pBotEnemy);
   }
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("monster: high health (>4000) skipped");
   {
      edict_t *pM = mock_alloc_edict();
      mock_set_classname(pM, "monster_alien_grunt");
      pM->v.origin = Vector(100, 0, 0);
      pM->v.health = 5000;
      pM->v.flags = FL_MONSTER;
      pM->v.takedamage = DAMAGE_YES;
      pM->v.deadflag = DEAD_NO;
      pM->v.solid = SOLID_BBOX;
      pM->v.view_ofs = Vector(0, 0, 20);
      BotFindEnemy(testbot);
      ASSERT_PTR_NULL(testbot.pBotEnemy);
   }
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("monster: not visible skipped");
   {
      edict_t *pM = mock_alloc_edict();
      mock_set_classname(pM, "monster_alien_grunt");
      pM->v.origin = Vector(100, 0, 0);
      pM->v.health = 100;
      pM->v.flags = FL_MONSTER;
      pM->v.takedamage = DAMAGE_YES;
      pM->v.deadflag = DEAD_NO;
      pM->v.solid = SOLID_BBOX;
      pM->v.view_ofs = Vector(0, 0, 20);
      mock_trace_line_fn = trace_partial_hit;
      BotFindEnemy(testbot);
      ASSERT_PTR_NULL(testbot.pBotEnemy);
      mock_trace_line_fn = trace_nohit;
   }
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("player: observer mode skips non-bots");
   b_observer_mode = TRUE;
   pEnemy = create_enemy_player(Vector(100, 0, 0));
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   b_observer_mode = FALSE;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("player: teamplay skips teammates");
   is_team_play = TRUE;
   pEnemy = create_enemy_player(Vector(100, 0, 0));
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   is_team_play = FALSE;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("player: respawn delay skipped");
   pEnemy = create_enemy_player(Vector(100, 0, 0));
   {
      int pidx = ENTINDEX(pEnemy) - 1;
      players[pidx].last_time_dead = gpGlobals->time - 0.1;
   }
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("player: not visible skipped");
   pEnemy = create_enemy_player(Vector(100, 0, 0));
   mock_trace_line_fn = trace_partial_hit;
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   mock_trace_line_fn = trace_nohit;
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("player: farther player not preferred over closer");
   edict_t *pClose2 = create_enemy_player(Vector(100, 0, 0));
   create_enemy_player(Vector(500, 0, 0));
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pClose2);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("monster enemy found");
   edict_t *pMonster = mock_alloc_edict();
   mock_set_classname(pMonster, "monster_alien_grunt");
   pMonster->v.origin = Vector(100, 0, 0);
   pMonster->v.health = 100;
   pMonster->v.flags = FL_MONSTER;
   pMonster->v.takedamage = DAMAGE_YES;
   pMonster->v.deadflag = DEAD_NO;
   pMonster->v.solid = SOLID_BBOX;
   pMonster->v.view_ofs = Vector(0, 0, 20);
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pMonster);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("player enemy found");
   pEnemy = create_enemy_player(Vector(100, 0, 0));
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pEnemy);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("player enemy: ideal_yaw faces enemy");
   // Place enemy at +Y, orient bot to face +Y so enemy is in view cone
   pEnemy = create_enemy_player(Vector(0, 200, 0));
   pBotEdict->v.v_angle = Vector(0, 90, 0); // face +Y
   pBotEdict->v.ideal_yaw = 0;
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pEnemy);
   // v_newenemy should be pPlayer->v.origin (0,200,0), giving ideal_yaw ~90
   ASSERT_FLOAT_NEAR(pBotEdict->v.ideal_yaw, 90.0, 1.0);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("reload timer after no enemy for 5+ seconds");
   testbot.f_bot_see_enemy_time = gpGlobals->time - 6.0;
   BotFindEnemy(testbot);
   ASSERT_TRUE((pBotEdict->v.button & IN_RELOAD) != 0);
   ASSERT_FLOAT_NEAR(testbot.f_bot_see_enemy_time, -1.0, 0.01);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("sound enemy detection with CSoundEnt");
   static CSoundEnt soundEnt;
   pSoundEnt = &soundEnt;
   pSoundEnt->Initialize();

   pEnemy = create_enemy_player(Vector(300, 0, 0));
   testbot.f_next_find_visible_sound_enemy_time = 0; // allow sound check
   CSoundEnt::InsertSound(pEnemy, 1, Vector(300, 0, 0), 2000, 5.0, -1);

   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pEnemy);

   pSoundEnt = NULL;
   PASS();

   return 0;
}

// ============================================================
// Group 5: Weapon firing
// ============================================================

static int test_have_room_for_throw(void)
{
   printf("HaveRoomForThrow:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   TEST("feet+center clear -> TRUE");
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   ASSERT_INT(HaveRoomForThrow(testbot), TRUE);
   PASS();

   TEST("center blocked -> FALSE");
   // Need center trace blocked but not hitting enemy
   struct CenterBlocked {
      static void trace(const float *v1, const float *v2,
                        int fNoMonsters, int hullNumber,
                        edict_t *pentToSkip, TraceResult *ptr)
      {
         (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
         // Block everything
         ptr->flFraction = 0.3f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v1[0];
         ptr->vecEndPos[1] = v1[1];
         ptr->vecEndPos[2] = v1[2];
      }
   };
   mock_trace_line_fn = CenterBlocked::trace;
   mock_trace_hull_fn = CenterBlocked::trace;
   ASSERT_INT(HaveRoomForThrow(testbot), FALSE);
   PASS();

   TEST("center+head clear but feet blocked -> TRUE");
   // Need: feet blocked, center clear, head clear
   struct FeetBlocked {
      static void trace(const float *v1, const float *v2,
                        int fNoMonsters, int hullNumber,
                        edict_t *pentToSkip, TraceResult *ptr)
      {
         (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
         // If start z is negative (feet trace), block it
         if (v1[2] < -10.0f) {
            ptr->flFraction = 0.3f;
            ptr->pHit = NULL;
         } else {
            ptr->flFraction = 1.0f;
            ptr->pHit = NULL;
         }
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };
   mock_trace_line_fn = FeetBlocked::trace;
   mock_trace_hull_fn = FeetBlocked::trace;
   ASSERT_INT(HaveRoomForThrow(testbot), TRUE);
   PASS();

   return 0;
}

static int test_check_weapon_fire_conditions(void)
{
   printf("CheckWeaponFireConditions:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(50, 0, 30));
   testbot.pBotEnemy = pEnemy;

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("melee: duck when height diff and close");
   bot_weapon_select_t melee_select;
   memset(&melee_select, 0, sizeof(melee_select));
   melee_select.type = WEAPON_MELEE;
   melee_select.iId = VALVE_WEAPON_CROWBAR;
   qboolean use_p = TRUE, use_s = FALSE;
   qboolean result = CheckWeaponFireConditions(testbot, melee_select, use_p, use_s);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE(testbot.f_duck_time > gpGlobals->time);
   PASS();

   TEST("throw: no room returns FALSE");
   bot_weapon_select_t throw_select;
   memset(&throw_select, 0, sizeof(throw_select));
   throw_select.type = WEAPON_THROW;
   throw_select.iId = VALVE_WEAPON_HANDGRENADE;
   // Block all traces
   mock_trace_line_fn = trace_partial_hit;
   mock_trace_hull_fn = trace_partial_hit;
   use_p = TRUE; use_s = FALSE;
   result = CheckWeaponFireConditions(testbot, throw_select, use_p, use_s);
   ASSERT_INT(result, FALSE);
   PASS();

   TEST("MP5 secondary: valid angle sets special shoot angle");
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   // Place enemy at medium distance where MP5 grenade angle is valid
   pEnemy->v.origin = Vector(500, 0, 0);
   testbot.pBotEnemy = pEnemy;
   bot_weapon_select_t mp5_select;
   memset(&mp5_select, 0, sizeof(mp5_select));
   mp5_select.type = WEAPON_FIRE;
   mp5_select.iId = VALVE_WEAPON_MP5;
   use_p = FALSE; use_s = TRUE;
   testbot.b_set_special_shoot_angle = FALSE;
   result = CheckWeaponFireConditions(testbot, mp5_select, use_p, use_s);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(testbot.b_set_special_shoot_angle, TRUE);
   PASS();

   TEST("MP5 secondary: invalid angle falls back to primary");
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   // Place enemy very close where MP5 grenade angle is out of range
   pEnemy->v.origin = Vector(50, 0, 0);
   testbot.pBotEnemy = pEnemy;
   testbot.b_set_special_shoot_angle = FALSE;
   use_p = FALSE; use_s = TRUE;
   result = CheckWeaponFireConditions(testbot, mp5_select, use_p, use_s);
   ASSERT_INT(result, TRUE);
   // Should have switched to primary since angle is out of range
   ASSERT_INT(use_p, TRUE);
   ASSERT_INT(use_s, FALSE);
   PASS();

   return 0;
}

// Fly the contact grenade of the MP5 (speed 800, half of sv_gravity 800) until it hits the player box
// of the target or the floor under the target. Returns distance of the impact from target origin.
static float fly_mp5_grenade(edict_t *pShooter, const Vector &v_target)
{
   const float dt = 0.001f;
   Vector v_forward, v_right, v_up;

   UTIL_MakeVectorsPrivate(pShooter->v.v_angle + pShooter->v.punchangle, v_forward, v_right, v_up);

   Vector v_pos = pShooter->v.origin + pShooter->v.view_ofs + v_forward * 16;
   Vector v_velocity = v_forward * 800;

   for (int i = 0; i < 10000; i++)
   {
      v_velocity.z -= 0.5f * 800 * dt;
      v_pos = v_pos + v_velocity * dt;

      Vector v_diff = v_pos - v_target;

      if (fabs(v_diff.x) <= 16 && fabs(v_diff.y) <= 16 && fabs(v_diff.z) <= 36)
         break;
      if (v_diff.z <= -36 && v_velocity.z < 0)
         break;
   }

   return (v_pos - v_target).Length();
}

static int test_mp5_grenade_flight(void)
{
   printf("MP5 grenade flight:\n");

   static const Vector shooter_origins[] = {
      Vector(0, 0, 0), Vector(1500, -2200, 340), Vector(-3000, 900, -1200)
   };
   // horizontal distance and height difference of the origins
   static const struct { float distance, height; } targets[] = {
      { 350, 0 }, { 500, 0 }, { 650, 0 }, { 1000, 0 },
      { 400, 128 }, { 600, 128 }, { 600, 228 }, { 600, -128 }, { 400, -200 }, { 600, -272 }
   };
   static const float yaws[] = { 0, 135, -70 };

   for (int o = 0; o < 3; o++)
   {
      char name[64];
      snprintf(name, sizeof(name), "grenade hits target, shooter at %.0f %.0f %.0f",
               shooter_origins[o].x, shooter_origins[o].y, shooter_origins[o].z);
      TEST(name);

      for (size_t t = 0; t < sizeof(targets) / sizeof(targets[0]); t++)
      {
         mock_reset();
         setup_skill_settings();
         mock_trace_line_fn = trace_nohit;
         mock_trace_hull_fn = trace_nohit;

         edict_t *pBotEdict = mock_alloc_edict();
         bot_t testbot;
         setup_bot_for_test(testbot, pBotEdict);
         pBotEdict->v.origin = shooter_origins[o];

         float yaw = yaws[o];
         Vector v_target = shooter_origins[o] +
            Vector(cos(yaw * M_PI / 180) * targets[t].distance, sin(yaw * M_PI / 180) * targets[t].distance, targets[t].height);
         testbot.pBotEnemy = create_enemy_player(v_target);

         // bot has already turned directly at the enemy
         Vector v_aim = UTIL_VecToAngles(v_target - GetGunPosition(pBotEdict));
         float direct_pitch = UTIL_WrapAngle(-v_aim.x);
         pBotEdict->v.v_angle = Vector(direct_pitch, UTIL_WrapAngle(v_aim.y), 0);
         pBotEdict->v.idealpitch = pBotEdict->v.v_angle.x;
         pBotEdict->v.ideal_yaw = pBotEdict->v.v_angle.y;

         qboolean use_primary = FALSE, use_secondary = TRUE;
         ASSERT_INT(CheckWeaponFireConditions(testbot, *GetWeaponSelect(VALVE_WEAPON_MP5), use_primary, use_secondary), TRUE);
         ASSERT_INT(use_secondary, TRUE);

         BotAimPre(testbot);
         float miss = fly_mp5_grenade(pBotEdict, v_target);
         BotAimPost(testbot);

         if (miss > 60)
            printf("[distance %.0f height %.0f: miss %.0f] ", targets[t].distance, targets[t].height, miss);
         ASSERT_TRUE(miss <= 60);

         // view returns to the enemy after the shot
         ASSERT_FLOAT_NEAR(pBotEdict->v.v_angle.x, direct_pitch, 0.1);
      }
      PASS();
   }

   return 0;
}

static int test_try_select_weapon(void)
{
   printf("TrySelectWeapon:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   bot_weapon_select_t select;
   memset(&select, 0, sizeof(select));
   select.iId = VALVE_WEAPON_SHOTGUN;
   safe_strcopy(select.weapon_name, sizeof(select.weapon_name), "weapon_shotgun");

   bot_fire_delay_t delay;
   memset(&delay, 0, sizeof(delay));

   TEST("delay mismatch returns FALSE");
   delay.iId = VALVE_WEAPON_GLOCK; // mismatch
   testbot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   qboolean result = TrySelectWeapon(testbot, 3, select, delay);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(testbot.current_weapon_index, -1);
   PASS();

   TEST("normal success sets index and weaponchange_time");
   delay.iId = VALVE_WEAPON_SHOTGUN; // match
   result = TrySelectWeapon(testbot, 3, select, delay);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(testbot.current_weapon_index, 3);
   ASSERT_TRUE(testbot.f_weaponchange_time > gpGlobals->time);
   PASS();

   TEST("weapon switch selects different weapon");
   testbot.current_weapon.iId = VALVE_WEAPON_GLOCK; // different
   delay.iId = VALVE_WEAPON_SHOTGUN;
   result = TrySelectWeapon(testbot, 3, select, delay);
   ASSERT_INT(result, TRUE);
   PASS();

   return 0;
}

static int test_bot_fire_selected_weapon(void)
{
   printf("BotFireSelectedWeapon:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   bot_weapon_select_t select;
   memset(&select, 0, sizeof(select));
   select.iId = VALVE_WEAPON_GLOCK;
   select.type = WEAPON_FIRE;

   bot_fire_delay_t delay;
   memset(&delay, 0, sizeof(delay));
   delay.iId = VALVE_WEAPON_GLOCK;
   delay.primary_base_delay = 0.1;
   delay.secondary_base_delay = 0.2;

   TEST("primary attack presses IN_ATTACK");
   pBotEdict->v.button = 0;
   qboolean result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK) != 0);
   PASS();

   TEST("secondary attack presses IN_ATTACK2");
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, FALSE, TRUE);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK2) != 0);
   PASS();

   TEST("primary fire charge sets charging state");
   pBotEdict->v.button = 0;
   select.primary_fire_charge = TRUE;
   select.primary_charge_delay = 1.0;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE(testbot.f_primary_charging > 0);
   ASSERT_INT(testbot.charging_weapon_id, VALVE_WEAPON_GLOCK);
   select.primary_fire_charge = FALSE;
   testbot.f_primary_charging = -1;
   PASS();

   TEST("secondary fire charge sets charging state");
   pBotEdict->v.button = 0;
   testbot.f_gauss_hold_time = gpGlobals->time + 1.0f;
   select.secondary_fire_charge = TRUE;
   select.secondary_charge_delay = 0.5;
   result = BotFireSelectedWeapon(testbot, select, delay, FALSE, TRUE);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE(testbot.f_secondary_charging > 0);
   ASSERT_FLOAT_NEAR(testbot.f_gauss_hold_time, 0.0f, 0.01f);
   select.secondary_fire_charge = FALSE;
   testbot.f_secondary_charging = -1;
   PASS();

   TEST("primary hold-fire sets shoot_time to now");
   pBotEdict->v.button = 0;
   select.primary_fire_hold = TRUE;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time, 0.01);
   select.primary_fire_hold = FALSE;
   PASS();

   TEST("satchel primary is held, satchel is not out yet");
   pBotEdict->v.button = 0;
   select.iId = VALVE_WEAPON_SATCHEL;
   delay.iId = VALVE_WEAPON_SATCHEL;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE(testbot.f_satchel_throw_time > gpGlobals->time);
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time, 0.001f);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0f, 0.001f);
   PASS();

   TEST("zoom weapon uses secondary first");
   select.iId = VALVE_WEAPON_CROSSBOW;
   delay.iId = VALVE_WEAPON_CROSSBOW;
   select.type = WEAPON_FIRE_ZOOM;
   pBotEdict->v.fov = 0; // not zoomed
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK2) != 0);
   PASS();

   TEST("eagle enables secondary state");
   select.iId = GEARBOX_WEAPON_EAGLE;
   delay.iId = GEARBOX_WEAPON_EAGLE;
   select.type = WEAPON_FIRE;
   testbot.eagle_secondary_state = 0;
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(testbot.eagle_secondary_state, 1);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK2) != 0);
   PASS();

   TEST("M249 ducks for better aim");
   select.iId = GEARBOX_WEAPON_M249;
   delay.iId = GEARBOX_WEAPON_M249;
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_INT(result, TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_DUCK) != 0);
   ASSERT_TRUE(testbot.f_duck_time > gpGlobals->time);
   PASS();

   TEST("both primary+secondary calls BotSelectAttack");
   select.iId = VALVE_WEAPON_GLOCK;
   delay.iId = VALVE_WEAPON_GLOCK;
   select.type = WEAPON_FIRE;
   select.primary_fire_charge = FALSE;
   select.primary_fire_hold = FALSE;
   select.secondary_fire_charge = FALSE;
   select.secondary_fire_hold = FALSE;
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, TRUE);
   ASSERT_INT(result, TRUE);
   // BotSelectAttack should pick one; either IN_ATTACK or IN_ATTACK2 is set
   ASSERT_TRUE((pBotEdict->v.button & (IN_ATTACK | IN_ATTACK2)) != 0);
   PASS();

   TEST("primary fire with min/max delay");
   select.iId = VALVE_WEAPON_GLOCK;
   delay.iId = VALVE_WEAPON_GLOCK;
   delay.primary_base_delay = 0.1;
   for (int sk = 0; sk < 5; sk++) {
      delay.primary_min_delay[sk] = 0.05;
      delay.primary_max_delay[sk] = 0.15;
   }
   select.primary_fire_charge = FALSE;
   select.primary_fire_hold = FALSE;
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   ASSERT_INT(result, TRUE);
   // shoot_time = time + base_delay(0.1) + RANDOM_FLOAT2(0.05, 0.15) ~ time + 0.15
   // Use FLOAT_NEAR to avoid FP precision issues with -O2 on i686
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time + 0.15f, 0.001f);
   PASS();

   TEST("secondary hold-fire sets shoot_time to now");
   select.secondary_fire_hold = TRUE;
   select.secondary_fire_charge = FALSE;
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, FALSE, TRUE);
   ASSERT_INT(result, TRUE);
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time, 0.01);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK2) != 0);
   select.secondary_fire_hold = FALSE;
   PASS();

   TEST("secondary fire with min/max delay");
   delay.secondary_base_delay = 0.2;
   for (int sk = 0; sk < 5; sk++) {
      delay.secondary_min_delay[sk] = 0.1;
      delay.secondary_max_delay[sk] = 0.2;
   }
   select.secondary_fire_charge = FALSE;
   select.secondary_fire_hold = FALSE;
   pBotEdict->v.button = 0;
   result = BotFireSelectedWeapon(testbot, select, delay, FALSE, TRUE);
   ASSERT_INT(result, TRUE);
   // shoot_time = time + base_delay(0.2) + RANDOM_FLOAT2(0.1, 0.2) ~ time + 0.3
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time + 0.3f, 0.001f);
   PASS();

   return 0;
}

static int test_bot_fire_weapon(void)
{
   printf("BotFireWeapon:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("null enemy returns FALSE");
   testbot.pBotEnemy = NULL;
   ASSERT_INT(BotFireWeapon(Vector(100, 0, 0), testbot, 0), FALSE);
   PASS();

   TEST("charging primary returns TRUE");
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_primary_charging = gpGlobals->time + 1.0; // still charging
   testbot.charging_weapon_id = VALVE_WEAPON_GAUSS;
   pBotEdict->v.button = 0;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK) != 0);
   testbot.f_primary_charging = -1;
   PASS();

   TEST("primary charge release sets fire delay");
   testbot.f_primary_charging = gpGlobals->time - 0.1; // ready to release
   testbot.charging_weapon_id = VALVE_WEAPON_GAUSS;
   pBotEdict->v.button = 0;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
   ASSERT_TRUE(testbot.f_primary_charging == -1.0f);
   testbot.f_primary_charging = -1;
   PASS();

   TEST("charging secondary returns TRUE");
   testbot.f_secondary_charging = gpGlobals->time + 1.0;
   testbot.charging_weapon_id = VALVE_WEAPON_GAUSS;
   pBotEdict->v.button = 0;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK2) != 0);
   testbot.f_secondary_charging = -1;
   PASS();

   TEST("secondary charge release sets fire delay");
   testbot.f_secondary_charging = gpGlobals->time - 0.1;
   testbot.charging_weapon_id = VALVE_WEAPON_GAUSS;
   pBotEdict->v.button = 0;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
   ASSERT_TRUE(testbot.f_secondary_charging == -1.0f);
   testbot.f_secondary_charging = -1;
   PASS();

   TEST("weaponchange throttle returns FALSE for non-melee");
   const int shotgun = weapon_index(VALVE_WEAPON_SHOTGUN);
   ASSERT_TRUE(shotgun >= 0);
   testbot.current_weapon_index = shotgun;
   weapon_select[shotgun].avoid_this_gun = TRUE; // skip reuse path
   // Glock could be fired without the throttle
   pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN) | (1u << VALVE_WEAPON_GLOCK);
   testbot.m_rgAmmo[0] = 50;
   pBotEdict->v.button = 0;
   testbot.f_weaponchange_time = gpGlobals->time + 5.0;
   qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
   weapon_select[shotgun].avoid_this_gun = FALSE;
   ASSERT_INT(res, FALSE);
   ASSERT_INT(testbot.current_weapon_index, shotgun);
   ASSERT_INT(pBotEdict->v.button, 0);
   PASS();

   TEST("no weapon available returns FALSE");
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   memset(&testbot.current_weapon, 0, sizeof(testbot.current_weapon));
   memset(testbot.m_rgAmmo, 0, sizeof(testbot.m_rgAmmo));
   pBotEdict->v.weapons = 0; // no weapons
   res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
   ASSERT_INT(res, FALSE);
   PASS();

   TEST("underwater clears non-underwater weapon");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.b_in_water = TRUE;
   // Find a weapon index for a non-underwater weapon
   {
      int idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (!weapon_select[i].can_use_underwater && !weapon_select[i].avoid_this_gun) {
            idx = i;
            break;
         }
      }
      if (idx >= 0) {
         testbot.current_weapon_index = idx;
         testbot.current_weapon.iId = weapon_select[idx].iId;
         pBotEdict->v.weapons = (1u << weapon_select[idx].iId);
         testbot.f_primary_charging = -1;
         testbot.f_secondary_charging = -1;
         // underwater with non-underwater weapon should reset current_weapon_index
         res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
         ASSERT_INT(testbot.current_weapon_index, -1);
      }
   }
   testbot.b_in_water = FALSE;
   PASS();

   TEST("reuse current weapon fires");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   // Find a usable weapon (crowbar/knife is simplest - no ammo needed)
   {
      int crow_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_CROWBAR) {
            crow_idx = i;
            break;
         }
      }
      if (crow_idx >= 0) {
         testbot.current_weapon_index = crow_idx;
         testbot.current_weapon.iId = VALVE_WEAPON_CROWBAR;
         pBotEdict->v.weapons = (1u << VALVE_WEAPON_CROWBAR);
         testbot.f_weaponchange_time = 0;
         // Crowbar should be reusable via current weapon path
         res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
         ASSERT_INT(res, TRUE);
      }
   }
   PASS();

   TEST("percent-based weapon selection fires");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   // Give bot a shotgun with ammo
   {
      int sg_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_SHOTGUN) {
            sg_idx = i;
            break;
         }
      }
      if (sg_idx >= 0) {
         pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
         testbot.current_weapon.iId = 0; // not holding anything
         // Set ammo for shotgun
         int ammo1_idx = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
         if (ammo1_idx >= 0 && ammo1_idx < MAX_AMMO_SLOTS)
            testbot.m_rgAmmo[ammo1_idx] = 50;
         fire_delay[sg_idx].iId = VALVE_WEAPON_SHOTGUN;
         res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
         ASSERT_INT(res, TRUE);
      }
   }
   PASS();

   TEST("min-skill fallback weapon selection");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   testbot.bot_skill = 4; // worst skill
   // Give bot crowbar (melee, always usable, no ammo)
   pBotEdict->v.weapons = (1u << VALVE_WEAPON_CROWBAR);
   testbot.current_weapon.iId = 0;
   // Make all non-crowbar weapons use_percent = 0 to force min-skill fallback
   {
      int crow_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_CROWBAR) {
            crow_idx = i;
            // Temporarily set use_percent to 0 so percent-based selection skips it
            weapon_select[i].use_percent = 0;
            fire_delay[i].iId = VALVE_WEAPON_CROWBAR;
            break;
         }
      }
      res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
      // Should fall through to min-skill fallback and find crowbar
      ASSERT_INT(res, TRUE);
      // Restore
      if (crow_idx >= 0)
         weapon_select[crow_idx].use_percent = 100;
   }
   PASS();

   TEST("avoidable weapon fallback");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   testbot.bot_skill = 0; // best skill
   // Give bot only an avoid weapon (crowbar set to avoid)
   pBotEdict->v.weapons = (1u << VALVE_WEAPON_CROWBAR);
   testbot.current_weapon.iId = 0;
   {
      int crow_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_CROWBAR) {
            crow_idx = i;
            weapon_select[i].avoid_this_gun = TRUE;
            weapon_select[i].use_percent = 0;
            fire_delay[i].iId = VALVE_WEAPON_CROWBAR;
            break;
         }
      }
      res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
      // Should fall through to avoidable weapon fallback
      ASSERT_INT(res, TRUE);
      // Restore
      if (crow_idx >= 0) {
         weapon_select[crow_idx].avoid_this_gun = FALSE;
         weapon_select[crow_idx].use_percent = 100;
      }
   }
   PASS();

   return 0;
}

// ============================================================
// Group 6: BotShootAtEnemy + special weapons
// ============================================================

static int test_bot_shoot_at_enemy(void)
{
   printf("BotShootAtEnemy:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   TEST("reaction time not yet -> returns early");
   testbot.f_reaction_target_time = gpGlobals->time + 10.0;
   BotShootAtEnemy(testbot);
   // Nothing should have changed
   ASSERT_PTR_EQ(testbot.pBotEnemy, pEnemy);
   PASS();

   TEST("far enemy -> aims at center, runs");
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = gpGlobals->time + 10; // only aims
   pEnemy->v.origin = Vector(200, 200, 0);
   BotShootAtEnemy(testbot);
   ASSERT_TRUE(is_aiming_at(testbot, pEnemy->v.origin));
   ASSERT_FLOAT(testbot.f_move_speed, testbot.f_max_speed);
   PASS();

   TEST("enemy not visible -> removed with tracking");
   mock_trace_line_fn = trace_partial_hit;
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   BotShootAtEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   mock_trace_line_fn = trace_nohit;

   TEST("close range -> reduced speed");
   testbot.pBotEnemy = pEnemy;
   pEnemy->v.origin = Vector(10, 0, 0); // very close
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = 0;
   BotShootAtEnemy(testbot);
   ASSERT_TRUE(testbot.b_not_maxspeed == TRUE);
   PASS();

   TEST("fire at feet for RPG-type weapon (feet visible)");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = gpGlobals->time + 10; // only aims
   testbot.current_weapon_index = weapon_index(VALVE_WEAPON_RPG);
   ASSERT_TRUE(testbot.current_weapon_index >= 0);
   BotShootAtEnemy(testbot);
   ASSERT_TRUE(is_aiming_at(testbot, pEnemy->v.origin - pEnemy->v.view_ofs));
   PASS();

   TEST("RPG: feet of far enemy blocked -> aims at center");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = gpGlobals->time + 10; // only aims
   // Trace that blocks feet but allows center and head visibility
   struct FeetBlockedLine {
      static void trace(const float *v1, const float *v2,
                        int fNoMonsters, int hullNumber,
                        edict_t *pentToSkip, TraceResult *ptr)
      {
         (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
         // If destination z is negative (below origin = feet), block it
         if (v2[2] < 0.0f) {
            ptr->flFraction = 0.5f;
            ptr->pHit = NULL;
         } else {
            ptr->flFraction = 1.0f;
            ptr->pHit = NULL;
         }
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };
   mock_trace_line_fn = FeetBlockedLine::trace;
   mock_trace_hull_fn = trace_nohit;
   testbot.current_weapon_index = weapon_index(VALVE_WEAPON_RPG);
   ASSERT_TRUE(testbot.current_weapon_index >= 0);
   BotShootAtEnemy(testbot);
   ASSERT_TRUE(is_aiming_at(testbot, pEnemy->v.origin));
   PASS();

   return 0;
}

static int test_bot_should_detonate_satchel(void)
{
   printf("BotShouldDetonateSatchel:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;

   TEST("no satchels -> clears state");
   testbot.f_satchel_detonate_time = 10.0;
   testbot.b_satchel_detonating = TRUE;
   ASSERT_INT(BotShouldDetonateSatchel(testbot, FALSE), FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0, 0.01);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   PASS();

   TEST("enemy nearby -> TRUE");
   edict_t *pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = pBotEdict;
   pSatchel->v.origin = Vector(300, 0, 0);

   (void)create_enemy_player(Vector(350, 0, 0));
   testbot.f_satchel_detonate_time = 10.0;
   ASSERT_INT(BotShouldDetonateSatchel(testbot, FALSE), TRUE);
   PASS();

   TEST("bot too close -> FALSE");
   pSatchel->v.origin = Vector(50, 0, 0); // within 200 units of bot
   ASSERT_INT(BotShouldDetonateSatchel(testbot, FALSE), FALSE);
   PASS();

   TEST("other's satchel ignored");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;

   edict_t *otherBot = mock_alloc_edict();
   pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = otherBot; // owned by someone else
   pSatchel->v.origin = Vector(300, 0, 0);

   (void)create_enemy_player(Vector(350, 0, 0));
   testbot.f_satchel_detonate_time = 10.0;
   testbot.b_satchel_detonating = TRUE;
   ASSERT_INT(BotShouldDetonateSatchel(testbot, FALSE), FALSE);
   // No satchels owned by this bot -> state cleared
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0, 0.01);
   PASS();

   return 0;
}

static int test_bot_detonate_satchel(void)
{
   printf("BotDetonateSatchel:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;

   TEST("inactive (detonate_time <= 0) returns FALSE");
   testbot.f_satchel_detonate_time = 0;
   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   PASS();

   edict_t *pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = pBotEdict;
   pSatchel->v.origin = Vector(300, 0, 0);
   pBotEdict->v.weapons = 1u << VALVE_WEAPON_SATCHEL;

   TEST("phase 2: with satchel weapon -> detonates");
   testbot.f_satchel_detonate_time = gpGlobals->time + 30.0;
   testbot.b_satchel_detonating = TRUE;
   testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;
   pBotEdict->v.button = 0;
   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK) != 0);
   PASS();

   TEST("phase 2: without satchel weapon -> selects satchel");
   testbot.f_satchel_detonate_time = gpGlobals->time + 30.0;
   testbot.b_satchel_detonating = TRUE;
   testbot.current_weapon.iId = VALVE_WEAPON_GLOCK;
   pBotEdict->v.button = 0;
   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   // Should have called UTIL_SelectItem and set shoot_time
   ASSERT_TRUE(testbot.f_shoot_time > gpGlobals->time);
   PASS();

   TEST("phase 1: timeout + should detonate -> detonates");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.weapons = 1u << VALVE_WEAPON_SATCHEL;
   mock_trace_line_fn = trace_nohit;

   // Create satchel owned by bot with enemy nearby
   pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = pBotEdict;
   pSatchel->v.origin = Vector(300, 0, 0);

   (void)create_enemy_player(Vector(350, 0, 0));

   testbot.f_satchel_detonate_time = gpGlobals->time - 1.0; // timeout reached
   testbot.f_satchel_check_time = 0;
   testbot.b_satchel_detonating = FALSE;
   testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;
   pBotEdict->v.button = 0;

   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   ASSERT_TRUE((pBotEdict->v.button & IN_ATTACK) != 0);
   PASS();

   TEST("phase 1: timeout + detonate but not holding satchel -> switch");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.weapons = 1u << VALVE_WEAPON_SATCHEL;
   mock_trace_line_fn = trace_nohit;

   pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = pBotEdict;
   pSatchel->v.origin = Vector(300, 0, 0);

   (void)create_enemy_player(Vector(350, 0, 0));

   testbot.f_satchel_detonate_time = gpGlobals->time - 1.0;
   testbot.f_satchel_check_time = 0;
   testbot.b_satchel_detonating = FALSE;
   testbot.current_weapon.iId = VALVE_WEAPON_GLOCK; // not holding satchel
   pBotEdict->v.button = 0;

   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   // Should have set b_satchel_detonating and called UTIL_SelectItem
   ASSERT_INT(testbot.b_satchel_detonating, TRUE);
   ASSERT_TRUE(testbot.f_shoot_time >= gpGlobals->time + 0.25f);
   PASS();

   TEST("phase 1: timeout but unsafe -> extends deadline");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;

   pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = pBotEdict;
   pSatchel->v.origin = Vector(50, 0, 0); // too close to bot (< 200)

   (void)create_enemy_player(Vector(350, 0, 0));

   testbot.f_satchel_detonate_time = gpGlobals->time - 1.0; // timeout
   testbot.f_satchel_check_time = 0;
   testbot.b_satchel_detonating = FALSE;

   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   // Deadline should be extended
   ASSERT_TRUE(testbot.f_satchel_detonate_time > gpGlobals->time);
   PASS();

   return 0;
}

static int test_bot_shoot_tripmine(void)
{
   printf("BotShootTripmine:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("disabled -> FALSE");
   testbot.b_shoot_tripmine = FALSE;
   ASSERT_INT(BotShootTripmine(testbot), FALSE);
   PASS();

   TEST("null tripmine edict -> FALSE");
   testbot.b_shoot_tripmine = TRUE;
   testbot.tripmine_edict = NULL;
   ASSERT_INT(BotShootTripmine(testbot), FALSE);
   PASS();

   TEST("has enemy -> FALSE");
   edict_t *pTripmine = mock_alloc_edict();
   mock_set_classname(pTripmine, "monster_tripmine");
   pTripmine->v.origin = Vector(200, 0, 0);
   testbot.tripmine_edict = pTripmine;
   testbot.v_tripmine = Vector(200, 0, 0);
   testbot.pBotEnemy = create_enemy_player(Vector(300, 0, 0));
   ASSERT_INT(BotShootTripmine(testbot), FALSE);
   PASS();

   TEST("fire at tripmine with glock");
   testbot.pBotEnemy = NULL;
   // Give bot a glock with ammo
   give_bot_weapon(testbot, VALVE_WEAPON_GLOCK, 17, 50, 0);
   // Need weapon_select initialized
   // BotFireWeapon needs the glock entry
   BotShootTripmine(testbot);
   // Result depends on whether glock is available in weapon_select
   // In any case, pBotEnemy should be NULL after (restored)
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   return 0;
}

// ============================================================
// Placing tripmines
// ============================================================

// corridor along x-axis: walls at sides, floor below
static float corridor_y_min, corridor_y_max, corridor_floor;
static edict_t *corridor_wall_edict;
static float corridor_wall_slope;

static void trace_corridor(const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   float frac = 1.0f;
   Vector normal(0, 0, 0);

   if (v2[1] > corridor_y_max)
   {
      frac = (corridor_y_max - v1[1]) / (v2[1] - v1[1]);
      normal = Vector(0, -1, 0);
   }
   else if (v2[1] < corridor_y_min)
   {
      frac = (corridor_y_min - v1[1]) / (v2[1] - v1[1]);
      normal = Vector(0, 1, 0);
   }
   else if (v2[2] < corridor_floor)
   {
      frac = (corridor_floor - v1[2]) / (v2[2] - v1[2]);
      normal = Vector(0, 0, 1);
   }

   if (normal.y != 0 && corridor_wall_slope != 0)
      normal = Vector(corridor_wall_slope, normal.y, 0).Normalize();

   ptr->flFraction = frac;
   ptr->pHit = frac < 1.0f ? corridor_wall_edict : NULL;
   for (int i = 0; i < 3; i++)
   {
      ptr->vecEndPos[i] = v1[i] + (v2[i] - v1[i]) * frac;
      ptr->vecPlaneNormal[i] = normal[i];
   }
}

// bot walks in a 160 units wide corridor with tripmines and MP5 in hand
static edict_t *setup_tripmine_bot(bot_t &pBot)
{
   mock_reset();
   setup_skill_settings();

   edict_t *pEdict = mock_alloc_edict();
   setup_bot_for_test(pBot, pEdict);

   corridor_y_min = -80;
   corridor_y_max = 80;
   corridor_floor = -36;
   corridor_wall_edict = NULL;
   corridor_wall_slope = 0;
   mock_trace_line_fn = trace_corridor;

   weapon_defs[VALVE_WEAPON_MP5].iId = VALVE_WEAPON_MP5;
   safe_strcopy(weapon_defs[VALVE_WEAPON_MP5].szClassname, sizeof(weapon_defs[0].szClassname), "weapon_9mmAR");

   memset(&waypoints[0], 0, sizeof(waypoints[0]));
   pBot.curr_waypoint_index = 0;
   pBot.b_on_ground = TRUE;
   pBot.f_last_time_attacked = -100;
   pBot.current_weapon.iId = VALVE_WEAPON_MP5;
   pEdict->v.weapons = (1u << VALVE_WEAPON_TRIPMINE) | (1u << VALVE_WEAPON_MP5);
   pEdict->v.velocity = Vector(300, 0, 0);

   return pEdict;
}

static edict_t *create_placed_tripmine(edict_t *pOwner, const Vector &origin, float yaw)
{
   edict_t *pMine = mock_alloc_edict();
   mock_set_classname(pMine, "monster_tripmine");
   pMine->v.origin = origin;
   pMine->v.angles = Vector(0, yaw, 0);
   pMine->v.owner = pOwner;
   return pMine;
}

static int test_deploy_tripmine(void)
{
   printf("BotDeployTripmine:\n");
   bot_t testbot;
   edict_t *pEdict = setup_tripmine_bot(testbot);

   TEST("starts in corridor: stands still, faces wall");
   testbot.f_move_speed = 320;
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   ASSERT_TRUE(testbot.f_tripmine_deploy_end > gpGlobals->time);
   ASSERT_INT(testbot.tripmine_prev_weapon_id, VALVE_WEAPON_MP5);
   ASSERT_FLOAT_NEAR(fabs(pEdict->v.ideal_yaw), 90.0f, 0.1f);
   ASSERT_FLOAT_NEAR(testbot.f_move_speed, 0.0f, 0.01f);
   PASS();

   TEST("does not fire with old weapon in hand");
   pEdict->v.v_angle = Vector(0, pEdict->v.ideal_yaw, 0);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   ASSERT_FALSE(pEdict->v.button & IN_ATTACK);
   PASS();

   TEST("does not fire before facing the wall");
   testbot.current_weapon.iId = VALVE_WEAPON_TRIPMINE;
   pEdict->v.v_angle = Vector(0, 0, 0);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   ASSERT_FALSE(pEdict->v.button & IN_ATTACK);
   PASS();

   TEST("fires when facing the wall");
   pEdict->v.v_angle = Vector(0, pEdict->v.ideal_yaw, 0);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   ASSERT_TRUE(pEdict->v.button & IN_ATTACK);
   PASS();

   TEST("remembers placed mine and ends");
   edict_t *pMine = create_placed_tripmine(pEdict, Vector(0, 72, 28), -90);
   ASSERT_INT(BotIsTeamTripmine(testbot, pMine), FALSE);
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_tripmine_deploy_end, 0.0f, 0.01f);
   ASSERT_TRUE(testbot.f_tripmine_search_time >= gpGlobals->time + 10.0f);
   // owner changes to wall when mine is activated
   pMine->v.owner = NULL;
   ASSERT_INT(BotIsTeamTripmine(testbot, pMine), TRUE);
   PASS();

   TEST("other's mine is not own");
   edict_t *pOther = create_placed_tripmine(NULL, Vector(0, 72, 28), -90);
   ASSERT_INT(BotIsTeamTripmine(testbot, pOther), FALSE);
   PASS();

   TEST("exploded mine and reused edict are not own");
   mock_set_classname(pMine, "monster_satchel");
   ASSERT_INT(BotIsTeamTripmine(testbot, pMine), FALSE);
   mock_set_classname(pMine, "monster_tripmine");
   pMine->v.origin.x += 500;
   ASSERT_INT(BotIsTeamTripmine(testbot, pMine), FALSE);
   PASS();

   TEST("other's mine does not end placing, own does also when near other own mine");
   pEdict = setup_tripmine_bot(testbot);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   create_placed_tripmine(mock_alloc_edict(), Vector(300, 72, 28), -90);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   for (int i = 0; i < 2; i++)
   {
      testbot.f_tripmine_deploy_end = gpGlobals->time + 3.0f;
      pMine = create_placed_tripmine(pEdict, Vector(i * 100, 72, 28), -90);
      ASSERT_INT(BotDeployTripmine(testbot), FALSE);
      ASSERT_INT(BotIsTeamTripmine(testbot, pMine), TRUE);
   }
   PASS();

   TEST("gives up after timeout");
   setup_tripmine_bot(testbot);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   gpGlobals->time += 3.1f;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_tripmine_deploy_end, 0.0f, 0.01f);
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("gives up when bot stopped in wrong place");
   pEdict = setup_tripmine_bot(testbot);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   testbot.current_weapon.iId = VALVE_WEAPON_TRIPMINE;
   pEdict->v.v_angle = Vector(0, pEdict->v.ideal_yaw, 0);
   corridor_y_min = -200;
   corridor_y_max = 200;
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   ASSERT_FALSE(pEdict->v.button & IN_ATTACK);
   pEdict->v.velocity = Vector(0, 0, 0);
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_tripmine_deploy_end, 0.0f, 0.01f);
   PASS();

   TEST("mine placed just before combat is remembered");
   pEdict = setup_tripmine_bot(testbot);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   pMine = create_placed_tripmine(pEdict, Vector(0, 72, 28), -90);
   BotInterruptTripmine(testbot);
   ASSERT_INT(BotIsTeamTripmine(testbot, pMine), TRUE);
   ASSERT_TRUE(testbot.f_tripmine_search_time >= gpGlobals->time + 10.0f);  // next one later
   ASSERT_FLOAT_NEAR(testbot.f_tripmine_deploy_end, 0.0f, 0.01f);
   // not placing anymore
   pMine = create_placed_tripmine(pEdict, Vector(1000, 72, 28), -90);
   BotInterruptTripmine(testbot);
   ASSERT_INT(BotIsTeamTripmine(testbot, pMine), FALSE);
   PASS();

   TEST("previous weapon is remembered when tripmine is already in hand");
   setup_tripmine_bot(testbot);
   testbot.tripmine_prev_weapon_id = VALVE_WEAPON_MP5;
   testbot.current_weapon.iId = VALVE_WEAPON_TRIPMINE;
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   ASSERT_INT(testbot.tripmine_prev_weapon_id, VALVE_WEAPON_MP5);
   PASS();

   TEST("gives up when enemy is found");
   setup_tripmine_bot(testbot);
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   testbot.pBotEnemy = create_enemy_player(Vector(500, 0, 0));
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_tripmine_deploy_end, 0.0f, 0.01f);
   PASS();

   return 0;
}

static int test_deploy_tripmine_conditions(void)
{
   printf("BotDeployTripmine conditions:\n");
   bot_t testbot;
   edict_t *pEdict;

   TEST("no tripmines");
   pEdict = setup_tripmine_bot(testbot);
   pEdict->v.weapons = 1u << VALVE_WEAPON_MP5;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("recently attacked");
   setup_tripmine_bot(testbot);
   testbot.f_last_time_attacked = gpGlobals->time - 1.0f;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("satchel was detonated just before");
   setup_tripmine_bot(testbot);
   testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;
   testbot.f_shoot_time = gpGlobals->time + 0.5f;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   gpGlobals->time += 0.5f;
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   PASS();

   TEST("on ladder");
   setup_tripmine_bot(testbot);
   testbot.b_on_ladder = TRUE;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("no waypoint or special waypoint");
   setup_tripmine_bot(testbot);
   testbot.curr_waypoint_index = -1;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   testbot.curr_waypoint_index = 0;
   waypoints[0].flags = W_FL_LIFT_START;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("standing still");
   pEdict = setup_tripmine_bot(testbot);
   pEdict->v.velocity = Vector(0, 0, 0);
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("open area: wall too far");
   setup_tripmine_bot(testbot);
   corridor_y_min = -200;
   corridor_y_max = 200;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("open area: other side too far");
   setup_tripmine_bot(testbot);
   corridor_y_min = -80;
   corridor_y_max = 600;
   for (int i = 0; i < 20; i++)
   {
      testbot.f_tripmine_search_time = 0;
      ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   }
   PASS();

   TEST("moving wall");
   setup_tripmine_bot(testbot);
   corridor_wall_edict = mock_alloc_edict();
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("wall not facing the bot");
   setup_tripmine_bot(testbot);
   corridor_wall_slope = 1;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("rotating door turns into the beam");
   enum { YAW, ROLL };
   static const struct { Vector v_hinge, v_mins, v_maxs; int axis; qboolean placed; } doors[] = {
      { Vector(100, -34, 0), Vector(-2, 0, -54), Vector(2, 68, 54), YAW, FALSE },   // beam is at x=60
      { Vector(20, 100, 0), Vector(-2, 0, -54), Vector(2, 68, 54), YAW, FALSE },
      { Vector(100, -34, 0), Vector(-2, -68, -54), Vector(2, 0, 54), YAW, FALSE },
      { Vector(160, -34, 0), Vector(-2, 0, -54), Vector(2, 68, 54), YAW, TRUE },
      { Vector(60, 200, 0), Vector(-2, 0, -54), Vector(2, 68, 54), YAW, TRUE },
      { Vector(100, 0, 0), Vector(-2, -34, -54), Vector(2, 34, 54), YAW, TRUE },    // turns around its center
      { Vector(80, 0, 0), Vector(-2, -34, -54), Vector(2, 34, 54), YAW, FALSE },
      { Vector(100, -34, -200), Vector(-2, 0, -54), Vector(2, 68, 54), YAW, TRUE },  // other floors
      { Vector(100, -34, 200), Vector(-2, 0, -54), Vector(2, 68, 54), YAW, TRUE },
      { Vector(60, -34, -40), Vector(-32, 0, -2), Vector(32, 90, 2), ROLL, FALSE },  // hatch in the floor
      { Vector(60, -34, -200), Vector(-32, 0, -2), Vector(32, 90, 2), ROLL, TRUE } };
   for (unsigned int i = 0; i < ARRAYSIZE(doors); i++)
   {
      setup_tripmine_bot(testbot);
      edict_t *pDoor = mock_alloc_edict();
      mock_set_classname(pDoor, "func_door_rotating");
      pDoor->v.origin = doors[i].v_hinge;
      pDoor->v.mins = doors[i].v_mins;
      pDoor->v.maxs = doors[i].v_maxs;
      pDoor->v.size = pDoor->v.maxs - pDoor->v.mins;
      pDoor->v.movedir = (doors[i].axis == YAW) ? Vector(0, -1, 0) : Vector(0, 0, 1);
      ASSERT_INT(BotDeployTripmine(testbot), doors[i].placed);
   }
   PASS();

   TEST("floor too low or too high for ducking under");
   setup_tripmine_bot(testbot);
   corridor_floor = -100;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   setup_tripmine_bot(testbot);
   corridor_floor = -10;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("own mine nearby or all placed");
   pEdict = setup_tripmine_bot(testbot);
   for (int i = 0; i < MAX_OWN_TRIPMINES; i++)
   {
      own_tripmine_t &mine = testbot.own_tripmines[i];
      mine.v_origin = Vector(200 + i * 1000, 72, 28);
      mine.v_end = Vector(200 + i * 1000, -80, 28);
      mine.pEdict = create_placed_tripmine(NULL, mine.v_origin, -90);
      mine.f_time = 0;
   }
   mock_set_classname(testbot.own_tripmines[1].pEdict, "");
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   testbot.f_tripmine_search_time = 0;
   mock_set_classname(testbot.own_tripmines[0].pEdict, "");
   ASSERT_INT(BotDeployTripmine(testbot), TRUE);
   testbot.f_tripmine_deploy_end = 0;
   testbot.f_tripmine_search_time = 0;
   testbot.f_pause_time = 0;
   mock_set_classname(testbot.own_tripmines[0].pEdict, "monster_tripmine");
   mock_set_classname(testbot.own_tripmines[1].pEdict, "monster_tripmine");
   pEdict->v.origin.x = -5000;
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   return 0;
}

static int test_duck_under_own_tripmines(void)
{
   printf("BotDuckUnderTeamTripmines:\n");
   bot_t testbot;
   edict_t *pEdict = setup_tripmine_bot(testbot);
   own_tripmine_t &mine = testbot.own_tripmines[0];

   mine.v_origin = Vector(150, 72, 28);
   mine.v_end = Vector(150, -80, 28);
   mine.pEdict = create_placed_tripmine(NULL, mine.v_origin, -90);
   mine.f_time = gpGlobals->time;

   TEST("beam not active yet");
   pEdict->v.button = IN_JUMP;
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   PASS();

   TEST("new mine is avoided when selecting place for jump");
   ASSERT_FALSE(BotIsNearTeamTripmine(testbot, Vector(0, 0, 0), 0.0f, 1.5f));
   ASSERT_TRUE(BotIsNearTeamTripmine(testbot, Vector(0, 0, 0), 0.0f, 0.0f));
   ASSERT_FALSE(BotIsNearTeamTripmine(testbot, Vector(-40, 0, 0), 0.0f, 0.0f));
   ASSERT_TRUE(BotIsNearTeamTripmine(testbot, Vector(-40, 0, 0), 24.0f, 0.0f));
   PASS();

   TEST("ducks and does not jump near beam");
   gpGlobals->time += 5.0f;
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, IN_DUCK);
   PASS();

   TEST("stands up when far enough from beam");
   pEdict->v.button = 0;
   pEdict->v.origin.x = 350;
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, 0);
   PASS();

   TEST("beam without length");
   mine.v_end = mine.v_origin;
   pEdict->v.origin = Vector(150, 0, 0);
   pEdict->v.button = 0;
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, IN_DUCK);
   mine.v_end = Vector(150, -80, 28);
   PASS();

   TEST("jumps out of water, and does not duck on ladder or when flying");
   testbot.b_in_water = TRUE;
   pEdict->v.button = IN_JUMP;
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, IN_JUMP | IN_DUCK);
   testbot.b_in_water = FALSE;
   pEdict->v.button = IN_JUMP;
   testbot.b_on_ladder = TRUE;
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   testbot.b_on_ladder = FALSE;
   testbot.jump_state = JUMP_FLYING;
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   testbot.jump_state = JUMP_NONE;
   PASS();

   TEST("beam on other floor or beyond its end is ignored");
   pEdict->v.button = 0;
   pEdict->v.origin = Vector(150, 0, 300);
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, 0);
   pEdict->v.origin = Vector(150, 400, 0);
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, 0);
   PASS();

   return 0;
}

static edict_t *team_test_enemy;
static char team_test_buffers[2][8] = { "robo", "gordon" };

static char *team_test_info_buffer(edict_t *pEdict)
{
   return team_test_buffers[pEdict == team_test_enemy];
}

static char *team_test_info_value(char *infobuffer, char *key)
{
   (void)key;
   return infobuffer;
}

static int test_team_tripmines(void)
{
   printf("Tripmines of team mates:\n");
   bot_t testbot;
   edict_t *pEdict = setup_tripmine_bot(testbot);
   bot_t &mate = bots[3];

   memset(bots, 0, sizeof(bots));
   mate.is_used = TRUE;
   mate.pEdict = mock_alloc_edict();
   own_tripmine_t &mine = mate.own_tripmines[MAX_OWN_TRIPMINES - 1];
   mine.v_origin = Vector(0, 72, 28);
   mine.v_end = Vector(0, -80, 28);
   mine.pEdict = create_placed_tripmine(NULL, mine.v_origin, -90);
   mine.f_time = gpGlobals->time;
   gpGlobals->time += 5.0f;

   TEST("not known without teamplay");
   ASSERT_INT(BotIsTeamTripmine(testbot, mine.pEdict), FALSE);
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, 0);
   PASS();

   TEST("known, ducked under and no other mine near it in teamplay");
   is_team_play = TRUE;
   ASSERT_INT(BotIsTeamTripmine(testbot, mine.pEdict), TRUE);
   BotDuckUnderTeamTripmines(testbot);
   ASSERT_INT(pEdict->v.button, IN_DUCK);
   ASSERT_INT(BotDeployTripmine(testbot), FALSE);
   PASS();

   TEST("own mines are listed once");
   {
      bot_t &self = bots[0];
      int index = 0, count = 0;

      self = testbot;
      self.is_used = TRUE;
      self.own_tripmines[0] = mine;
      while (BotNextTeamTripmine(self, index) != NULL)
         count++;
      ASSERT_INT(count, 2);
      memset(&self, 0, sizeof(self));
   }
   PASS();

   TEST("mine of bot in other team is not known");
   {
      char *(*old_fn)(char *, char *) = g_engfuncs.pfnInfoKeyValue;
      char *(*old_buffer_fn)(edict_t *) = g_engfuncs.pfnGetInfoKeyBuffer;

      team_test_enemy = mate.pEdict;
      g_engfuncs.pfnGetInfoKeyBuffer = team_test_info_buffer;
      g_engfuncs.pfnInfoKeyValue = team_test_info_value;
      pEdict->v.button = 0;
      ASSERT_INT(BotIsTeamTripmine(testbot, mine.pEdict), FALSE);
      BotDuckUnderTeamTripmines(testbot);
      ASSERT_INT(pEdict->v.button, 0);
      team_test_enemy = NULL;
      ASSERT_INT(BotIsTeamTripmine(testbot, mine.pEdict), TRUE);
      g_engfuncs.pfnGetInfoKeyBuffer = old_buffer_fn;
      g_engfuncs.pfnInfoKeyValue = old_fn;
   }
   PASS();

   TEST("not known after bot has left");
   mate.is_used = FALSE;
   ASSERT_INT(BotIsTeamTripmine(testbot, mine.pEdict), FALSE);
   PASS();

   is_team_play = FALSE;
   memset(bots, 0, sizeof(bots));
   return 0;
}

// ============================================================
// Original breakable tests (preserved)
// ============================================================

static int test_mode0_no_breakables_targeted(void)
{
   printf("BotFindEnemy mode 0 (disabled):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pBreakable = create_breakable(Vector(100, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   bot_shoot_breakables = 0;

   TEST("mode 0: breakable not targeted");
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   return 0;
}

static int test_mode1_breakable_targeted(void)
{
   printf("BotFindEnemy mode 1 (all breakables):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.v_angle = Vector(0, 0, 0);

   edict_t *pBreakable = create_breakable(Vector(100, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   bot_shoot_breakables = 1;

   TEST("mode 1: visible breakable targeted");
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pBreakable);
   PASS();

   return 0;
}

static int test_mode1_dead_breakable_not_targeted(void)
{
   printf("BotFindEnemy mode 1 (dead breakable):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pBreakable = create_breakable(Vector(100, 0, 0), 50);
   pBreakable->v.deadflag = DEAD_DEAD;
   mock_add_breakable(pBreakable, TRUE);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   bot_shoot_breakables = 1;

   TEST("mode 1: dead breakable not targeted");
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   return 0;
}

static int test_mode2_breakable_not_blocking(void)
{
   printf("BotFindEnemy mode 2 (path-only, not blocking):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pBreakable = create_breakable(Vector(0, 200, 0), 50);
   mock_add_breakable(pBreakable, TRUE);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   bot_shoot_breakables = 2;

   TEST("mode 2: non-blocking breakable not targeted");
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   return 0;
}

static int test_mode2_breakable_blocking_path(void)
{
   printf("BotFindEnemy mode 2 (path-only, blocking):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.v_angle = Vector(0, 0, 0);

   edict_t *pBreakable = create_breakable(Vector(50, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);

   g_trace_hit_edict = pBreakable;
   mock_trace_hull_fn = trace_hit_breakable_hull;
   mock_trace_line_fn = trace_nohit;

   bot_shoot_breakables = 2;

   TEST("mode 2: blocking breakable targeted");
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pBreakable);
   PASS();

   return 0;
}

static float g_breakable_direction;
static qboolean g_breakable_in_view;

static void trace_breakable_above(const float *v1, const float *v2,
                                  int fNoMonsters, int hullNumber,
                                  edict_t *pentToSkip, TraceResult *ptr)
{
   trace_hit_breakable_hull(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
   if ((v1[0] != v2[0]) ? !g_breakable_in_view : (v2[2] - v1[2]) * g_breakable_direction <= 0)
      ptr->pHit = NULL;  // wall
}

static int test_mode2_breakable_on_ladder(void)
{
   static const struct
   {
      const char *name;
      qboolean on_ladder;
      int ladder_dir;
      float direction;
      int shoot_breakables;
      qboolean is_found, in_view;
   } cases[] = {
      { "mode 2: breakable above is found, view hits it too", TRUE, LADDER_UP, 1, 2, TRUE, TRUE },
      { "mode 2: breakable below is found, view hits it too", TRUE, LADDER_DOWN, -1, 2, TRUE, TRUE },
      { "mode 2: breakable above is found when climbing up", TRUE, LADDER_UP, 1, 2, TRUE },
      { "mode 2: breakable below is found when climbing down", TRUE, LADDER_DOWN, -1, 2, TRUE },
      { "mode 1: breakable above is found when climbing up", TRUE, LADDER_UP, 1, 1, TRUE },
      { "mode 1: breakable below is found when climbing down", TRUE, LADDER_DOWN, -1, 1, TRUE },
      { "mode 0: breakable above is not shot", TRUE, LADDER_UP, 1, 0, FALSE },
      { "mode 2: breakable above does not matter when going down", TRUE, LADDER_DOWN, 1, 2, FALSE },
      { "mode 2: breakable below does not matter when going up", TRUE, LADDER_UP, -1, 2, FALSE },
      { "mode 2: direction on ladder is not known, breakable above", TRUE, LADDER_UNKNOWN, 1, 2, FALSE },
      { "mode 2: direction on ladder is not known, breakable below", TRUE, LADDER_UNKNOWN, -1, 2, FALSE },
      { "mode 2: breakable above does not matter on floor", FALSE, LADDER_UP, 1, 2, FALSE },
   };

   printf("BotFindEnemy mode 2 (on ladder):\n");

   for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
   {
      mock_reset();
      setup_skill_settings();

      edict_t *pBotEdict = mock_alloc_edict();
      bot_t testbot;
      setup_bot_for_test(testbot, pBotEdict);
      pBotEdict->v.v_angle = Vector((cases[i].ladder_dir == LADDER_DOWN) ? 60 : -60, 0, 0);
      testbot.b_on_ladder = cases[i].on_ladder;
      testbot.ladder_dir = cases[i].ladder_dir;

      // center is behind the bot
      edict_t *pBreakable = create_breakable(Vector(-60, 0, 20 * cases[i].direction), 50);
      ASSERT_FALSE(FInViewCone(pBreakable->v.origin, pBotEdict));
      mock_add_breakable(pBreakable, TRUE);

      g_trace_hit_edict = pBreakable;
      g_breakable_direction = cases[i].direction;
      g_breakable_in_view = cases[i].in_view;
      mock_trace_hull_fn = trace_breakable_above;
      mock_trace_line_fn = trace_nohit;
      bot_shoot_breakables = cases[i].shoot_breakables;

      TEST(cases[i].name);
      BotFindEnemy(testbot);
      ASSERT_PTR_EQ(testbot.pBotEnemy, cases[i].is_found ? pBreakable : NULL);
      PASS();
   }

   return 0;
}

static int test_shoots_breakable(void)
{
   printf("BotShootsBreakable:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBreakable = create_breakable(Vector(50, 0, 0), 50);
   edict_t *pOther = create_breakable(Vector(50, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);

   bot_t testbot;
   setup_bot_for_test(testbot, mock_alloc_edict());
   testbot.b_has_enough_ammo_for_good_weapon = TRUE;
   testbot.pEdict->v.weapons = 1u << VALVE_WEAPON_CROWBAR;

   TEST("only what bots shoot and can break");
   for (int mode = 0; mode <= 2; mode++)
   {
      bot_shoot_breakables = mode;
      ASSERT_INT(BotShootsBreakable(testbot, pBreakable), mode != 0);
      ASSERT_INT(BotCanShootBreakable(pBreakable), mode != 0);
   }
   ASSERT_FALSE(BotCanShootBreakable(pOther));
   ASSERT_FALSE(BotCanShootBreakable(NULL));
   ASSERT_FALSE(BotShootsBreakable(testbot, pOther));
   ASSERT_FALSE(BotShootsBreakable(testbot, NULL));
   for (int i = 0; i < 5; i++)
   {
      const entvars_t saved = pBreakable->v;
      switch (i)
      {
      case 0: pBreakable->v.takedamage = DAMAGE_NO; break;
      case 1: pBreakable->v.solid = SOLID_NOT; break;
      case 2: pBreakable->v.deadflag = DEAD_DEAD; break;
      case 3: pBreakable->v.health = 0; break;
      case 4: pBreakable->v.health = 8001; break;
      }
      ASSERT_FALSE(BotShootsBreakable(testbot, pBreakable));
      pBreakable->v = saved;
   }
   ASSERT_TRUE(BotShootsBreakable(testbot, pBreakable));
   PASS();

   TEST("only when bot shoots");
   b_botdontshoot = TRUE;
   ASSERT_FALSE(BotShootsBreakable(testbot, pBreakable));
   ASSERT_FALSE(BotCanShootBreakable(pBreakable));
   b_botdontshoot = FALSE;
   testbot.b_low_health = TRUE;
   ASSERT_FALSE(BotShootsBreakable(testbot, pBreakable));
   testbot.f_last_time_attacked = gpGlobals->time - 2.0f;
   ASSERT_TRUE(BotShootsBreakable(testbot, pBreakable));
   testbot.f_last_time_attacked = gpGlobals->time - 4.0f;
   testbot.b_low_health = FALSE;
   testbot.b_has_enough_ammo_for_good_weapon = FALSE;
   ASSERT_FALSE(BotShootsBreakable(testbot, pBreakable));
   testbot.b_has_enough_ammo_for_good_weapon = TRUE;
   mock_is_leaving_water = TRUE;
   ASSERT_FALSE(BotShootsBreakable(testbot, pBreakable));
   mock_is_leaving_water = FALSE;
   ASSERT_TRUE(BotShootsBreakable(testbot, pBreakable));
   testbot.pEdict->v.weapons = 0;
   ASSERT_FALSE(BotShootsBreakable(testbot, pBreakable));
   ASSERT_TRUE(BotCanShootBreakable(pBreakable));
   PASS();

   return 0;
}

static int test_mode2_breakable_behind(void)
{
   printf("BotFindEnemy mode 2 (center is behind):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pBreakable = create_breakable(Vector(-50, 0, 0), 50);
   mock_add_breakable(pBreakable, TRUE);

   g_trace_hit_edict = pBreakable;
   mock_trace_hull_fn = trace_hit_breakable_hull;
   mock_trace_line_fn = trace_nohit;
   bot_shoot_breakables = 2;

   TEST("mode 2: center of breakable has to be in view");
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   TEST("mode 2: center of breakable is behind a wall");
   pBotEdict->v.v_angle = Vector(0, 180, 0);
   ASSERT_TRUE(FInViewCone(pBreakable->v.origin, pBotEdict));
   mock_trace_line_fn = [](const float *, const float *, int, int, edict_t *, TraceResult *ptr) {
      ptr->flFraction = 0.5f;
      ptr->pHit = NULL;
   };
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   mock_trace_line_fn = trace_nohit;
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pBreakable);
   PASS();

   return 0;
}

static int test_mode2_dead_breakable_blocking(void)
{
   printf("BotFindEnemy mode 2 (dead breakable blocking):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pBreakable = create_breakable(Vector(50, 0, 0), 50);
   pBreakable->v.deadflag = DEAD_DEAD;
   mock_add_breakable(pBreakable, TRUE);

   g_trace_hit_edict = pBreakable;
   mock_trace_hull_fn = trace_hit_breakable_hull;
   mock_trace_line_fn = trace_nohit;

   bot_shoot_breakables = 2;

   TEST("mode 2: dead breakable blocking not targeted");
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   return 0;
}

static int test_mode1_unbreakable_glass_not_targeted(void)
{
   printf("BotFindEnemy mode 1 (unbreakable glass):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pBreakable = create_breakable(Vector(100, 0, 0), 50);
   mock_add_breakable(pBreakable, FALSE);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   bot_shoot_breakables = 1;

   TEST("mode 1: unbreakable glass not targeted");
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   return 0;
}

static int test_mode1_high_health_breakable_skipped(void)
{
   printf("BotFindEnemy mode 1 (high health breakable):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pBreakable = create_breakable(Vector(100, 0, 0), 9000);
   mock_add_breakable(pBreakable, TRUE);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   bot_shoot_breakables = 1;

   TEST("mode 1: high health breakable (>8000) skipped");
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   return 0;
}

// ============================================================
// Group 8: RANDOM mock-dependent tests
// ============================================================

static int test_bot_find_enemy_jump_on_kill(void)
{
   printf("BotFindEnemy jump on kill (RANDOM mock):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("dead enemy + random <= 10 -> jump");
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   pEnemy->v.deadflag = DEAD_DEAD;
   pEnemy->v.health = 0;
   testbot.pBotEnemy = pEnemy;
   mock_random_long_ret = 5; // <= 10
   pBotEdict->v.button = 0;
   BotFindEnemy(testbot);
   ASSERT_TRUE((pBotEdict->v.button & IN_JUMP) != 0);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   TEST("dead enemy + random > 10 -> no jump");
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   pEnemy->v.deadflag = DEAD_DEAD;
   pEnemy->v.health = 0;
   testbot.pBotEnemy = pEnemy;
   mock_random_long_ret = 50; // > 10
   pBotEdict->v.button = 0;
   BotFindEnemy(testbot);
   ASSERT_TRUE((pBotEdict->v.button & IN_JUMP) == 0);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   PASS();

   TEST("chat protected enemy -> no jump (even with random <= 10)");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   // Make enemy chat protected by setting last_time_not_facing_wall to old value
   {
      int pidx = ENTINDEX(pEnemy) - 1;
      if (pidx >= 0 && pidx < 32)
         players[pidx].last_time_not_facing_wall = gpGlobals->time - 100;
   }
   testbot.pBotEnemy = pEnemy;
   mock_random_long_ret = 5;
   pBotEdict->v.button = 0;
   BotFindEnemy(testbot);
   // chatprot is TRUE so jump should NOT happen
   ASSERT_TRUE((pBotEdict->v.button & IN_JUMP) == 0);
   PASS();

   return 0;
}

static int test_bot_find_enemy_sound_enemy_path(void)
{
   printf("BotFindEnemy sound enemy is_sound_enemy path:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   // Set up sound entity
   static CSoundEnt soundEnt;
   pSoundEnt = &soundEnt;
   pSoundEnt->Initialize();

   // Put bot in bots[] array
   int bot_idx = 0;
   bots[bot_idx] = testbot;
   bots[bot_idx].pEdict = pBotEdict;

   TEST("sound enemy found and reaction time set (line 1084)");
   // Enemy behind bot (out of view cone) so normal player search skips it.
   // But sound system + BotFindEnemyNearestToPoint finds it.
   edict_t *pEnemy = create_enemy_player(Vector(-200, 0, 0)); // behind bot
   bots[bot_idx].pEdict->v.v_angle = Vector(0, 0, 0); // looking forward (+X)
   bots[bot_idx].f_next_find_visible_sound_enemy_time = 0;
   CSoundEnt::InsertSound(pEnemy, 1, Vector(-200, 0, 0), 2000, 5.0, -1);
   BotFindEnemy(bots[bot_idx]);
   ASSERT_PTR_EQ(bots[bot_idx].pBotEnemy, pEnemy);
   // Sound enemy found -> is_sound_enemy=TRUE (line 1084), reaction time set
   ASSERT_TRUE(bots[bot_idx].f_reaction_target_time > gpGlobals->time);
   ASSERT_INT(bots[bot_idx].waypoint_goal, -1);
   ASSERT_INT(bots[bot_idx].wpt_goal_type, WPT_GOAL_ENEMY);
   PASS();

   // Reset for next test in same sound environment
   bots[bot_idx].pBotEnemy = NULL;
   pSoundEnt->Initialize();

   TEST("sound enemy: ideal_yaw faces enemy, not world origin");
   // Place enemy at (0, -300, 0) behind bot (+Y facing would miss too)
   // Bot at origin facing +X, enemy behind/left -> not in view cone for
   // normal player scan, found only via sound.
   edict_t *pEnemy2 = create_enemy_player(Vector(0, -300, 0));
   bots[bot_idx].pEdict->v.v_angle = Vector(0, 0, 0); // face +X
   bots[bot_idx].pEdict->v.ideal_yaw = 0;
   bots[bot_idx].f_next_find_visible_sound_enemy_time = 0;
   CSoundEnt::InsertSound(pEnemy2, 1, Vector(0, -300, 0), 2000, 5.0, -1);
   BotFindEnemy(bots[bot_idx]);
   ASSERT_PTR_EQ(bots[bot_idx].pBotEnemy, pEnemy2);
   // With the bug, v_newenemy is (0,0,0) from init, so ideal_yaw would be
   // 0 or -90 (depending on VecToAngles of zero vec). Correct: ~-90.
   ASSERT_FLOAT_NEAR(bots[bot_idx].pEdict->v.ideal_yaw, -90.0, 1.0);
   PASS();

   pSoundEnt = NULL;
   return 0;
}

static int test_bot_point_gun_negative_pitch(void)
{
   printf("BotPointGun negative pitch_speed path:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;

   TEST("turn to left makes upward turn faster too");
   testbot.pBotEnemy = NULL;
   testbot.curr_waypoint_index = -1;
   testbot.pBotPickupItem = NULL;
   turn_from_rest(testbot, -30.0, 0.0);
   float up_speed = pBotEdict->v.pitch_speed;
   ASSERT_TRUE(up_speed < 0);
   turn_from_rest(testbot, -30.0, 10.0);
   ASSERT_TRUE(pBotEdict->v.pitch_speed < up_speed);
   PASS();

   TEST("downward turn makes turn to right faster too");
   turn_from_rest(testbot, 0.0, -30.0);
   float right_speed = pBotEdict->v.yaw_speed;
   ASSERT_TRUE(right_speed < 0);
   turn_from_rest(testbot, 60.0, -30.0);
   ASSERT_TRUE(pBotEdict->v.yaw_speed < right_speed);
   PASS();

   return 0;
}

static int test_bot_fire_weapon_percent_selection(void)
{
   printf("BotFireWeapon percent-based weapon selection (RANDOM mock):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;

   // Give bot shotgun with ammo
   int sg_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++) {
      if (weapon_select[i].iId == VALVE_WEAPON_SHOTGUN) {
         sg_idx = i;
         break;
      }
   }

   TEST("random selects first weapon in percent list");
   if (sg_idx >= 0) {
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      int ammo1_idx = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
      if (ammo1_idx >= 0 && ammo1_idx < MAX_AMMO_SLOTS)
         testbot.m_rgAmmo[ammo1_idx] = 50;
      fire_delay[sg_idx].iId = VALVE_WEAPON_SHOTGUN;

      mock_random_long_ret = 0; // pick first weapon in list
      qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
      ASSERT_INT(res, TRUE);
   }
   PASS();

   TEST("random selects high percent value");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;

   if (sg_idx >= 0) {
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      int ammo1_idx = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
      if (ammo1_idx >= 0 && ammo1_idx < MAX_AMMO_SLOTS)
         testbot.m_rgAmmo[ammo1_idx] = 50;
      fire_delay[sg_idx].iId = VALVE_WEAPON_SHOTGUN;

      mock_random_long_ret = 9999; // high value, gets clamped to total_percent-1
      qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
      ASSERT_INT(res, TRUE);
   }
   PASS();

   return 0;
}

static int test_bot_fire_weapon_reuse_with_choice(void)
{
   printf("BotFireWeapon reuse path with weapon_choice:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   TEST("reuse with direct weapon_choice match");
   {
      int crow_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_CROWBAR) {
            crow_idx = i;
            break;
         }
      }
      if (crow_idx >= 0) {
         testbot.current_weapon_index = crow_idx;
         testbot.current_weapon.iId = VALVE_WEAPON_CROWBAR;
         pBotEdict->v.weapons = (1u << VALVE_WEAPON_CROWBAR);
         testbot.f_weaponchange_time = 0;
         fire_delay[crow_idx].iId = VALVE_WEAPON_CROWBAR;

         // weapon_choice matches directly -> enters reuse path line 1499
         qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, VALVE_WEAPON_CROWBAR);
         ASSERT_INT(res, TRUE);
      }
   }
   PASS();

   return 0;
}

static int test_bot_fire_weapon_min_skill_both(void)
{
   printf("BotFireWeapon min-skill fallback with both attacks:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   testbot.bot_skill = 0; // best skill

   // Find a weapon that has both primary and secondary valid at distance 200
   // Use glock which has both attacks
   int glock_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++) {
      if (weapon_select[i].iId == VALVE_WEAPON_GLOCK) {
         glock_idx = i;
         break;
      }
   }

   TEST("min-skill fallback: primary_skill < secondary_skill -> use secondary");
   ASSERT_TRUE(glock_idx >= 0);
   {
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_GLOCK);
      int ammo1_idx = weapon_defs[VALVE_WEAPON_GLOCK].iAmmo1;
      if (ammo1_idx >= 0 && ammo1_idx < MAX_AMMO_SLOTS)
         testbot.m_rgAmmo[ammo1_idx] = 50;
      fire_delay[glock_idx].iId = VALVE_WEAPON_GLOCK;

      // Temporarily set use_percent to 0 and make sure avoid_this_gun is FALSE
      int old_percent = weapon_select[glock_idx].use_percent;
      weapon_select[glock_idx].use_percent = 0; // skip percent selection

      // Save and modify skill levels to force the min-skill both-attacks path
      int old_primary_skill = weapon_select[glock_idx].primary_skill_level;
      int old_secondary_skill = weapon_select[glock_idx].secondary_skill_level;
      weapon_select[glock_idx].primary_skill_level = 1;
      weapon_select[glock_idx].secondary_skill_level = 2;

      qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);

      // Restore
      weapon_select[glock_idx].use_percent = old_percent;
      weapon_select[glock_idx].primary_skill_level = old_primary_skill;
      weapon_select[glock_idx].secondary_skill_level = old_secondary_skill;

      ASSERT_INT(res, TRUE);
      ASSERT_INT(testbot.current_weapon_index, glock_idx);
      ASSERT_INT(pBotEdict->v.button, IN_ATTACK2);
   }
   PASS();

   TEST("min-skill fallback: secondary_skill < primary_skill -> use primary");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   testbot.bot_skill = 0;

   ASSERT_TRUE(glock_idx >= 0);
   {
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_GLOCK);
      int ammo1_idx = weapon_defs[VALVE_WEAPON_GLOCK].iAmmo1;
      if (ammo1_idx >= 0 && ammo1_idx < MAX_AMMO_SLOTS)
         testbot.m_rgAmmo[ammo1_idx] = 50;
      fire_delay[glock_idx].iId = VALVE_WEAPON_GLOCK;

      int old_percent = weapon_select[glock_idx].use_percent;
      weapon_select[glock_idx].use_percent = 0;

      int old_primary_skill = weapon_select[glock_idx].primary_skill_level;
      int old_secondary_skill = weapon_select[glock_idx].secondary_skill_level;
      weapon_select[glock_idx].primary_skill_level = 2;
      weapon_select[glock_idx].secondary_skill_level = 1;

      qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);

      weapon_select[glock_idx].use_percent = old_percent;
      weapon_select[glock_idx].primary_skill_level = old_primary_skill;
      weapon_select[glock_idx].secondary_skill_level = old_secondary_skill;

      ASSERT_INT(res, TRUE);
      ASSERT_INT(testbot.current_weapon_index, glock_idx);
      ASSERT_INT(pBotEdict->v.button, IN_ATTACK);
   }
   PASS();

   return 0;
}

static int test_bot_fire_weapon_avoid_skill_strip(void)
{
   printf("BotFireWeapon avoid fallback with skill strip:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   testbot.bot_skill = 4; // worst skill

   TEST("avoid weapon with skill check stripping primary attack");
   {
      int crow_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_CROWBAR) {
            crow_idx = i;
            break;
         }
      }
      ASSERT_TRUE(crow_idx >= 0);
      {
         pBotEdict->v.weapons = (1u << VALVE_WEAPON_CROWBAR);
         fire_delay[crow_idx].iId = VALVE_WEAPON_CROWBAR;

         // Save and modify weapon properties
         qboolean old_avoid = weapon_select[crow_idx].avoid_this_gun;
         int old_percent = weapon_select[crow_idx].use_percent;
         int old_primary_skill = weapon_select[crow_idx].primary_skill_level;
         int old_secondary_skill = weapon_select[crow_idx].secondary_skill_level;

         weapon_select[crow_idx].avoid_this_gun = TRUE;
         weapon_select[crow_idx].use_percent = 0;
         // primary_skill_level=3, secondary_skill_level=5
         // weapon_skill=4: 4 <= 3 = FALSE (primary stripped), 4 <= 5 = TRUE (secondary ok)
         weapon_select[crow_idx].primary_skill_level = 3;
         weapon_select[crow_idx].secondary_skill_level = 5;
         testbot.weapon_skill = 4;

         qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);

         weapon_select[crow_idx].avoid_this_gun = old_avoid;
         weapon_select[crow_idx].use_percent = old_percent;
         weapon_select[crow_idx].primary_skill_level = old_primary_skill;
         weapon_select[crow_idx].secondary_skill_level = old_secondary_skill;

         ASSERT_INT(res, TRUE);
         ASSERT_INT(testbot.current_weapon_index, crow_idx);
         ASSERT_INT(pBotEdict->v.button, IN_ATTACK2);
      }
   }
   PASS();

   return 0;
}

static int test_bot_fire_weapon_underwater(void)
{
   printf("BotFireWeapon underwater weapon reset:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.b_in_water = TRUE;

   TEST("underwater weapon keeps its index and charge");
   {
      int idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].can_use_underwater && !weapon_select[i].avoid_this_gun) {
            idx = i;
            break;
         }
      }
      ASSERT_TRUE(idx >= 0);
      {
         testbot.current_weapon_index = idx;
         testbot.current_weapon.iId = weapon_select[idx].iId;
         pBotEdict->v.weapons = (1u << weapon_select[idx].iId);
         testbot.charging_weapon_id = weapon_select[idx].iId;
         testbot.f_primary_charging = gpGlobals->time + 1.0;
         testbot.f_secondary_charging = -1;
         // Charging returns before any code that selects weapon
         ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
         ASSERT_INT(testbot.current_weapon_index, idx);
         ASSERT_FLOAT(testbot.f_primary_charging, gpGlobals->time + 1.0f);
         ASSERT_INT(pBotEdict->v.button, IN_ATTACK);
      }
   }
   PASS();

   TEST("underwater without current weapon stops charging");
   testbot.current_weapon_index = -1;
   testbot.f_primary_charging = gpGlobals->time + 1.0;
   testbot.f_secondary_charging = gpGlobals->time + 1.0;
   pBotEdict->v.weapons = 0;
   pBotEdict->v.button = 0;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), FALSE);
   ASSERT_FLOAT(testbot.f_primary_charging, -1.0f);
   ASSERT_FLOAT(testbot.f_secondary_charging, -1.0f);
   ASSERT_INT(pBotEdict->v.button, 0);
   PASS();

   return 0;
}

static int test_bot_fire_selected_weapon_delays(void)
{
   printf("BotFireSelectedWeapon fire delays (RANDOM mock):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   bot_weapon_select_t select;
   memset(&select, 0, sizeof(select));
   select.iId = VALVE_WEAPON_GLOCK;
   select.type = WEAPON_FIRE;

   bot_fire_delay_t delay;
   memset(&delay, 0, sizeof(delay));
   delay.iId = VALVE_WEAPON_GLOCK;

   TEST("primary delay with mock_random_float_ret = high");
   delay.primary_base_delay = 0.1f;
   for (int sk = 0; sk < 5; sk++) {
      delay.primary_min_delay[sk] = 0.05f;
      delay.primary_max_delay[sk] = 0.15f;
   }
   mock_random_float_ret = 999.0f; // will be clamped to max_delay (0.15)
   pBotEdict->v.button = 0;
   BotFireSelectedWeapon(testbot, select, delay, TRUE, FALSE);
   // shoot_time = time + 0.1 + 0.15 = time + 0.25
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time + 0.25f, 0.001f);
   PASS();

   TEST("secondary delay with mock_random_float_ret = mid");
   delay.secondary_base_delay = 0.2f;
   for (int sk = 0; sk < 5; sk++) {
      delay.secondary_min_delay[sk] = 0.1f;
      delay.secondary_max_delay[sk] = 0.3f;
   }
   mock_random_float_ret = 0.2f; // within range [0.1, 0.3]
   pBotEdict->v.button = 0;
   BotFireSelectedWeapon(testbot, select, delay, FALSE, TRUE);
   // shoot_time = time + 0.2 + 0.2 = time + 0.4
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time + 0.4f, 0.001f);
   PASS();

   return 0;
}

static int test_bot_shoot_at_enemy_feet_player_hit(void)
{
   printf("BotShootAtEnemy feet trace hits player:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = gpGlobals->time + 10; // only aims

   // Find RPG weapon index for fire-at-feet
   int rpg_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++) {
      if (weapon_select[i].iId == VALVE_WEAPON_RPG) {
         rpg_idx = i;
         break;
      }
   }

   TEST("feet trace hits player -> aims at feet");
   ASSERT_TRUE(rpg_idx >= 0);
   {
      testbot.current_weapon_index = rpg_idx;

      // Trace that partially hits a player entity (using g_trace_hit_edict)
      struct FeetHitPlayer {
         static void trace(const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
         {
            (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
            // For the feet trace (low z destination), return partial hit on a player
            if (v2[2] < 0.0f) {
               ptr->flFraction = 0.95f; // >= 0.95
               ptr->pHit = g_trace_hit_edict; // hit a player
            } else {
               ptr->flFraction = 1.0f;
               ptr->pHit = NULL;
            }
            ptr->vecEndPos[0] = v2[0];
            ptr->vecEndPos[1] = v2[1];
            ptr->vecEndPos[2] = v2[2];
         }
      };
      g_trace_hit_edict = pEnemy;
      mock_trace_line_fn = FeetHitPlayer::trace;
      mock_trace_hull_fn = trace_nohit;

      BotShootAtEnemy(testbot);
      g_trace_hit_edict = NULL;

      const Vector v_feet = pEnemy->v.origin - pEnemy->v.view_ofs - GetGunPosition(pBotEdict);
      ASSERT_FLOAT_NEAR(pBotEdict->v.idealpitch, UTIL_WrapAngle(-UTIL_VecToAngles(v_feet).x), 0.01f);
   }
   mock_trace_line_fn = trace_nohit;
   PASS();

   return 0;
}

static int test_bot_shoot_at_enemy_angle_wrap(void)
{
   printf("BotShootAtEnemy angle wrapping:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(-200, -200, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = gpGlobals->time + 10; // only aims

   TEST("enemy behind and below -> aim angles are within 180");
   // Place enemy so UTIL_VecToAngles returns angles > 180
   pEnemy->v.origin = Vector(-200, -200, -200);
   BotShootAtEnemy(testbot);
   ASSERT_TRUE(is_aiming_at(testbot, pEnemy->v.origin));
   PASS();

   return 0;
}

static int test_bot_shoot_at_enemy_not_visible_reset(void)
{
   printf("BotShootAtEnemy not visible during fire -> reaction reset:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = 0;

   TEST("enemy hidden after aiming -> reaction reset, enemy kept");
   // Everything is visible until bot has turned its aim, then all is blocked
   static edict_t *s_aimer;
   s_aimer = pBotEdict;
   pBotEdict->v.idealpitch = 99.0f;
   struct AlternatingTrace {
      static void trace(const float *v1, const float *v2,
                        int fNoMonsters, int hullNumber,
                        edict_t *pentToSkip, TraceResult *ptr)
      {
         (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
         if (s_aimer->v.idealpitch == 99.0f) {
            ptr->flFraction = 1.0f;
            ptr->pHit = NULL;
         } else {
            ptr->flFraction = 0.3f;
            ptr->pHit = NULL;
         }
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };
   mock_trace_line_fn = AlternatingTrace::trace;
   mock_trace_hull_fn = trace_nohit;

   BotShootAtEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pEnemy);
   ASSERT_FLOAT(testbot.f_reaction_target_time, gpGlobals->time + skill_settings[testbot.bot_skill].react_delay_min);
   ASSERT_INT(pBotEdict->v.button, 0);
   mock_trace_line_fn = trace_nohit;
   PASS();

   return 0;
}

static int test_bot_detonate_satchel_switch(void)
{
   printf("BotDetonateSatchel phase 1 weapon switch:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.weapons = 1u << VALVE_WEAPON_SATCHEL;

   mock_trace_line_fn = trace_nohit;

   TEST("phase 1: should detonate but not holding satchel -> sets b_satchel_detonating");
   // Create satchel owned by bot with enemy nearby
   edict_t *pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = pBotEdict;
   pSatchel->v.origin = Vector(300, 0, 0);

   edict_t *pEnemy = create_enemy_player(Vector(350, 0, 0));
   (void)pEnemy;

   testbot.f_satchel_detonate_time = gpGlobals->time + 10.0; // not timed out
   testbot.f_satchel_check_time = 0; // allow check
   testbot.b_satchel_detonating = FALSE;
   testbot.current_weapon.iId = VALVE_WEAPON_GLOCK; // not holding satchel
   pBotEdict->v.button = 0;

   qboolean result = BotDetonateSatchel(testbot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(testbot.b_satchel_detonating, TRUE);
   ASSERT_TRUE(testbot.f_shoot_time >= gpGlobals->time + 0.25f);
   PASS();

   TEST("phase 1: check_time not reached -> returns FALSE");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;

   testbot.f_satchel_detonate_time = gpGlobals->time + 10.0;
   testbot.f_satchel_check_time = gpGlobals->time + 100.0; // far in future
   testbot.b_satchel_detonating = FALSE;
   result = BotDetonateSatchel(testbot);
   ASSERT_INT(result, FALSE);
   PASS();

   return 0;
}

static int test_bot_fire_weapon_melee_throttle(void)
{
   printf("BotFireWeapon weapon change throttle melee path:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   TEST("weaponchange throttle with melee weapon returns TRUE");
   {
      int crow_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_CROWBAR) {
            crow_idx = i;
            break;
         }
      }
      if (crow_idx >= 0) {
         testbot.current_weapon_index = crow_idx;
         weapon_select[crow_idx].avoid_this_gun = TRUE; // skip reuse path
         testbot.f_weaponchange_time = gpGlobals->time + 5.0; // throttle active
         qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
         // Melee weapon during throttle should return TRUE (keep tracking)
         ASSERT_INT(res, TRUE);
         weapon_select[crow_idx].avoid_this_gun = FALSE;
      }
   }
   PASS();

   return 0;
}

static int test_bot_fire_weapon_charging_delays(void)
{
   printf("BotFireWeapon charging weapon fire delays (RANDOM mock):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   // Set non-zero fire delays for gauss so we can test the delay path
   int gauss_delay_idx = -1;
   for (int i = 0; i < NUM_OF_WEAPON_SELECTS; i++) {
      if (fire_delay[i].iId == VALVE_WEAPON_GAUSS) {
         gauss_delay_idx = i;
         break;
      }
   }
   ASSERT_TRUE(gauss_delay_idx >= 0);

   // Save original and set test delays
   bot_fire_delay_t saved_delay = fire_delay[gauss_delay_idx];
   fire_delay[gauss_delay_idx].primary_base_delay = 0.1f;
   fire_delay[gauss_delay_idx].secondary_base_delay = 0.1f;
   for (int s = 0; s < 5; s++) {
      fire_delay[gauss_delay_idx].primary_min_delay[s] = 0.05f;
      fire_delay[gauss_delay_idx].primary_max_delay[s] = 0.5f;
      fire_delay[gauss_delay_idx].secondary_min_delay[s] = 0.05f;
      fire_delay[gauss_delay_idx].secondary_max_delay[s] = 0.5f;
   }

   TEST("primary charge release with specific random delay");
   mock_random_float_ret = 0.3f;
   testbot.f_primary_charging = gpGlobals->time - 0.1f; // ready to release
   testbot.charging_weapon_id = VALVE_WEAPON_GAUSS;
   pBotEdict->v.button = 0;
   qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
   ASSERT_INT(res, TRUE);
   ASSERT_TRUE(testbot.f_primary_charging == -1.0f);
   // f_shoot_time = time + 0.1 + clamp(0.3, 0.05, 0.5) = time + 0.4
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time + 0.4f, 0.001f);
   PASS();

   TEST("secondary charge release with specific random delay");
   mock_random_float_ret = 0.2f;
   testbot.f_primary_charging = -1;
   testbot.f_secondary_charging = gpGlobals->time - 0.1f;
   testbot.charging_weapon_id = VALVE_WEAPON_GAUSS;
   pBotEdict->v.button = 0;
   res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
   ASSERT_INT(res, TRUE);
   ASSERT_TRUE(testbot.f_secondary_charging == -1.0f);
   // f_shoot_time = time + 0.1 + clamp(0.2, 0.05, 0.5) = time + 0.3
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, gpGlobals->time + 0.3f, 0.001f);
   PASS();

   // Restore original delay values
   fire_delay[gauss_delay_idx] = saved_delay;

   return 0;
}

static int test_bot_remove_enemy_random_track_time(void)
{
   printf("BotRemoveEnemy track time with RANDOM mock:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   TEST("track time uses mock random (high value)");
   mock_random_float_ret = 999.0f; // will be clamped to max
   BotRemoveEnemy(testbot, TRUE, "test");
   // f_track_sound_time = time + clamped(track_sound_time_max)
   float max_track = skill_settings[testbot.bot_skill].track_sound_time_max;
   ASSERT_FLOAT_NEAR(testbot.f_track_sound_time,
                      gpGlobals->time + max_track, 0.01f);
   PASS();

   TEST("track time uses mock random (low value)");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   mock_random_float_ret = 0.0f; // will be clamped to min
   BotRemoveEnemy(testbot, TRUE, "test");
   float min_track = skill_settings[testbot.bot_skill].track_sound_time_min;
   ASSERT_FLOAT_NEAR(testbot.f_track_sound_time,
                      gpGlobals->time + min_track, 0.01f);
   PASS();

   return 0;
}

static int test_bot_reset_reaction_time_random(void)
{
   printf("BotResetReactionTime with RANDOM mock:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   TEST("high random -> max react delay");
   mock_random_float_ret = 999.0f; // clamped to max
   BotResetReactionTime(testbot, FALSE);
   float max_delay = skill_settings[testbot.bot_skill].react_delay_max;
   ASSERT_FLOAT_NEAR(testbot.f_reaction_target_time,
                      gpGlobals->time + max_delay, 0.01f);
   PASS();

   TEST("slow reaction with max random -> 4x max delay");
   mock_random_float_ret = 999.0f;
   BotResetReactionTime(testbot, TRUE);
   ASSERT_FLOAT_NEAR(testbot.f_reaction_target_time,
                      gpGlobals->time + max_delay * 4, 0.01f);
   PASS();

   TEST("low random -> min react delay");
   mock_random_float_ret = 0.0f; // clamped to min
   BotResetReactionTime(testbot, FALSE);
   float min_delay = skill_settings[testbot.bot_skill].react_delay_min;
   ASSERT_FLOAT_NEAR(testbot.f_reaction_target_time,
                      gpGlobals->time + min_delay, 0.01f);
   PASS();

   return 0;
}

static int test_bot_fire_weapon_better_choice(void)
{
   printf("BotFireWeapon reuse with BotGetBetterWeaponChoice:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;

   TEST("reuse path enters BotGetBetterWeaponChoice");
   {
      // Give bot crowbar as current weapon, and shotgun as potentially better
      int crow_idx = -1, sg_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_CROWBAR) crow_idx = i;
         if (weapon_select[i].iId == VALVE_WEAPON_SHOTGUN) sg_idx = i;
      }
      if (crow_idx >= 0 && sg_idx >= 0) {
         testbot.current_weapon_index = crow_idx;
         testbot.current_weapon.iId = VALVE_WEAPON_CROWBAR;
         pBotEdict->v.weapons = (1u << VALVE_WEAPON_CROWBAR) | (1u << VALVE_WEAPON_SHOTGUN);
         int ammo1_idx = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
         if (ammo1_idx >= 0 && ammo1_idx < MAX_AMMO_SLOTS)
            testbot.m_rgAmmo[ammo1_idx] = 50;
         fire_delay[crow_idx].iId = VALVE_WEAPON_CROWBAR;
         fire_delay[sg_idx].iId = VALVE_WEAPON_SHOTGUN;
         testbot.f_weaponchange_time = 0;

         // weapon_choice == 0, so BotGetBetterWeaponChoice is called
         qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
         ASSERT_INT(res, TRUE);
      }
   }
   PASS();

   return 0;
}

static int test_try_select_weapon_random(void)
{
   printf("TrySelectWeapon weaponchange_rate with RANDOM mock:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   bot_weapon_select_t select;
   memset(&select, 0, sizeof(select));
   select.iId = VALVE_WEAPON_SHOTGUN;
   safe_strcopy(select.weapon_name, sizeof(select.weapon_name), "weapon_shotgun");

   bot_fire_delay_t delay;
   memset(&delay, 0, sizeof(delay));
   delay.iId = VALVE_WEAPON_SHOTGUN;

   TEST("high random -> max weaponchange rate");
   mock_random_float_ret = 999.0f;
   testbot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   TrySelectWeapon(testbot, 3, select, delay);
   float max_rate = skill_settings[testbot.bot_skill].weaponchange_rate_max;
   ASSERT_FLOAT_NEAR(testbot.f_weaponchange_time,
                      gpGlobals->time + max_rate, 0.01f);
   PASS();

   TEST("low random -> min weaponchange rate");
   mock_random_float_ret = 0.0f;
   TrySelectWeapon(testbot, 3, select, delay);
   float min_rate = skill_settings[testbot.bot_skill].weaponchange_rate_min;
   ASSERT_FLOAT_NEAR(testbot.f_weaponchange_time,
                      gpGlobals->time + min_rate, 0.01f);
   PASS();

   return 0;
}

static int test_prediction_random_variation(void)
{
   printf("Prediction variation with RANDOM mock:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_hull_fn = trace_nohit;

   TEST("velocity variation with high random");
   mock_random_float_ret = 999.0f; // clamped to maxvar
   Vector vel(100, 0, 0);
   Vector result = AddPredictionVelocityVaritation(testbot, vel);
   float maxvar = 1.0f + skill_settings[testbot.bot_skill].ping_emu_speed_varitation;
   // Result should be scaled by maxvar
   ASSERT_FLOAT_NEAR(result.Length(), vel.Length() * maxvar, 1.0f);
   PASS();

   TEST("velocity variation with low random");
   mock_random_float_ret = 0.0f; // clamped to minvar
   result = AddPredictionVelocityVaritation(testbot, vel);
   float minvar = 1.0f - skill_settings[testbot.bot_skill].ping_emu_speed_varitation;
   ASSERT_FLOAT_NEAR(result.Length(), vel.Length() * minvar, 1.0f);
   PASS();

   TEST("position variation with specific random angle");
   mock_random_float_ret = 0.0f;
   Vector pos_result = AddPredictionPositionVaritation(testbot);
   // Result length should be ping_emu_position_varitation
   ASSERT_FLOAT_NEAR(pos_result.Length(),
                      skill_settings[testbot.bot_skill].ping_emu_position_varitation, 0.1f);
   PASS();

   return 0;
}

// ============================================================
// Group 9: Additional coverage tests for remaining uncovered lines
// ============================================================

// Mode 1: breakable distance skip (line 881) and monster tests (918, 935)
static int test_mode1_distance_and_monster_skips(void)
{
   printf("BotFindEnemy mode 1 distance/monster skip paths:\n");

   // --- Breakable distance skip (line 881) ---
   // Add close breakable FIRST, then far. The close one becomes nearest,
   // then the far one hits distance >= nearestdistance on line 881.
   mock_reset();
   setup_skill_settings();
   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.v_angle = Vector(0, 0, 0);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   bot_shoot_breakables = 1;

   TEST("mode 1: farther breakable skipped after closer found (line 881)");
   edict_t *pClose = create_breakable(Vector(30, 0, 0), 50);
   mock_add_breakable(pClose, TRUE);
   edict_t *pFar = create_breakable(Vector(200, 0, 0), 50);
   mock_add_breakable(pFar, TRUE);
   BotFindEnemy(testbot);
   ASSERT_PTR_EQ(testbot.pBotEnemy, pClose);
   bot_shoot_breakables = 0;
   PASS();

   // --- Dead monster skip (line 918) ---
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.v_angle = Vector(0, 0, 0);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   bot_shoot_breakables = 1;

   TEST("mode 1: dead monster skipped (line 918)");
   {
      edict_t *pM = mock_alloc_edict();
      mock_set_classname(pM, "monster_alien_grunt");
      pM->v.origin = Vector(100, 0, 0);
      pM->v.health = 0; // dead
      pM->v.flags = FL_MONSTER;
      pM->v.takedamage = DAMAGE_YES;
      pM->v.deadflag = DEAD_DEAD;
      pM->v.solid = SOLID_BBOX;
      pM->v.view_ofs = Vector(0, 0, 20);
      BotFindEnemy(testbot);
      ASSERT_PTR_NULL(testbot.pBotEnemy);
   }
   bot_shoot_breakables = 0;
   PASS();

   // --- Monster distance skip (line 935) ---
   // Add close monster first, then far monster.
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   pBotEdict->v.v_angle = Vector(0, 0, 0);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   bot_shoot_breakables = 1;

   TEST("mode 1: farther monster skipped after closer found (line 935)");
   {
      // Close monster
      edict_t *pMClose = mock_alloc_edict();
      mock_set_classname(pMClose, "monster_alien_grunt");
      pMClose->v.origin = Vector(50, 0, 0);
      pMClose->v.health = 100;
      pMClose->v.flags = FL_MONSTER;
      pMClose->v.takedamage = DAMAGE_YES;
      pMClose->v.deadflag = DEAD_NO;
      pMClose->v.solid = SOLID_BBOX;
      pMClose->v.view_ofs = Vector(0, 0, 20);

      // Far monster (iterated second, hits distance check)
      edict_t *pMFar = mock_alloc_edict();
      mock_set_classname(pMFar, "monster_alien_grunt");
      pMFar->v.origin = Vector(500, 0, 0);
      pMFar->v.health = 100;
      pMFar->v.flags = FL_MONSTER;
      pMFar->v.takedamage = DAMAGE_YES;
      pMFar->v.deadflag = DEAD_NO;
      pMFar->v.solid = SOLID_BBOX;
      pMFar->v.view_ofs = Vector(0, 0, 20);

      BotFindEnemy(testbot);
      ASSERT_PTR_EQ(testbot.pBotEnemy, pMClose);
   }
   bot_shoot_breakables = 0;
   PASS();

   return 0;
}

// Sound enemy is_sound_enemy path (line 1084) + sound distance/visibility (664, 674)
static int test_sound_enemy_detailed(void)
{
   printf("BotFindVisibleSoundEnemy detailed paths:\n");

   // --- Sound enemy farther than current best (line 664) ---
   mock_reset();
   setup_skill_settings();
   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   static CSoundEnt soundEnt;
   pSoundEnt = &soundEnt;
   pSoundEnt->Initialize();

   int bot_idx = 0;
   bots[bot_idx] = testbot;
   bots[bot_idx].pEdict = pBotEdict;

   TEST("sound: farther sound skipped after closer (line 664)");
   edict_t *pNear = create_enemy_player(Vector(200, 0, 0));
   edict_t *pFar = create_enemy_player(Vector(600, 0, 0));
   bots[bot_idx].f_next_find_visible_sound_enemy_time = 0;
   // Insert FAR first, then NEAR. Active list is LIFO, so NEAR is iterated first.
   // NEAR passes, sets mindistance. FAR iterated second -> hits line 664.
   CSoundEnt::InsertSound(pFar, 2, Vector(600, 0, 0), 2000, 5.0, -1);
   CSoundEnt::InsertSound(pNear, 1, Vector(200, 0, 0), 2000, 5.0, -1);
   // Call BotFindVisibleSoundEnemy directly to avoid normal player loop interference
   edict_t *result = BotFindVisibleSoundEnemy(bots[bot_idx]);
   ASSERT_PTR_EQ(result, pNear);
   PASS();

   // --- Sound enemy not visible (line 674) ---
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   pSoundEnt = &soundEnt;
   pSoundEnt->Initialize();
   bots[bot_idx] = testbot;
   bots[bot_idx].pEdict = pBotEdict;

   TEST("sound: enemy near sound but not visible from bot (line 674)");
   {
      edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
      bots[bot_idx].f_next_find_visible_sound_enemy_time = 0;
      CSoundEnt::InsertSound(pEnemy, 1, Vector(200, 0, 0), 2000, 5.0, -1);

      // Call BotFindVisibleSoundEnemy directly (static, accessible via #include).
      // BotFindEnemyNearestToPoint (line 585): traces from enemy to sound point.
      // Outer FVisible (line 673): traces from bot to enemy.
      // Use call counter: first UTIL_TraceLine passes (inner), second fails (outer).
      static int s_fvis_calls;
      s_fvis_calls = 0;
      struct InnerPassOuterFail {
         static void trace(const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
         {
            (void)v1; (void)v2; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
            s_fvis_calls++;
            if (s_fvis_calls <= 1) {
               ptr->flFraction = 1.0f;
            } else {
               ptr->flFraction = 0.3f;
            }
            ptr->pHit = NULL;
            ptr->vecEndPos[0] = v2[0];
            ptr->vecEndPos[1] = v2[1];
            ptr->vecEndPos[2] = v2[2];
         }
      };
      mock_trace_line_fn = InnerPassOuterFail::trace;
      mock_trace_hull_fn = trace_nohit;
      edict_t *result = BotFindVisibleSoundEnemy(bots[bot_idx]);
      ASSERT_PTR_NULL(result);
      mock_trace_line_fn = trace_nohit;
   }
   PASS();

   pSoundEnt = NULL;
   return 0;
}

// Percent selection with multiple weapons (lines 1603-1607, 1629-1630)
static int test_percent_selection_multi_weapon(void)
{
   printf("BotFireWeapon percent selection with multiple weapons:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;

   // Find shotgun and mp5 indices
   int sg_idx = -1, mp5_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++) {
      if (weapon_select[i].iId == VALVE_WEAPON_SHOTGUN) sg_idx = i;
      if (weapon_select[i].iId == VALVE_WEAPON_MP5) mp5_idx = i;
   }

   TEST("two weapons in percent list -> linked list append (lines 1603-1607)");
   if (sg_idx >= 0 && mp5_idx >= 0) {
      // Give bot both shotgun and mp5 with ammo
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN) | (1u << VALVE_WEAPON_MP5);
      int ammo1 = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
      if (ammo1 >= 0 && ammo1 < MAX_AMMO_SLOTS) testbot.m_rgAmmo[ammo1] = 50;
      int ammo2 = weapon_defs[VALVE_WEAPON_MP5].iAmmo1;
      if (ammo2 >= 0 && ammo2 < MAX_AMMO_SLOTS) testbot.m_rgAmmo[ammo2] = 50;

      // Set random to high value -> selects second weapon in percent list (line 1629-1630)
      mock_random_long_ret = 9999;
      qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
      ASSERT_INT(res, TRUE);
   }
   PASS();

   TEST("random selects first of two weapons -> loop skips second (line 1629)");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;

   if (sg_idx >= 0 && mp5_idx >= 0) {
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN) | (1u << VALVE_WEAPON_MP5);
      int ammo1 = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
      if (ammo1 >= 0 && ammo1 < MAX_AMMO_SLOTS) testbot.m_rgAmmo[ammo1] = 50;
      int ammo2 = weapon_defs[VALVE_WEAPON_MP5].iAmmo1;
      if (ammo2 >= 0 && ammo2 < MAX_AMMO_SLOTS) testbot.m_rgAmmo[ammo2] = 50;

      // Set random to 0 -> selects first weapon
      mock_random_long_ret = 0;
      qboolean res = BotFireWeapon(Vector(200, 0, 0), testbot, 0);
      ASSERT_INT(res, TRUE);
   }
   PASS();

   return 0;
}

// Reuse of current weapon with weapon_choice and skill checks
static int test_reuse_weapon_conditions(void)
{
   printf("BotFireWeapon reuse of current weapon:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_weaponchange_time = 0;

   // Find shotgun index
   int sg_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++) {
      if (weapon_select[i].iId == VALVE_WEAPON_SHOTGUN) {
         sg_idx = i;
         break;
      }
   }

   TEST("current weapon is not fired when other one is requested");
   ASSERT_TRUE(sg_idx >= 0);
   {
      testbot.current_weapon_index = sg_idx;
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      int ammo1 = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
      if (ammo1 >= 0 && ammo1 < MAX_AMMO_SLOTS) testbot.m_rgAmmo[ammo1] = 50;
      // Bot does not carry the requested MP5
      // Distance 500 = within shotgun primary range (400-1500)
      qboolean res = BotFireWeapon(Vector(500, 0, 0), testbot, VALVE_WEAPON_MP5);
      ASSERT_INT(res, FALSE);
      ASSERT_INT(testbot.current_weapon_index, -1);
      ASSERT_INT(pBotEdict->v.button, 0);
   }
   PASS();

   TEST("reuse path: primary stripped by skill check");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(500, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_weaponchange_time = gpGlobals->time + 5.0; // no other path can fire

   ASSERT_TRUE(sg_idx >= 0);
   {
      testbot.current_weapon_index = sg_idx;
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      int ammo1 = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
      if (ammo1 >= 0 && ammo1 < MAX_AMMO_SLOTS) testbot.m_rgAmmo[ammo1] = 50;
      weapon_select[sg_idx].primary_skill_level = 2;
      weapon_select[sg_idx].secondary_skill_level = 4;
      weapon_select[sg_idx].primary_fire_percent = 100; // used if both attacks are left
      testbot.weapon_skill = 3;
      // Distance 500 is in range of primary (400-1500) and secondary (32-800)
      qboolean res = BotFireWeapon(Vector(500, 0, 0), testbot, 0);
      ASSERT_INT(res, TRUE);
      ASSERT_INT(testbot.current_weapon_index, sg_idx);
      ASSERT_INT(pBotEdict->v.button, IN_ATTACK2);
   }
   PASS();

   TEST("reuse of requested weapon: secondary stripped by skill");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(500, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_weaponchange_time = 0;

   ASSERT_TRUE(sg_idx >= 0);
   {
      testbot.current_weapon_index = sg_idx;
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      int ammo1 = weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1;
      if (ammo1 >= 0 && ammo1 < MAX_AMMO_SLOTS) testbot.m_rgAmmo[ammo1] = 50;
      weapon_select[sg_idx].primary_skill_level = 4;
      weapon_select[sg_idx].secondary_skill_level = 2;
      weapon_select[sg_idx].primary_fire_percent = 0; // used if both attacks are left
      testbot.weapon_skill = 3;
      qboolean res = BotFireWeapon(Vector(500, 0, 0), testbot, VALVE_WEAPON_SHOTGUN);
      ASSERT_INT(res, TRUE);
      ASSERT_INT(testbot.current_weapon_index, sg_idx);
      ASSERT_INT(pBotEdict->v.button, IN_ATTACK);
   }
   PASS();

   return 0;
}

// Skill strip in percent loop
static int test_percent_skill_strip(void)
{
   printf("BotFireWeapon percent loop skill strip:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(500, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;

   int sg_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++) {
      if (weapon_select[i].iId == VALVE_WEAPON_SHOTGUN) {
         sg_idx = i;
         break;
      }
   }

   // Set weapon_defs for shotgun ammo
   weapon_defs[VALVE_WEAPON_SHOTGUN].iId = VALVE_WEAPON_SHOTGUN;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1 = 3; // buckshot slot
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2 = -1;

   // Test 1: Strip primary
   // primary_skill_level=2, secondary_skill_level=4, weapon_skill=3
   TEST("weapon_skill strips primary in percent loop");
   ASSERT_TRUE(sg_idx >= 0);
   {
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      testbot.m_rgAmmo[3] = 50;
      int old_primary = weapon_select[sg_idx].primary_skill_level;
      int old_secondary = weapon_select[sg_idx].secondary_skill_level;
      weapon_select[sg_idx].primary_skill_level = 2;
      weapon_select[sg_idx].secondary_skill_level = 4;
      weapon_select[sg_idx].primary_fire_percent = 100; // used if both attacks are left
      testbot.weapon_skill = 3;
      qboolean res = BotFireWeapon(Vector(500, 0, 0), testbot, 0);
      weapon_select[sg_idx].primary_skill_level = old_primary;
      weapon_select[sg_idx].secondary_skill_level = old_secondary;

      ASSERT_INT(res, TRUE);
      ASSERT_INT(testbot.current_weapon_index, sg_idx);
      ASSERT_INT(pBotEdict->v.button, IN_ATTACK2);
   }
   PASS();

   // Test 2: Strip secondary
   // primary_skill_level=4, secondary_skill_level=2, weapon_skill=3
   TEST("weapon_skill strips secondary in percent loop");
   mock_reset();
   setup_skill_settings();
   pBotEdict = mock_alloc_edict();
   setup_bot_for_test(testbot, pBotEdict);
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   pEnemy = create_enemy_player(Vector(500, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iId = VALVE_WEAPON_SHOTGUN;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1 = 3;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2 = -1;
   ASSERT_TRUE(sg_idx >= 0);
   {
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      testbot.m_rgAmmo[3] = 50;
      int old_primary = weapon_select[sg_idx].primary_skill_level;
      int old_secondary = weapon_select[sg_idx].secondary_skill_level;
      weapon_select[sg_idx].primary_skill_level = 4;
      weapon_select[sg_idx].secondary_skill_level = 2;
      weapon_select[sg_idx].primary_fire_percent = 0; // used if both attacks are left
      testbot.weapon_skill = 3;
      qboolean res = BotFireWeapon(Vector(500, 0, 0), testbot, 0);
      weapon_select[sg_idx].primary_skill_level = old_primary;
      weapon_select[sg_idx].secondary_skill_level = old_secondary;

      ASSERT_INT(res, TRUE);
      ASSERT_INT(testbot.current_weapon_index, sg_idx);
      ASSERT_INT(pBotEdict->v.button, IN_ATTACK);
   }
   PASS();

   return 0;
}

// Min-skill fallback with secondary_skill_level check (line 1696)
static int test_min_skill_secondary_path(void)
{
   printf("BotFireWeapon min-skill secondary_skill_level path (line 1696):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.current_weapon_index = -1;
   testbot.f_weaponchange_time = 0;

   // Give bot MP5 with no primary ammo but secondary ammo.
   // Use hornetgun: secondary_use_primary_ammo=FALSE, no MP5 special check.
   // With no primary ammo -> use_primary=FALSE, with secondary ammo -> use_secondary=TRUE.
   // Line 1695: (FALSE && ...) is FALSE -> evaluates line 1696.
   // Line 1696: (TRUE && secondary_skill_level(3) > min_skill(-1)) -> TRUE
   TEST("min-skill fallback: secondary_skill_level > min_skill (line 1696)");
   {
      // Set up weapon_defs for hornetgun with separate ammo slots
      weapon_defs[VALVE_WEAPON_HORNETGUN].iId = VALVE_WEAPON_HORNETGUN;
      weapon_defs[VALVE_WEAPON_HORNETGUN].iAmmo1 = 2; // primary ammo slot
      weapon_defs[VALVE_WEAPON_HORNETGUN].iAmmo2 = 3; // secondary ammo slot
      pBotEdict->v.weapons = (1u << VALVE_WEAPON_HORNETGUN);
      testbot.m_rgAmmo[2] = 0; // no primary ammo -> use_primary=FALSE
      testbot.m_rgAmmo[3] = 5; // secondary ammo ok -> use_secondary=TRUE
      // Find hornetgun index in weapon_select
      int hg_idx = -1;
      for (int i = 0; weapon_select[i].iId; i++) {
         if (weapon_select[i].iId == VALVE_WEAPON_HORNETGUN) {
            hg_idx = i;
            break;
         }
      }
      if (hg_idx >= 0) {
         int old_percent = weapon_select[hg_idx].use_percent;
         weapon_select[hg_idx].use_percent = 0; // skip percent loop
         testbot.weapon_skill = 0; // can use weapon (skill check passes)
         qboolean res = BotFireWeapon(Vector(500, 0, 0), testbot, 0);
         ASSERT_TRUE(res); // should find weapon via min-skill path
         weapon_select[hg_idx].use_percent = old_percent;
      }
   }
   PASS();

   return 0;
}

// BotShootAtEnemy feet-not-visible -> head aim (line 1789)
static int sniping_weapon_index = -1;
int BotSnipingWeaponIndex(bot_t &) { return sniping_weapon_index; }

static int test_shoot_at_enemy_sniping(void)
{
   printf("BotShootAtEnemy when sniping:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);
   testbot.pBotEnemy = create_enemy_player(Vector(1500, 0, 0));
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;
   weapon_defs[VALVE_WEAPON_CROSSBOW].iAmmo1 = 4;
   give_bot_weapon(testbot, VALVE_WEAPON_CROSSBOW, 5, 50, 0);
   give_bot_weapon(testbot, VALVE_WEAPON_GLOCK, 17, 50, 0);
   pBotEdict->v.weapons = (1u << VALVE_WEAPON_CROSSBOW) | (1u << VALVE_WEAPON_GLOCK);
   testbot.weapon_skill = 1;

   TEST("uses sniper weapon instead of current weapon");
   int glock_index = testbot.current_weapon_index;
   for (int i = 0; weapon_select[i].iId; i++)
      if (weapon_select[i].iId == VALVE_WEAPON_CROSSBOW)
         sniping_weapon_index = i;
   BotShootAtEnemy(testbot);
   ASSERT_INT(testbot.current_weapon_index, sniping_weapon_index);
   ASSERT_TRUE(testbot.current_weapon_index != glock_index);
   ASSERT_TRUE(testbot.pBotEnemy != NULL);
   sniping_weapon_index = -1;
   PASS();

   return 0;
}

static int test_shoot_at_enemy_head_aim(void)
{
   printf("BotShootAtEnemy feet not visible -> head aim:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   // Enemy at (80,0,0) - close enough for FCanShootInHead angle check.
   // cos(12.5deg) ~= 0.9763. At distance=80, height=26:
   // 80/sqrt(80^2+26^2) = 80/84.1 = 0.951 < 0.9763 -> passes.
   edict_t *pEnemy = create_enemy_player(Vector(80, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = gpGlobals->time + 10; // only aims

   // Find RPG weapon index (WEAPON_FIRE_AT_FEET)
   int rpg_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++) {
      if (weapon_select[i].iId == VALVE_WEAPON_RPG) {
         rpg_idx = i;
         break;
      }
   }

   TEST("RPG: only head visible -> aims at head");
   ASSERT_TRUE(rpg_idx >= 0);
   {
      testbot.current_weapon_index = rpg_idx;

      struct FeetAndCenterBlocked {
         static void trace(const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
         {
            (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
            // Head at z=26 -> visible. Center at z=0 and feet at z=-28 -> blocked.
            if (v2[2] > 10.0f) {
               ptr->flFraction = 1.0f; // head visible
            } else {
               ptr->flFraction = 0.3f; // center and feet blocked
            }
            ptr->pHit = NULL;
            ptr->vecEndPos[0] = v2[0];
            ptr->vecEndPos[1] = v2[1];
            ptr->vecEndPos[2] = v2[2];
         }
      };
      mock_trace_line_fn = FeetAndCenterBlocked::trace;
      mock_trace_hull_fn = trace_nohit;

      pBotEdict->v.idealpitch = 99; // head is straight ahead
      BotShootAtEnemy(testbot);
      ASSERT_TRUE(is_aiming_at(testbot, pEnemy->v.origin + pEnemy->v.view_ofs));
   }
   mock_trace_line_fn = trace_nohit;
   PASS();

   return 0;
}

// BotShootAtEnemy not visible during fire -> reaction reset (line 1867)
static int test_shoot_at_enemy_fire_not_visible(void)
{
   printf("BotShootAtEnemy fire time reached but not visible:\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   testbot.pBotEnemy = pEnemy;
   testbot.f_reaction_target_time = 0;
   testbot.f_shoot_time = 0; // <= gpGlobals->time, so enters fire section
   testbot.current_weapon_index = -1; // no fire-at-feet weapon

   TEST("fire time reached, visibility check at line 1846 fails -> reset reaction (line 1867)");
   {
      // First FVisibleEnemy at line 1800 must PASS (otherwise BotRemoveEnemy at 1802)
      // Then FVisibleEnemy at line 1846 must FAIL (to hit line 1867)
      // Both use mock_trace_line_fn. The calls differ in that
      // line 1800 checks v_enemy_aimpos, line 1846 checks same position.
      // We need the FIRST visibility check to pass but the SECOND to fail.
      static int s_vis_call;
      s_vis_call = 0;
      struct FirstVisSecondBlocked {
         static void trace(const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
         {
            (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
            s_vis_call++;
            // FVisibleEnemy calls FVisibleEnemyOffset multiple times per check
            // (head, feet, center). First full check (line 1800) ~3 calls.
            // We need all of those to pass. Then line 1846 check calls must fail.
            if (s_vis_call <= 3) {
               ptr->flFraction = 1.0f;
            } else {
               ptr->flFraction = 0.3f;
            }
            ptr->pHit = NULL;
            ptr->vecEndPos[0] = v2[0];
            ptr->vecEndPos[1] = v2[1];
            ptr->vecEndPos[2] = v2[2];
         }
      };
      mock_trace_line_fn = FirstVisSecondBlocked::trace;
      mock_trace_hull_fn = trace_nohit;

      float old_reaction = testbot.f_reaction_target_time;
      BotShootAtEnemy(testbot);
      // Should have hit line 1867 (BotResetReactionTime)
      // Reaction time should be updated (set to future)
      ASSERT_TRUE(testbot.f_reaction_target_time > old_reaction ||
                  testbot.f_reaction_target_time > gpGlobals->time);
   }
   mock_trace_line_fn = trace_nohit;
   PASS();

   return 0;
}

// BotPointGun with no enemy -> BotAimsAtSomething returns FALSE (line 52)
static int test_bot_point_gun_no_enemy(void)
{
   printf("BotPointGun with no enemy (BotAimsAtSomething line 52):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;

   TEST("no enemy -> slow aim speed path (line 52 return FALSE)");
   testbot.pBotEnemy = NULL;
   testbot.curr_waypoint_index = -1;
   testbot.pBotPickupItem = NULL;
   testbot.current_weapon_index = -1;

   pBotEdict->v.idealpitch = 10.0;
   pBotEdict->v.ideal_yaw = 20.0;
   pBotEdict->v.v_angle = Vector(0, 0, 0);
   pBotEdict->v.pitch_speed = 0;
   pBotEdict->v.yaw_speed = 0;

   BotPointGun(testbot);
   // Should use slow aim speed (0.2 + turn_skill adjustment)
   // Pitch/yaw_speed should be non-zero since there's deviation
   ASSERT_TRUE(pBotEdict->v.pitch_speed != 0.0f || pBotEdict->v.yaw_speed != 0.0f);
   PASS();

   return 0;
}

// ============================================================
// Group 10: Numerical validation
// ============================================================

// Reference implementation: original exp(log(...)) formula
static double aim_decay_explog(double speed, double frame_time)
{
   return exp(log(speed / 2) * frame_time * 20);
}

static int test_bot_point_gun_aim_smoothing(void)
{
   printf("BotPointGun aim smoothing (pow vs exp-log equivalence):\n");
   mock_reset();
   setup_skill_settings();

   edict_t *pBotEdict = mock_alloc_edict();
   bot_t testbot;
   setup_bot_for_test(testbot, pBotEdict);

   mock_trace_line_fn = trace_nohit;

   const float frame_time = 1.0f / 30.0f;

   // Test parameters covering all speed paths
   struct {
      const char *name;
      float init_yaw_speed;
      float init_pitch_speed;
      float idealpitch;
      float ideal_yaw;
      float v_angle_x, v_angle_y;
      int waypoint_idx;
      qboolean combat_lj;
      edict_t *enemy;
   } cases[] = {
      // slow aim path (no enemy, no waypoint)
      {"slow aim, small deviation",
       0.0f, 0.0f, 5.0f, 10.0f, 0.0f, 0.0f, -1, FALSE, NULL},
      {"slow aim, large deviation",
       0.0f, 0.0f, 30.0f, 60.0f, 0.0f, 0.0f, -1, FALSE, NULL},
      {"slow aim, existing speed",
       15.0f, -8.0f, 5.0f, 10.0f, 0.0f, 0.0f, -1, FALSE, NULL},
      // medium aim path (has waypoint)
      {"medium aim, has waypoint",
       0.0f, 0.0f, 10.0f, 20.0f, 0.0f, 0.0f, 5, FALSE, NULL},
      // combat longjump path
      {"combat longjump, fast aim",
       0.0f, 0.0f, 15.0f, 25.0f, 0.0f, 0.0f, -1, TRUE, NULL},
   };
   int ncases = sizeof(cases) / sizeof(cases[0]);

   for (int i = 0; i < ncases; i++)
   {
      TEST(cases[i].name);

      // Compute expected values using old exp(log(...)) formula
      float turn_skill = skill_settings[testbot.bot_skill].turn_skill;
      float ft = frame_time / skill_settings[testbot.bot_skill].turn_slowness;
      float speed;
      if (cases[i].combat_lj)
         speed = 0.7 + (turn_skill - 1) / 10;
      else if (cases[i].waypoint_idx != -1)
         speed = 0.5 + (turn_skill - 1) / 15;
      else
         speed = 0.2 + (turn_skill - 1) / 20;

      double decay = aim_decay_explog(speed, ft);
      float dev_x = cases[i].idealpitch - cases[i].v_angle_x;
      float dev_y = cases[i].ideal_yaw - cases[i].v_angle_y;
      float exp_yaw = (cases[i].init_yaw_speed * decay
                         + speed * dev_y * (1 - decay)) * ft * 20;
      float exp_pitch = (cases[i].init_pitch_speed * decay
                           + speed * dev_x * (1 - decay)) * ft * 20;
      // Apply cross-influence
      if (exp_pitch > 0)
         exp_pitch += exp_yaw / (skill_settings[testbot.bot_skill].updown_turn_ration * (1 + turn_skill));
      else
         exp_pitch -= exp_yaw / (skill_settings[testbot.bot_skill].updown_turn_ration * (1 + turn_skill));
      if (exp_yaw > 0)
         exp_yaw += exp_pitch / (1 + turn_skill);
      else
         exp_yaw -= exp_pitch / (1 + turn_skill);

      // Run through BotPointGun
      testbot.jump_state = cases[i].combat_lj ? JUMP_RUN_UP : JUMP_NONE;
      testbot.jump_link.src = JUMP_DODGE;
      testbot.pBotEnemy = cases[i].enemy;
      testbot.curr_waypoint_index = cases[i].waypoint_idx;
      testbot.pBotPickupItem = NULL;
      testbot.f_frame_time = frame_time;
      pBotEdict->v.yaw_speed = cases[i].init_yaw_speed;
      pBotEdict->v.pitch_speed = cases[i].init_pitch_speed;
      pBotEdict->v.idealpitch = cases[i].idealpitch;
      pBotEdict->v.ideal_yaw = cases[i].ideal_yaw;
      pBotEdict->v.v_angle = Vector(cases[i].v_angle_x, cases[i].v_angle_y, 0);

      BotPointGun(testbot);

      ASSERT_FLOAT_NEAR(pBotEdict->v.yaw_speed, exp_yaw, 1e-5f);
      ASSERT_FLOAT_NEAR(pBotEdict->v.pitch_speed, exp_pitch, 1e-5f);
      PASS();
   }

   return 0;
}

// Turn settings of the default skill levels: turn_skill, turn_slowness, updown_turn_ration
static const float turn_settings[5][3] = {
   {4.0, 1.0, 2.0}, {3.0, 1.25, 2.25}, {2.0, 1.5, 2.5}, {1.25, 1.75, 2.75}, {0.75, 2.0, 3.0}
};

enum { TURN_JUMP, TURN_ENEMY, TURN_ENEMY_HALF, TURN_ENEMY_LAZY, TURN_WAYPOINT, TURN_IDLE, NUM_TURNS };

// Bot that stands still, with what it looks at and default settings of skill level
static void setup_turning_bot(bot_t &pBot, edict_t *pEnemy, int skill, int turn, const Vector &v_start, float slowness)
{
   skill_settings[skill].turn_skill = turn_settings[skill][0];
   skill_settings[skill].turn_slowness = turn_settings[skill][1] * slowness;
   skill_settings[skill].updown_turn_ration = turn_settings[skill][2];

   setup_bot_for_test(pBot, pBot.pEdict);
   pBot.bot_skill = skill;
   give_bot_weapon(pBot, VALVE_WEAPON_GLOCK, 17, 50, 0);
   GetWeaponSelect(VALVE_WEAPON_GLOCK)->aim_speed = (turn == TURN_ENEMY_HALF) ? 0.5f : (turn == TURN_ENEMY_LAZY) ? 0.0f : 1.0f;

   if (turn == TURN_JUMP)
   {
      pBot.jump_state = JUMP_RUN_UP;
      pBot.jump_link.src = JUMP_DODGE;
   }
   else if (turn == TURN_WAYPOINT)
      pBot.curr_waypoint_index = 5;
   else if (turn != TURN_IDLE)
      pBot.pBotEnemy = pEnemy;

   pBot.pEdict->v.pitch_speed = v_start.x;
   pBot.pEdict->v.yaw_speed = v_start.y;
}

// Turns bot at the think rate to target that moves at constant speed (degrees per second)
static void turn_bot(bot_t &pBot, float fps, float time, const Vector &v_target, const Vector &v_target_speed)
{
   entvars_t &v = pBot.pEdict->v;
   const int num_thinks = (int)(time * fps + 0.5f);

   pBot.f_frame_time = 1.0f / fps;
   for (int i = 0; i < num_thinks; i++)
   {
      Vector v_ideal = UTIL_WrapAngles(v_target + v_target_speed * (i / fps));

      v.idealpitch = v_ideal.x;
      v.ideal_yaw = v_ideal.y;
      BotPointGun(pBot);
   }
}

static int test_turn_at_default_think_rate(void)
{
   printf("BotPointGun at default botthinkfps:\n");
   mock_reset();
   setup_skill_settings();
   mock_trace_line_fn = trace_nohit;

   bot_t testbot;
   testbot.pEdict = mock_alloc_edict();
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));

   // pitch and yaw after five thinks when turning to 20, 90, skill settings are tuned for these
   static const float expected[5][NUM_TURNS][2] = {
      {{25.584f, 94.531f}, {25.584f, 94.531f}, {23.557f, 83.970f}, {18.375f, 63.768f}, {24.104f, 86.065f}, {18.375f, 63.768f}},
      {{22.611f, 75.115f}, {22.611f, 75.115f}, {19.704f, 65.871f}, {14.149f, 46.715f}, {20.328f, 67.991f}, {14.149f, 46.715f}},
      {{18.875f, 59.505f}, {18.875f, 59.505f}, {16.194f, 51.227f}, {10.818f, 33.977f}, {16.841f, 53.287f}, {10.818f, 33.977f}},
      {{16.035f, 48.467f}, {16.035f, 48.467f}, {13.557f, 41.061f}, {8.512f, 25.675f}, {14.199f, 43.012f}, {8.512f, 25.675f}},
      {{13.810f, 40.743f}, {13.810f, 40.743f}, {11.561f, 34.159f}, {6.923f, 20.413f}, {12.174f, 35.970f}, {6.923f, 20.413f}},
   };

   TEST("skill levels turn as they are tuned");
   for (int skill = 0; skill < 5; skill++)
      for (int turn = 0; turn < NUM_TURNS; turn++)
      {
         setup_turning_bot(testbot, pEnemy, skill, turn, Vector(0, 0, 0), 1);
         turn_bot(testbot, 30.0f, 5 / 30.0f, Vector(20, 90, 0), Vector(0, 0, 0));
         ASSERT_FLOAT_NEAR(testbot.pEdict->v.v_angle.x, expected[skill][turn][0], 0.002f);
         ASSERT_FLOAT_NEAR(testbot.pEdict->v.v_angle.y, expected[skill][turn][1], 0.002f);
      }
   PASS();

   TEST("turn_slowness has the effect that it is tuned for");
   static const float slowness[][3] = { {0.75f, 25.234f, 105.836f}, {1.50f, 17.688f, 58.039f}, {3.00f, 5.228f, 16.848f}, {6.00f, 1.309f, 4.248f} };
   for (int i = 0; i < 4; i++)
   {
      setup_turning_bot(testbot, pEnemy, 0, TURN_ENEMY, Vector(0, 0, 0), 1);
      skill_settings[0].turn_slowness = slowness[i][0];
      turn_bot(testbot, 30.0f, 5 / 30.0f, Vector(20, 90, 0), Vector(0, 0, 0));
      ASSERT_FLOAT_NEAR(testbot.pEdict->v.v_angle.x, slowness[i][1], 0.002f);
      ASSERT_FLOAT_NEAR(testbot.pEdict->v.v_angle.y, slowness[i][2], 0.002f);
   }
   PASS();

   return 0;
}

static int test_turn_at_each_think_rate(void)
{
   printf("BotPointGun at other botthinkfps:\n");
   mock_reset();
   setup_skill_settings();
   mock_trace_line_fn = trace_nohit;

   bot_t testbot;
   testbot.pEdict = mock_alloc_edict();
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));

   // also next to the default, where number of steps in a think changes
   static const float rates[] = { 10, 15, 20, 29, 31, 50, 60, 100, 200 };
   static const struct {
      const char *name;
      Vector v_target, v_speed;
      Vector v_start;       // movement of the aim at start, degrees in 1/30 s
      float slowness;       // turn_slowness is multiplied with this
      float tolerance;      // part of the turn
   } cases[] = {
      { "large turn takes the same time at each think rate", Vector(20, 90, 0), Vector(0, 0, 0), Vector(0, 0, 0), 1, 0.04f },
      { "turn to right and up is the same at each think rate", Vector(-30, -60, 0), Vector(0, 0, 0), Vector(0, 0, 0), 1, 0.04f },
      { "small turn takes the same time at each think rate", Vector(2, -5, 0), Vector(0, 0, 0), Vector(0, 0, 0), 1, 0.04f },
      { "turn over 180 degrees is the same at each think rate", Vector(-10, 170, 0), Vector(0, 0, 0), Vector(0, 0, 0), 1, 0.04f },
      { "moving target is followed the same at each think rate", Vector(0, 0, 0), Vector(10, 60, 0), Vector(0, 0, 0), 1, 0 },
      { "turn back while turning is the same at each think rate", Vector(-10, -60, 0), Vector(0, 0, 0), Vector(5, 25, 0), 1, 0.11f },
      { "faster turn_slowness is the same at each think rate", Vector(20, 90, 0), Vector(0, 0, 0), Vector(0, 0, 0), 0.75f, 0.05f },
      { "slower turn_slowness is the same at each think rate", Vector(20, 90, 0), Vector(0, 0, 0), Vector(0, 0, 0), 2.5f, 0.02f },
   };

   for (int c = 0; c < (int)(sizeof(cases) / sizeof(cases[0])); c++)
   {
      TEST(cases[c].name);

      for (int skill = 0; skill < 5; skill++)
         for (int turn = 0; turn < NUM_TURNS; turn++)
         {
            Vector v_path[33];   // at the default rate

            v_path[0] = Vector(0, 0, 0);
            for (int i = 1; i < 33; i++)
            {
               setup_turning_bot(testbot, pEnemy, skill, turn, cases[c].v_start, cases[c].slowness);
               turn_bot(testbot, 30.0f, i / 30.0f, cases[c].v_target, cases[c].v_speed);
               v_path[i] = testbot.pEdict->v.v_angle;
            }

            for (int r = 0; r < (int)(sizeof(rates) / sizeof(rates[0])); r++)
               for (int thinks = (int)ceilf(0.2f * rates[r]); thinks <= (int)rates[r]; thinks++)
               {
                  // bot that thinks less often sees later that target has moved
                  const float delay = fmaxf(1.0f / rates[r] - 1.0f / 30.0f, 0.01f);
                  const float tolerance = cases[c].v_target.Length() * cases[c].tolerance + cases[c].v_speed.Length() * delay;
                  const float frames = thinks * 30.0f / rates[r];
                  const int i = (int)frames;
                  const Vector v_expected = v_path[i] + UTIL_WrapAngles(v_path[i + 1] - v_path[i]) * (frames - i);

                  setup_turning_bot(testbot, pEnemy, skill, turn, cases[c].v_start, cases[c].slowness);
                  turn_bot(testbot, rates[r], thinks / rates[r], cases[c].v_target, cases[c].v_speed);
                  ASSERT_FLOAT_NEAR(UTIL_WrapAngles(testbot.pEdict->v.v_angle - v_expected).Length(), 0.0f, tolerance);
               }
         }
      PASS();
   }

   return 0;
}

static int test_turn_with_extreme_settings(void)
{
   printf("BotPointGun with settings that are out of range:\n");
   mock_reset();
   setup_skill_settings();
   mock_trace_line_fn = trace_nohit;

   bot_t testbot;
   testbot.pEdict = mock_alloc_edict();
   edict_t *pEnemy = create_enemy_player(Vector(200, 0, 0));
   entvars_t &v = testbot.pEdict->v;

   // turn_skill 14 and turn_slowness 2/3 keeps all of the speed
   static const float skills[] = { -INFINITY, -100, -1, 0, 0.5, 4, 7, 8, 14, 1000, INFINITY, NAN };
   static const float slownesses[] = { -INFINITY, -1, 0, 1e-30f, 0.01f, 0.3f, 2 / 3.0f, 1, 1000, INFINITY, NAN };
   static const float rations[] = { -1, 0, 0.1f, 1, 1000, NAN };
   static const float rates[] = { 10, 30, 60, 100 };

   TEST("aim stays usable with any turn settings");
   for (float turn_skill : skills)
      for (float turn_slowness : slownesses)
         for (float ration : rations)
            for (float rate : rates)
               for (int turn = 0; turn < NUM_TURNS; turn++)
               {
                  setup_turning_bot(testbot, pEnemy, 0, turn, Vector(0, 0, 0), 1);
                  skill_settings[0].turn_skill = turn_skill;
                  skill_settings[0].turn_slowness = turn_slowness;
                  skill_settings[0].updown_turn_ration = ration;

                  for (int i = 0; i < 20; i++)
                     turn_bot(testbot, rate, 10 / rate, Vector((i % 3) * 40 - 40, i * 130, 0), Vector(0, 0, 0));
                  // the most that filter can keep moving in 1/30 s, with a margin
                  ASSERT_TRUE(fabsf(v.pitch_speed) < 50000.0f && fabsf(v.yaw_speed) < 50000.0f);
                  ASSERT_TRUE(fabsf(v.v_angle.x) <= 180.0f && fabsf(v.v_angle.y) <= 180.0f);
                  ASSERT_TRUE(fabsf(v.angles.x) <= 180.0f && fabsf(v.angles.y) <= 180.0f);
               }
   PASS();

   TEST("bot turns to target after settings are corrected");
   setup_turning_bot(testbot, pEnemy, 0, TURN_ENEMY, Vector(0, 0, 0), 1);
   skill_settings[0].turn_skill = 14.0f;
   skill_settings[0].turn_slowness = 2 / 3.0f;
   turn_bot(testbot, 60.0f, 1.0f, Vector(20, 90, 0), Vector(0, 0, 0));
   skill_settings[0].turn_skill = 4.0f;
   skill_settings[0].turn_slowness = 1.0f;
   turn_bot(testbot, 60.0f, 2.0f, Vector(-10, -45, 0), Vector(0, 0, 0));
   ASSERT_FLOAT_NEAR(v.v_angle.x, -10.0f, 0.1f);
   ASSERT_FLOAT_NEAR(v.v_angle.y, -45.0f, 0.1f);
   PASS();

   return 0;
}

// ============================================================
// Group 11: Weapon choice, deployed satchels and lost enemies
// ============================================================

static int weapon_index(int iId)
{
   for (int i = 0; weapon_select[i].iId; i++)
      if (weapon_select[i].iId == iId)
         return i;

   return -1;
}

// Bot with an enemy in front of it. Each weapon has ammo slots of its own.
static edict_t *setup_weapon_bot(bot_t &pBot, float distance)
{
   mock_reset();
   setup_skill_settings();
   mock_trace_line_fn = trace_nohit;
   mock_trace_hull_fn = trace_nohit;

   edict_t *pEdict = mock_alloc_edict();
   setup_bot_for_test(pBot, pEdict);
   pBot.weapon_skill = 1;
   pBot.pBotEnemy = create_enemy_player(Vector(distance, 0, 0));
   pEdict->v.fov = 1;  // zoom does not need the secondary attack
   last_selected_item[0] = 0;

   for (int i = 0; weapon_select[i].iId; i++)
   {
      weapon_defs[weapon_select[i].iId].iId = weapon_select[i].iId;
      weapon_defs[weapon_select[i].iId].iAmmo1 = -1;
      weapon_defs[weapon_select[i].iId].iAmmo2 = -1;
   }

   return pEdict;
}

static void carry_weapon(bot_t &pBot, int iId, int slot1, int ammo1, int slot2, int ammo2)
{
   pBot.pEdict->v.weapons |= 1u << iId;
   weapon_defs[iId].iAmmo1 = slot1;
   weapon_defs[iId].iAmmo2 = slot2;
   if (slot1 >= 0)
      pBot.m_rgAmmo[slot1] = ammo1;
   if (slot2 >= 0)
      pBot.m_rgAmmo[slot2] = ammo2;
}

static int test_weapon_table_attacks(void)
{
   printf("BotFireWeapon attack of each weapon, skill and ammo:\n");

   bot_t testbot;
   int primary_count = 0, secondary_count = 0, none_count = 0;

   TEST("fired attack has ammo, and skill if weapon is avoided");
   // 3 distances: too close for most, normal, too far for most
   for (int d = 0; d < 3; d++)
   for (int index = 0; weapon_select[index].iId; index++)
   for (int avoid = 0; avoid < 2; avoid++)
   for (int skill = 1; skill <= 5; skill++)
   for (int ammo = 0; ammo < 4; ammo++)
   for (int choice = 0; choice < 2; choice++)
   {
      const float distances[3] = { 30.0f, 400.0f, 6000.0f };
      const Vector v_enemy(distances[d], 0, 0);
      edict_t *pEdict = setup_weapon_bot(testbot, distances[d]);
      bot_weapon_select_t &select = weapon_select[index];

      select.supported_submods = WEAPON_SUBMOD_ALL;
      select.avoid_this_gun = avoid;
      testbot.weapon_skill = skill;
      carry_weapon(testbot, select.iId, 3, (ammo & 1) ? 100 : 0, 4, (ammo & 2) ? 100 : 0);

      // first with a new weapon, then with the current one
      for (int again = 0; again < 2; again++)
      {
         pEdict->v.button = 0;
         testbot.f_primary_charging = testbot.f_secondary_charging = -1;
         testbot.f_satchel_detonate_time = 0;

         const qboolean can_primary = IsValidPrimaryAttack(testbot, select, distances[d], 0, TRUE) &&
                                      (!avoid || BotSkilledEnoughForPrimaryAttack(testbot, select));
         const qboolean can_secondary = IsValidSecondaryAttack(testbot, select, distances[d], 0, TRUE) &&
                                        (!avoid || BotSkilledEnoughForSecondaryAttack(testbot, select));
         const qboolean fired = BotFireWeapon(v_enemy, testbot, choice ? select.iId : 0);
         const int attack = pEdict->v.button & (IN_ATTACK | IN_ATTACK2);
         const qboolean is_waiting = again && testbot.current_weapon_index == index;

         if (fired && !(is_waiting && attack == 0 && (select.type & WEAPON_MELEE)))
            ASSERT_TRUE(attack == IN_ATTACK || attack == IN_ATTACK2);
         if (attack == IN_ATTACK)
            ASSERT_TRUE(can_primary);
         // aim spot is switched on with the secondary attack
         if (attack == IN_ATTACK2 && select.iId != GEARBOX_WEAPON_EAGLE)
            ASSERT_TRUE(can_secondary);
         if (!again)
            ASSERT_INT(fired, can_primary || can_secondary);

         primary_count += attack == IN_ATTACK;
         secondary_count += attack == IN_ATTACK2;
         none_count += attack == 0;
      }
   }
   ASSERT_TRUE(primary_count > 0 && secondary_count > 0 && none_count > 0);
   PASS();

   return 0;
}

static int test_reuse_current_weapon_checks(void)
{
   printf("BotFireWeapon checks of the current weapon:\n");

   bot_t testbot;
   edict_t *pEdict;

   TEST("no choice: current weapon is used again");
   pEdict = setup_weapon_bot(testbot, 500);
   carry_weapon(testbot, VALVE_WEAPON_SHOTGUN, 3, 50, -1, 0);
   carry_weapon(testbot, VALVE_WEAPON_MP5, 4, 50, -1, 0);
   testbot.current_weapon_index = weapon_index(VALVE_WEAPON_SHOTGUN);
   testbot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   ASSERT_INT(BotFireWeapon(Vector(500, 0, 0), testbot, 0), TRUE);
   ASSERT_INT(testbot.current_weapon_index, weapon_index(VALVE_WEAPON_SHOTGUN));
   ASSERT_TRUE(pEdict->v.button & IN_ATTACK2);
   PASS();

   TEST("no choice: weapon that is gone is changed at once");
   pEdict = setup_weapon_bot(testbot, 500);
   carry_weapon(testbot, VALVE_WEAPON_SHOTGUN, 3, 50, -1, 0);
   carry_weapon(testbot, VALVE_WEAPON_MP5, 4, 50, -1, 0);
   pEdict->v.weapons &= ~(1u << VALVE_WEAPON_SHOTGUN);
   testbot.current_weapon_index = weapon_index(VALVE_WEAPON_SHOTGUN);
   testbot.f_weaponchange_time = gpGlobals->time + 10.0f;
   ASSERT_INT(BotFireWeapon(Vector(500, 0, 0), testbot, 0), TRUE);
   ASSERT_INT(testbot.current_weapon_index, weapon_index(VALVE_WEAPON_MP5));
   ASSERT_STR(last_selected_item, "weapon_9mmAR");
   PASS();

   TEST("no choice: weapon of other mod is not used");
   setup_weapon_bot(testbot, 500);
   carry_weapon(testbot, GEARBOX_WEAPON_M249, 3, 50, -1, 0);
   testbot.current_weapon_index = weapon_index(GEARBOX_WEAPON_M249);
   ASSERT_INT(BotFireWeapon(Vector(500, 0, 0), testbot, 0), FALSE);
   ASSERT_INT(testbot.current_weapon_index, -1);
   PASS();

   TEST("no choice: deployed satchel is not thrown again");
   pEdict = setup_weapon_bot(testbot, 500);
   carry_weapon(testbot, VALVE_WEAPON_SATCHEL, 3, 5, -1, 0);
   carry_weapon(testbot, VALVE_WEAPON_MP5, 4, 50, -1, 0);
   testbot.f_satchel_detonate_time = gpGlobals->time + 30.0f;
   testbot.current_weapon_index = weapon_index(VALVE_WEAPON_SATCHEL);
   testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;
   testbot.f_weaponchange_time = gpGlobals->time + 10.0f;
   ASSERT_INT(BotFireWeapon(Vector(500, 0, 0), testbot, 0), TRUE);
   ASSERT_INT(testbot.current_weapon_index, weapon_index(VALVE_WEAPON_MP5));
   PASS();

   TEST("chosen weapon replaces the current one");
   setup_weapon_bot(testbot, 500);
   carry_weapon(testbot, VALVE_WEAPON_SHOTGUN, 3, 50, -1, 0);
   carry_weapon(testbot, VALVE_WEAPON_GLOCK, 4, 50, -1, 0);
   testbot.current_weapon_index = weapon_index(VALVE_WEAPON_SHOTGUN);
   testbot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   testbot.f_weaponchange_time = gpGlobals->time + 10.0f;
   ASSERT_INT(BotFireWeapon(Vector(500, 0, 0), testbot, VALVE_WEAPON_GLOCK), TRUE);
   ASSERT_INT(testbot.current_weapon_index, weapon_index(VALVE_WEAPON_GLOCK));
   ASSERT_STR(last_selected_item, "weapon_9mmhandgun");
   PASS();

   TEST("chosen weapon is missing: current one is not fired");
   pEdict = setup_weapon_bot(testbot, 500);
   carry_weapon(testbot, VALVE_WEAPON_SHOTGUN, 3, 50, -1, 0);
   testbot.current_weapon_index = weapon_index(VALVE_WEAPON_SHOTGUN);
   testbot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   ASSERT_INT(BotFireWeapon(Vector(500, 0, 0), testbot, VALVE_WEAPON_GLOCK), FALSE);
   ASSERT_INT(pEdict->v.button & (IN_ATTACK | IN_ATTACK2), 0);
   PASS();

   return 0;
}

static int test_fallback_weapon_choice(void)
{
   printf("BotFireWeapon fallback:\n");

   bot_t testbot;
   edict_t *pEdict;

   TEST("avoided weapon without usable attack is not fired");
   pEdict = setup_weapon_bot(testbot, 200);
   carry_weapon(testbot, VALVE_WEAPON_HORNETGUN, 3, 100, 4, 0);
   {
      bot_weapon_select_t &select = weapon_select[weapon_index(VALVE_WEAPON_HORNETGUN)];
      select.avoid_this_gun = TRUE;
      select.secondary_use_primary_ammo = FALSE;
      select.primary_skill_level = SKILL2;
      select.secondary_skill_level = SKILL5;
   }
   testbot.weapon_skill = 4;  // enough only for the attack without ammo
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), FALSE);
   ASSERT_INT(pEdict->v.button & (IN_ATTACK | IN_ATTACK2), 0);
   PASS();

   TEST("easiest weapon: attack without ammo does not count");
   pEdict = setup_weapon_bot(testbot, 200);
   testbot.weapon_skill = 6;  // only fallback is possible
   carry_weapon(testbot, VALVE_WEAPON_GAUSS, 3, 0, 4, 100);
   carry_weapon(testbot, VALVE_WEAPON_PYTHON, 5, 100, -1, 0);
   {
      bot_weapon_select_t &select = weapon_select[weapon_index(VALVE_WEAPON_GAUSS)];
      select.secondary_use_primary_ammo = FALSE;
      select.secondary_fire_charge = FALSE;
   }
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
   ASSERT_INT(testbot.current_weapon_index, weapon_index(VALVE_WEAPON_PYTHON));
   ASSERT_TRUE(pEdict->v.button & IN_ATTACK);
   PASS();

   TEST("avoided weapon: the better attack is compared");
   setup_weapon_bot(testbot, 200);
   testbot.weapon_skill = 1;
   carry_weapon(testbot, VALVE_WEAPON_GAUSS, 3, 100, -1, 0);
   carry_weapon(testbot, VALVE_WEAPON_PYTHON, 5, 100, -1, 0);
   weapon_select[weapon_index(VALVE_WEAPON_GAUSS)].avoid_this_gun = TRUE;
   weapon_select[weapon_index(VALVE_WEAPON_PYTHON)].avoid_this_gun = TRUE;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
   ASSERT_INT(testbot.current_weapon_index, weapon_index(VALVE_WEAPON_GAUSS));
   PASS();

   TEST("deployed satchel is not selected");
   pEdict = setup_weapon_bot(testbot, 200);
   carry_weapon(testbot, VALVE_WEAPON_SATCHEL, 3, 5, -1, 0);
   testbot.f_satchel_detonate_time = gpGlobals->time + 30.0f;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), FALSE);
   ASSERT_STR(last_selected_item, "");
   ASSERT_INT(pEdict->v.button & IN_ATTACK, 0);
   PASS();

   TEST("weapon that does not work underwater is not selected");
   pEdict = setup_weapon_bot(testbot, 200);
   carry_weapon(testbot, VALVE_WEAPON_SHOTGUN, 3, 50, -1, 0);
   testbot.b_in_water = TRUE;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), FALSE);
   testbot.b_in_water = FALSE;
   ASSERT_INT(BotFireWeapon(Vector(200, 0, 0), testbot, 0), TRUE);
   PASS();

   return 0;
}

// Satchel and weapon switching of the game, messages reach bot in the next frame
typedef struct
{
   int active;
   int ammo;
   int charge_ready;     // 0 = throws, 1 = detonates, 2 = ignores attack
   float deploy_delay;
   float next_attack;
   float next_primary;
   float next_idle;
   int throws;
   int detonations;
   float throw_time;
} satchel_game_t;

static void setup_satchel_game(satchel_game_t &game, bot_t &pBot, float deploy_delay)
{
   setup_weapon_bot(pBot, 400);
   carry_weapon(pBot, VALVE_WEAPON_SATCHEL, 3, 2, -1, 0);
   carry_weapon(pBot, VALVE_WEAPON_MP5, 4, 50, -1, 0);
   pBot.current_weapon.iId = VALVE_WEAPON_MP5;

   memset(&game, 0, sizeof(game));
   game.active = VALVE_WEAPON_MP5;
   game.ammo = 2;
   game.deploy_delay = deploy_delay;
}

static void run_satchel_game(satchel_game_t &game, bot_t &pBot, float duration, qboolean sees_enemy)
{
   const float frame_time = 0.01f;

   for (int i = 0; i < (int)(duration / frame_time + 0.5f); i++)
   {
      gpGlobals->time += frame_time;
      pBot.pEdict->v.button = 0;
      last_selected_item[0] = 0;
      players[ENTINDEX(pBot.pBotEnemy) - 1].last_time_not_facing_wall = gpGlobals->time;

      BotDetonateSatchel(pBot);
      if (sees_enemy && pBot.f_shoot_time <= gpGlobals->time)
         BotFireWeapon(Vector(400, 0, 0), pBot, 0);

      const bot_weapon_select_t *pSelect = last_selected_item[0] ? &weapon_select[0] : NULL;
      while (pSelect && strcmp(pSelect->weapon_name, last_selected_item) != 0)
         pSelect++;
      if (pSelect && pSelect->iId != game.active)
      {
         game.active = pSelect->iId;
         game.next_attack = game.deploy_delay;
      }

      pBot.m_rgAmmo[3] = game.ammo;
      if (pBot.current_weapon.iId != game.active)
      {
         pBot.current_weapon.iId = game.active;
         pBot.current_weapon_index = weapon_index(game.active);
      }

      if (game.active == VALVE_WEAPON_SATCHEL && (pBot.pEdict->v.button & IN_ATTACK) &&
          game.next_attack <= 0.0f && game.next_primary <= 0.0f)
      {
         if (game.charge_ready == 0)
         {
            game.ammo--;
            game.throws++;
            game.throw_time = gpGlobals->time;
            game.charge_ready = 1;
            game.next_primary = 1.0f;

            edict_t *pSatchel = mock_alloc_edict();
            mock_set_classname(pSatchel, "monster_satchel");
            pSatchel->v.owner = pBot.pEdict;
            pSatchel->v.origin = Vector(300, 0, 0);
         }
         else if (game.charge_ready == 1)
         {
            game.detonations++;
            game.charge_ready = 2;
            game.next_idle = 0.5f;

            edict_t *pSatchel = NULL;
            while ((pSatchel = UTIL_FindEntityByClassname(pSatchel, "monster_satchel")) != NULL)
               pSatchel->v.owner = NULL;
         }
      }
      else if (game.active == VALVE_WEAPON_SATCHEL && !(pBot.pEdict->v.button & IN_ATTACK) &&
               game.next_attack <= 0.0f && game.charge_ready == 2 && game.next_idle <= 0.0f)
         game.charge_ready = 0;

      game.next_attack -= frame_time;
      game.next_primary -= frame_time;
      game.next_idle -= frame_time;
   }
}

static int test_satchel_throw(void)
{
   printf("BotFireWeapon satchel is held until it is thrown:\n");

   bot_t testbot;
   satchel_game_t game;
   const float delays[] = { 0.0f, 0.5f, 1.0f, 1.45f };

   TEST("one throw, then tracking and other weapon");
   for (int i = 0; i < 4; i++)
   {
      setup_satchel_game(game, testbot, delays[i]);
      run_satchel_game(game, testbot, delays[i] + 0.1f, TRUE);
      ASSERT_INT(game.throws, 1);
      ASSERT_INT(game.active, VALVE_WEAPON_MP5);
      ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, game.throw_time + 30.0f, 0.05f);
      ASSERT_FLOAT_NEAR(testbot.f_satchel_throw_time, 0.0f, 0.001f);

      run_satchel_game(game, testbot, 1.8f, TRUE);
      ASSERT_INT(game.throws, 1);
      ASSERT_INT(game.detonations, 0);
      ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   }
   PASS();

   TEST("satchel is detonated and next one is thrown");
   setup_satchel_game(game, testbot, 0.5f);
   testbot.b_satchel_retried = TRUE;
   run_satchel_game(game, testbot, 3.2f, TRUE);
   ASSERT_INT(testbot.b_satchel_retried, FALSE);
   ASSERT_INT(game.throws, 1);
   ASSERT_INT(game.detonations, 1);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   run_satchel_game(game, testbot, 2.0f, TRUE);
   ASSERT_INT(game.detonations, 1);
   ASSERT_INT(game.throws, 2);
   PASS();

   TEST("nothing is tracked before the throw");
   setup_satchel_game(game, testbot, 0.5f);
   run_satchel_game(game, testbot, 0.4f, TRUE);
   ASSERT_INT(game.active, VALVE_WEAPON_SATCHEL);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0f, 0.001f);
   PASS();

   TEST("satchel picked up during the throw");
   game.ammo++;
   run_satchel_game(game, testbot, 0.2f, TRUE);
   ASSERT_INT(game.throws, 1);
   ASSERT_INT(game.ammo, 2);
   ASSERT_TRUE(testbot.f_satchel_detonate_time > 0);
   PASS();

   TEST("enemy is lost before the throw and found later");
   setup_satchel_game(game, testbot, 0.5f);
   run_satchel_game(game, testbot, 0.4f, TRUE);
   run_satchel_game(game, testbot, 2.0f, FALSE);
   ASSERT_INT(game.throws, 0);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_throw_time, 0.0f, 0.001f);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0f, 0.001f);
   run_satchel_game(game, testbot, 0.1f, TRUE);
   ASSERT_INT(game.throws, 1);
   ASSERT_TRUE(testbot.f_satchel_detonate_time > 0);
   PASS();

   TEST("bot gives up when game does not throw");
   setup_satchel_game(game, testbot, 0.5f);
   game.charge_ready = 2;
   game.next_idle = 100.0f;
   run_satchel_game(game, testbot, 1.4f, TRUE);
   ASSERT_TRUE(testbot.pEdict->v.button & IN_ATTACK);
   run_satchel_game(game, testbot, 0.4f, TRUE);
   ASSERT_INT(testbot.pEdict->v.button & IN_ATTACK, 0);
   mock_random_long_ret = 100;  // the other weapon
   run_satchel_game(game, testbot, 0.4f, TRUE);
   ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0f, 0.001f);
   PASS();

   TEST("weapon is lost during the throw");
   setup_satchel_game(game, testbot, 0.5f);
   run_satchel_game(game, testbot, 0.3f, TRUE);
   testbot.pEdict->v.weapons &= ~(1u << VALVE_WEAPON_SATCHEL);
   run_satchel_game(game, testbot, 0.1f, TRUE);
   ASSERT_INT(game.throws, 0);
   ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   PASS();

   return 0;
}

static int test_satchel_detonate_in_hand(void)
{
   printf("BotDetonateSatchel with satchel already in hand:\n");

   bot_t testbot;
   satchel_game_t game;
   const float delays[] = { 0.0f, 0.3f, 1.0f };

   TEST("attack is held until weapon is ready");
   for (int i = 0; i < 3; i++)
   {
      setup_satchel_game(game, testbot, 0.5f);
      game.active = VALVE_WEAPON_SATCHEL;
      game.charge_ready = 1;
      game.next_attack = delays[i];
      testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;

      edict_t *pSatchel = mock_alloc_edict();
      mock_set_classname(pSatchel, "monster_satchel");
      pSatchel->v.owner = testbot.pEdict;
      pSatchel->v.origin = Vector(300, 0, 0);
      testbot.f_satchel_detonate_time = gpGlobals->time + 30.0f;

      run_satchel_game(game, testbot, delays[i] + 0.1f, FALSE);
      ASSERT_INT(game.detonations, 1);
      ASSERT_INT(testbot.b_satchel_detonating, FALSE);
      ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0f, 0.001f);
   }
   PASS();

   TEST("bot was too close for a moment after weapon switch");
   setup_satchel_game(game, testbot, 1.0f);
   run_satchel_game(game, testbot, 1.1f, TRUE);
   ASSERT_INT(game.throws, 1);
   ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   run_satchel_game(game, testbot, 2.1f, FALSE);
   ASSERT_INT(game.active, VALVE_WEAPON_SATCHEL);
   ASSERT_INT(testbot.b_satchel_detonating, TRUE);

   testbot.pEdict->v.origin = Vector(150, 0, 0);
   run_satchel_game(game, testbot, 0.1f, FALSE);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   ASSERT_INT(game.detonations, 0);

   testbot.pEdict->v.origin = Vector(0, 0, 0);
   run_satchel_game(game, testbot, 1.0f, FALSE);
   ASSERT_INT(game.detonations, 1);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   PASS();

   return 0;
}

// Hand grenade of the game in a world of boxes, messages reach bot in the next frame
typedef struct
{
   int active;
   int ammo;
   qboolean is_fast;       // throw speed of newer versions of the game
   qboolean is_broken;     // attack does nothing
   int ignored_selects;    // weapon changes that do nothing
   int other_attacks;      // frames of attack with other weapon
   float next_attack;
   float next_idle;
   float start_throw;
   int throws;
   float throw_time;
   Vector v_explosion;
} handgrenade_game_t;

static edict_t *setup_handgrenade_game(handgrenade_game_t &game, bot_t &pBot, float distance)
{
   setup_weapon_bot(pBot, distance);
   edict_t *pEnemy = pBot.pBotEnemy;

   box_world_reset();
   add_box(-4000, -4000, -100, 4000, 4000, -36);

   carry_weapon(pBot, VALVE_WEAPON_HANDGRENADE, 3, 2, -1, 0);
   carry_weapon(pBot, VALVE_WEAPON_MP5, 4, 50, -1, 0);
   safe_strcopy(weapon_defs[VALVE_WEAPON_MP5].szClassname, sizeof(weapon_defs[0].szClassname), "weapon_9mmAR");
   pBot.current_weapon.iId = VALVE_WEAPON_MP5;
   pBot.b_on_ground = TRUE;

   memset(&game, 0, sizeof(game));
   game.active = VALVE_WEAPON_MP5;
   game.ammo = 2;
   game.is_fast = handgrenade_is_fast = TRUE;

   // enemy goes out of sight
   pBot.f_bot_see_enemy_time = gpGlobals->time;
   pBot.v_bot_see_enemy_origin = pEnemy->v.origin;
   BotRemoveEnemy(pBot, TRUE, "test");
   pBot.f_enemy_hidden_time = gpGlobals->time;
   last_selected_item[0] = 0;

   return pEnemy;
}

// Where grenade stops with small steps and friction of the engine
static Vector fly_handgrenade(Vector v_origin, Vector v_velocity, float time)
{
   const float frame_time = 0.005f;

   for (; time > 0; time -= frame_time)
   {
      TraceResult tr;

      v_velocity.z -= 400.0f * frame_time;
      UTIL_TraceLine(v_origin, v_origin + v_velocity * frame_time, ignore_monsters, NULL, &tr);
      v_origin = tr.vecEndPos;
      if (tr.flFraction >= 1.0f)
         continue;

      v_velocity = v_velocity - tr.vecPlaneNormal * (DotProduct(v_velocity, tr.vecPlaneNormal) * 1.2f);
      if (tr.vecPlaneNormal.z > 0.7f && v_velocity.z < 800.0f * frame_time)
         v_velocity = Vector(v_velocity.x * 0.64f, v_velocity.y * 0.64f, 0);
   }

   return v_origin;
}

static void throw_handgrenade(handgrenade_game_t &game, bot_t &pBot)
{
   const edict_t *pEdict = pBot.pEdict;
   Vector v_angle = pEdict->v.v_angle;

   v_angle.x = -10.0f + v_angle.x * ((v_angle.x < 0) ? 80.0f / 90.0f : 100.0f / 90.0f);
   const float speed = game.is_fast ? fminf((90.0f - v_angle.x) * 6.5f, 1000.0f) : fminf((90.0f - v_angle.x) * 4.0f, 500.0f);
   const float fuse = 3.0f - (gpGlobals->time - game.start_throw);

   edict_t *pGrenade = mock_alloc_edict();
   mock_set_classname(pGrenade, "grenade");
   pGrenade->v.owner = pBot.pEdict;
   pGrenade->v.dmgtime = gpGlobals->time + fuse;
   pGrenade->v.origin = GetGunPosition(pBot.pEdict) + UTIL_AnglesToForward(v_angle) * 16.0f;
   pGrenade->v.velocity = UTIL_AnglesToForward(v_angle) * speed + pEdict->v.velocity;

   game.v_explosion = fly_handgrenade(pGrenade->v.origin, pGrenade->v.velocity, fuse);
   game.ammo--;
   game.throws++;
   game.throw_time = gpGlobals->time;
   game.start_throw = 0;
   game.next_attack = game.next_idle = 0.5f;
}

// Returns how many frames bot was busy with the throw
static int run_handgrenade_game(handgrenade_game_t &game, bot_t &pBot, float duration)
{
   const float frame_time = 0.01f;
   edict_t *pEdict = pBot.pEdict;
   int busy = 0;

   pBot.f_frame_time = frame_time;
   for (int i = 0; i < (int)(duration / frame_time + 0.5f); i++)
   {
      gpGlobals->time += frame_time;
      pEdict->v.button = 0;
      last_selected_item[0] = 0;

      if (BotThrowHandGrenade(pBot))
         busy++;

      if (last_selected_item[0])
      {
         const int id = (strcmp(last_selected_item, "weapon_handgrenade") == 0) ? VALVE_WEAPON_HANDGRENADE : VALVE_WEAPON_MP5;

         // pulled pin would be forgotten, or explode in the hand later
         if (game.start_throw > 0)
         {
            printf("FAIL\n    weapon was changed with pulled pin\n");
            exit(1);
         }
         if (game.ignored_selects > 0)
            game.ignored_selects--;
         else
         {
            if (id != game.active)
               game.next_attack = 0.5f;
            game.active = id;
         }
      }
      if (game.active != VALVE_WEAPON_HANDGRENADE && (pEdict->v.button & IN_ATTACK))
         game.other_attacks++;

      BotAimPre(pBot);
      pBot.m_rgAmmo[3] = game.ammo;
      pBot.current_weapon.iId = game.active;

      if (game.active == VALVE_WEAPON_HANDGRENADE && game.next_attack <= 0.0f && !game.is_broken)
      {
         if (pEdict->v.button & IN_ATTACK)
         {
            if (game.start_throw <= 0 && game.ammo > 0)
            {
               game.start_throw = gpGlobals->time;
               game.next_idle = 0.5f;
            }
         }
         else if (game.start_throw > 0 && game.next_idle <= 0.0f)
            throw_handgrenade(game, pBot);
      }
      BotAimPost(pBot);

      game.next_attack -= frame_time;
      game.next_idle -= frame_time;
   }

   return busy;
}

static int test_handgrenade_throw(void)
{
   printf("BotThrowHandGrenade at enemy that went out of sight:\n");

   bot_t testbot;
   handgrenade_game_t game;
   edict_t *pEnemy;

   TEST("lands near the enemy with both throw speeds of the game");
   for (int is_fast = 0; is_fast < 2; is_fast++)
   for (int distance = 400; distance <= (is_fast ? 900 : 600); distance += 50)
   for (int throws = 0; throws < 2; throws++)
   {
      const qboolean learned = handgrenade_is_fast;

      pEnemy = setup_handgrenade_game(game, testbot, distance);
      game.is_fast = is_fast;
      if (throws == 1)
         handgrenade_is_fast = learned;
      run_handgrenade_game(game, testbot, 2.0f);
      ASSERT_INT(game.throws, 1);
      ASSERT_INT(handgrenade_is_fast, is_fast);
      ASSERT_INT(game.active, VALVE_WEAPON_MP5);
      ASSERT_TRUE(testbot.f_handgrenade_ready_time <= 0);

      // speed is known after the first one
      if (throws == 1)
         ASSERT_TRUE((game.v_explosion - pEnemy->v.origin).Length() < 100.0f);
   }
   PASS();

   TEST("thrown over a low wall");
   pEnemy = setup_handgrenade_game(game, testbot, 500);
   add_box(200, -500, -36, 220, 500, 20);
   game.is_fast = handgrenade_is_fast = FALSE;
   run_handgrenade_game(game, testbot, 2.0f);
   ASSERT_INT(game.throws, 1);
   ASSERT_TRUE((game.v_explosion - pEnemy->v.origin).Length() < 100.0f);
   PASS();

   TEST("not thrown at a wall, too near or too far");
   for (int i = 0; i < 3; i++)
   {
      const float distances[3] = { 500, 300, 1100 };
      setup_handgrenade_game(game, testbot, distances[i]);
      if (i == 0)
         add_box(200, -500, -36, 220, 500, 2000);
      ASSERT_INT(run_handgrenade_game(game, testbot, 2.0f), 0);
      ASSERT_INT(game.throws, 0);
      ASSERT_TRUE(testbot.f_enemy_hidden_time <= 0);
   }
   PASS();

   TEST("near enemy before the pin is pulled stops it");
   for (int is_near = 0; is_near < 2; is_near++)
   {
      pEnemy = setup_handgrenade_game(game, testbot, 600);
      run_handgrenade_game(game, testbot, 0.6f);
      ASSERT_INT(game.active, VALVE_WEAPON_HANDGRENADE);
      testbot.pBotEnemy = pEnemy;
      if (is_near)
         pEnemy->v.origin = Vector(400, 0, 0);
      ASSERT_INT(run_handgrenade_game(game, testbot, 1.0f) == 0, is_near);
      ASSERT_INT(game.throws, !is_near);
      ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   }
   PASS();

   TEST("enemy that comes back later gets the grenade");
   for (int is_near = 0; is_near < 2; is_near++)
   {
      pEnemy = setup_handgrenade_game(game, testbot, 500);
      run_handgrenade_game(game, testbot, 0.9f);
      ASSERT_TRUE(game.start_throw > 0);
      testbot.pBotEnemy = pEnemy;
      pEnemy->v.origin = is_near ? Vector(100, 0, 0) : Vector(400, 150, 0);
      run_handgrenade_game(game, testbot, 1.5f);
      ASSERT_INT(game.throws, 1);
      ASSERT_INT(game.active, VALVE_WEAPON_MP5);
      // near one would take bot with it
      ASSERT_TRUE((game.v_explosion - (is_near ? Vector(500, 0, 0) : pEnemy->v.origin)).Length() < 110.0f);
   }
   PASS();

   TEST("bot turning too slowly throws before the explosion");
   setup_handgrenade_game(game, testbot, 500);
   testbot.pEdict->v.v_angle.y = 180;
   for (int i = 0; i < 5; i++)
      skill_settings[i].turn_slowness = 1000.0f;
   run_handgrenade_game(game, testbot, 3.0f);
   ASSERT_INT(game.throws, 1);
   // not at its feet, although that would be nearest to the target
   ASSERT_TRUE((game.v_explosion - testbot.pEdict->v.origin).Length() > 250.0f);
   PASS();

   TEST("game does not change weapon, or changes it to another");
   for (int i = 0; i < 3; i++)
   {
      setup_handgrenade_game(game, testbot, 500);
      if (i != 1)
         game.ignored_selects = (i == 0) ? 1 : 100;
      run_handgrenade_game(game, testbot, 0.6f);
      if (i == 1)
         game.active = VALVE_WEAPON_MP5;
      run_handgrenade_game(game, testbot, 2.4f);
      ASSERT_INT(game.throws, i < 2);
      ASSERT_INT(game.other_attacks, 0);
      ASSERT_INT(game.active, VALVE_WEAPON_MP5);
      ASSERT_TRUE(testbot.f_handgrenade_ready_time <= 0);
   }
   PASS();

   TEST("target behind walls after the pin was pulled");
   for (int is_room = 0; is_room < 2; is_room++)
   {
      setup_handgrenade_game(game, testbot, 500);
      run_handgrenade_game(game, testbot, 0.9f);
      ASSERT_TRUE(game.start_throw > 0);
      add_box(200, -500, -36, 220, 500, is_room ? 2000 : 60);
      add_box(450, -500, -36, 460, 500, 2000);
      run_handgrenade_game(game, testbot, 1.5f);
      ASSERT_INT(game.throws, 1);
      // as far as possible when it cannot get out of the room
      ASSERT_TRUE((game.v_explosion - testbot.pEdict->v.origin).Length() > (is_room ? 195.0f : 250.0f));
   }
   PASS();

   TEST("bot is teleported before and after the pin was pulled");
   for (int is_pulled = 0; is_pulled < 2; is_pulled++)
   {
      setup_handgrenade_game(game, testbot, 500);
      run_handgrenade_game(game, testbot, is_pulled ? 0.9f : 0.6f);
      ASSERT_INT(game.start_throw > 0, is_pulled);

      const Vector v_new_place(-3000, 2000, 0);
      testbot.pEdict->v.origin = v_new_place;
      testbot.pEdict->v.v_angle.y = testbot.pEdict->v.ideal_yaw = 90;
      // as BotCheckTeleport() does
      testbot.f_handgrenade_give_up_time = gpGlobals->time;
      testbot.v_handgrenade_target = v_new_place + Vector(0, 500, 0);
      run_handgrenade_game(game, testbot, 1.5f);
      ASSERT_INT(game.throws, is_pulled);
      ASSERT_INT(game.active, VALVE_WEAPON_MP5);
      if (is_pulled)
         ASSERT_TRUE((game.v_explosion - (v_new_place + Vector(0, 500, 0))).Length() < 100.0f);
   }
   PASS();

   TEST("speed is learned from the last grenade only");
   setup_handgrenade_game(game, testbot, 500);
   for (int is_old = 0; is_old < 2; is_old++)
   {
      edict_t *pGrenade = mock_alloc_edict();
      mock_set_classname(pGrenade, "grenade");
      pGrenade->v.owner = testbot.pEdict;
      pGrenade->v.dmgtime = gpGlobals->time + (is_old ? 1.4f : 2.5f);
      pGrenade->v.velocity = HandGrenadeVelocity(0, 0, !is_old) * (is_old ? 0.5f : 1.0f);
   }
   BotLearnHandGrenadeSpeed(testbot);
   ASSERT_INT(handgrenade_is_fast, TRUE);
   PASS();

   TEST("nothing is learned from a throw that bot did not make");
   setup_handgrenade_game(game, testbot, 500);
   run_handgrenade_game(game, testbot, 0.6f);
   testbot.f_handgrenade_pitch = 80;
   game.active = VALVE_WEAPON_HANDGRENADE;
   game.start_throw = gpGlobals->time;
   throw_handgrenade(game, testbot);
   run_handgrenade_game(game, testbot, 0.1f);
   ASSERT_TRUE(testbot.f_handgrenade_ready_time <= 0);
   ASSERT_INT(handgrenade_is_fast, TRUE);
   PASS();

   TEST("grenade picked up during the throw");
   setup_handgrenade_game(game, testbot, 500);
   run_handgrenade_game(game, testbot, 0.9f);
   game.ammo++;
   run_handgrenade_game(game, testbot, 1.0f);
   ASSERT_INT(game.throws, 1);
   ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   PASS();

   TEST("bot gives up when game does not throw");
   setup_handgrenade_game(game, testbot, 500);
   game.is_broken = TRUE;
   run_handgrenade_game(game, testbot, 5.0f);
   ASSERT_INT(game.throws, 0);
   ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   ASSERT_TRUE(testbot.f_handgrenade_ready_time <= 0);
   PASS();

   TEST("weapon is lost during the throw");
   setup_handgrenade_game(game, testbot, 500);
   run_handgrenade_game(game, testbot, 0.6f);
   testbot.pEdict->v.weapons &= ~(1u << VALVE_WEAPON_HANDGRENADE);
   ASSERT_INT(run_handgrenade_game(game, testbot, 1.0f), 0);
   ASSERT_INT(game.active, VALVE_WEAPON_MP5);
   PASS();

   return 0;
}

static int test_handgrenade_conditions(void)
{
   printf("BotThrowHandGrenade conditions:\n");

   bot_t testbot;
   handgrenade_game_t game;

   TEST("not started in wrong situation");
   for (int i = 0; i < 18; i++)
   {
      setup_handgrenade_game(game, testbot, 500);
      if (i == 1)
         testbot.pEdict->v.weapons &= ~(1u << VALVE_WEAPON_HANDGRENADE);
      else if (i == 2)
         testbot.m_rgAmmo[3] = game.ammo = 0;
      else if (i == 3)
         testbot.weapon_skill = 5;
      else if (i == 4)
         testbot.b_in_water = TRUE;
      else if (i == 5)
         testbot.jump_state = JUMP_RUN_UP;
      else if (i == 6)
         testbot.f_satchel_throw_time = gpGlobals->time + 1.0f;
      else if (i == 7)
         testbot.pBotEnemy = create_enemy_player(Vector(500, 0, 0));
      else if (i == 8)
         testbot.f_primary_charging = gpGlobals->time + 1.0f;
      else if (i == 9)
         testbot.f_secondary_charging = gpGlobals->time + 1.0f;
      else if (i == 10)
         testbot.f_gauss_hold_time = gpGlobals->time + 1.5f;
      else if (i == 11)
         testbot.camp_type = WPT_GOAL_SNIPE;
      else if (i == 12)
      {
         // satchel was detonated just before
         testbot.current_weapon.iId = game.active = VALVE_WEAPON_SATCHEL;
         testbot.f_shoot_time = gpGlobals->time + 0.7f;
      }
      else if (i == 13)
      {
         testbot.waypoint_goal = testbot.jump_goal = 5;
         testbot.curr_waypoint_index = testbot.jump_launch_waypoint = 3;
      }
      else if (i == 14)
         mock_using_lift = TRUE;
      else if (i == 15)
         mock_using_teleport = TRUE;
      else if (i == 16)
         testbot.b_on_ladder = TRUE;
      else if (i == 17)
         testbot.b_satchel_detonating = TRUE;
      ASSERT_INT(run_handgrenade_game(game, testbot, 1.5f) > 0, i == 0);
      ASSERT_INT(game.throws, i == 0);
      mock_using_lift = mock_using_teleport = FALSE;
   }
   PASS();

   TEST("bot in the air waits for landing, but not long");
   for (int is_long = 0; is_long < 2; is_long++)
   {
      setup_handgrenade_game(game, testbot, 500);
      testbot.b_on_ground = FALSE;
      ASSERT_INT(run_handgrenade_game(game, testbot, is_long ? 1.2f : 0.8f), 0);
      testbot.b_on_ground = TRUE;
      ASSERT_INT(run_handgrenade_game(game, testbot, 1.5f) > 0, !is_long);
      ASSERT_INT(game.throws, !is_long);
   }
   PASS();

   TEST("only enemy behind a wall is hidden");
   for (int i = 0; i < 4; i++)
   {
      setup_handgrenade_game(game, testbot, 500);
      if (i < 2)
         add_box(200, -500, -36, 220, 500, 2000);
      testbot.pBotEnemy = create_enemy_player(Vector(i == 2 ? -500 : 500, 0, 0));
      testbot.f_enemy_hidden_time = testbot.f_reaction_target_time = 0;
      if (i == 0 || i == 2)
         BotFindEnemyMaintainCurrent_TrackVisibility(testbot);
      else if (i == 1)
         BotShootAtEnemy(testbot);
      else
         BotRemoveEnemy(testbot, TRUE, "drop_ahead");
      ASSERT_PTR_NULL(testbot.pBotEnemy);
      ASSERT_INT(testbot.f_enemy_hidden_time > 0, i < 2);
   }
   PASS();

   TEST("breakable is not hidden");
   setup_handgrenade_game(game, testbot, 500);
   add_box(200, -500, -36, 220, 500, 2000);
   testbot.pBotEnemy = create_breakable(Vector(500, 0, 0), 50);
   mock_add_breakable(testbot.pBotEnemy, TRUE);
   testbot.f_enemy_hidden_time = testbot.f_reaction_target_time = 0;
   BotShootAtEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   ASSERT_TRUE(testbot.f_enemy_hidden_time <= 0);
   PASS();

   return 0;
}

static edict_t *setup_satchel_bot(bot_t &pBot, float satchel_distance)
{
   mock_reset();
   setup_skill_settings();
   mock_trace_line_fn = trace_nohit;

   edict_t *pEdict = mock_alloc_edict();
   setup_bot_for_test(pBot, pEdict);
   pEdict->v.weapons = 1u << VALVE_WEAPON_SATCHEL;
   pBot.current_weapon.iId = VALVE_WEAPON_GLOCK;

   edict_t *pSatchel = mock_alloc_edict();
   mock_set_classname(pSatchel, "monster_satchel");
   pSatchel->v.owner = pEdict;
   pSatchel->v.origin = Vector(satchel_distance, 0, 0);

   return pSatchel;
}

static int test_satchel_timeout(void)
{
   printf("BotDetonateSatchel timeout and end of detonating:\n");

   bot_t testbot;
   edict_t *pSatchel;

   TEST("no enemy: nothing before the timeout");
   setup_satchel_bot(testbot, 300);
   testbot.f_satchel_detonate_time = gpGlobals->time + 1.0f;
   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   PASS();

   TEST("no enemy: detonating starts at the timeout");
   gpGlobals->time += 1.0f;
   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   ASSERT_INT(testbot.b_satchel_detonating, TRUE);
   PASS();

   TEST("attack is held until satchel is gone");
   pSatchel = setup_satchel_bot(testbot, 300);
   testbot.f_satchel_detonate_time = gpGlobals->time;
   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;
   for (int i = 0; i < 60; i++)
   {
      gpGlobals->time += 0.01f;
      testbot.pEdict->v.button = 0;
      ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
      ASSERT_TRUE(testbot.pEdict->v.button & IN_ATTACK);
      ASSERT_TRUE(testbot.f_shoot_time > gpGlobals->time);
   }
   pSatchel->v.owner = NULL;  // explodes
   testbot.pEdict->v.button = 0;
   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   ASSERT_INT(testbot.pEdict->v.button & IN_ATTACK, 0);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0f, 0.001f);
   PASS();

   TEST("detonating: missing weapon ends it");
   setup_satchel_bot(testbot, 300);
   testbot.f_satchel_detonate_time = gpGlobals->time;
   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   testbot.pEdict->v.weapons = 0;
   testbot.f_shoot_time = 0;
   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_shoot_time, 0.0f, 0.001f);
   PASS();

   TEST("detonating: bot gives up after two tries");
   setup_satchel_bot(testbot, 5000);
   testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;
   testbot.f_satchel_detonate_time = gpGlobals->time;
   for (int tries = 1; tries <= 2; tries++)
   {
      ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
      gpGlobals->time += 1.0f;
      ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
      gpGlobals->time += 0.9f;
      ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
      gpGlobals->time += 0.2f;
      ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
      ASSERT_INT(testbot.b_satchel_detonating, FALSE);
      ASSERT_INT(testbot.f_satchel_detonate_time > 0, tries < 2);

      // other weapons are used for a while
      if (tries == 1)
         ASSERT_FALSE(BotIsDetonatingSatchel(testbot));
      gpGlobals->time += 2.9f;
      ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
      gpGlobals->time += 0.2f;
   }
   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   PASS();

   TEST("detonating: bot that moves too close does not detonate");
   setup_satchel_bot(testbot, 300);
   testbot.f_satchel_detonate_time = gpGlobals->time;
   ASSERT_INT(BotDetonateSatchel(testbot), TRUE);
   testbot.current_weapon.iId = VALVE_WEAPON_SATCHEL;
   testbot.pEdict->v.origin = Vector(200, 0, 0);
   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   ASSERT_INT(testbot.pEdict->v.button & IN_ATTACK, 0);
   ASSERT_INT(testbot.b_satchel_detonating, FALSE);
   ASSERT_TRUE(testbot.f_satchel_detonate_time > gpGlobals->time);
   PASS();

   TEST("timeout without satchels: state stays cleared");
   pSatchel = setup_satchel_bot(testbot, 300);
   pSatchel->v.owner = NULL;
   testbot.f_satchel_detonate_time = gpGlobals->time - 1.0f;
   ASSERT_INT(BotDetonateSatchel(testbot), FALSE);
   ASSERT_FLOAT_NEAR(testbot.f_satchel_detonate_time, 0.0f, 0.001f);
   PASS();

   return 0;
}

// Pitch of the view that points from gun to the target
static float view_pitch_to(edict_t *pEdict, const Vector &v_target)
{
   const Vector v_dir = v_target - GetGunPosition(pEdict);

   return -atan2(v_dir.z, v_dir.Make2D().Length()) * 180.0 / M_PI;
}

static int test_shoot_tripmine_pitch(void)
{
   printf("BotShootTripmine view:\n");

   bot_t testbot;
   edict_t *pMine = NULL;
   const Vector v_places[] = { Vector(400, 100, 228), Vector(400, -100, -172), Vector(400, 0, 28) };

   TEST("bot looks at mine above, below and at the same level");
   for (int i = 0; i < 3; i++)
   {
      edict_t *pEdict = setup_weapon_bot(testbot, 1000);
      testbot.pBotEnemy = NULL;
      carry_weapon(testbot, VALVE_WEAPON_GLOCK, 3, 50, -1, 0);

      pMine = mock_alloc_edict();
      mock_set_classname(pMine, "monster_tripmine");
      pMine->v.origin = v_places[i];
      testbot.b_shoot_tripmine = TRUE;
      testbot.tripmine_edict = pMine;
      testbot.v_tripmine = v_places[i];
      BotShootTripmine(testbot);
      ASSERT_FLOAT_NEAR(pEdict->v.idealpitch, view_pitch_to(pEdict, v_places[i]), 0.1f);

      Vector v_look = UTIL_AnglesToForward(Vector(pEdict->v.idealpitch, pEdict->v.ideal_yaw, 0));
      Vector v_mine = (v_places[i] - GetGunPosition(pEdict)).Normalize();
      ASSERT_TRUE(DotProduct(v_look, v_mine) > 0.999f);
   }
   PASS();

   return 0;
}

static int test_lose_enemy_after_looking_elsewhere(void)
{
   printf("BotFindEnemy with enemy that was seen long ago:\n");

   bot_t testbot;

   TEST("enemy is out of sight: reaction, pitch and tracking");
   setup_weapon_bot(testbot, -500);  // behind the bot
   testbot.f_bot_see_enemy_time = gpGlobals->time - 1.0f;
   testbot.pEdict->v.idealpitch = 40.0f;
   testbot.f_reaction_target_time = 0;
   testbot.f_next_find_visible_sound_enemy_time = 0;
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   ASSERT_TRUE(testbot.f_reaction_target_time > gpGlobals->time);
   ASSERT_FLOAT_NEAR(testbot.pEdict->v.idealpitch, 0.0f, 0.001f);
   ASSERT_PTR_NULL(testbot.pTrackSoundEdict);
   PASS();

   TEST("enemy seen lately is tracked");
   setup_weapon_bot(testbot, -500);
   edict_t *pEnemy = testbot.pBotEnemy;
   testbot.f_bot_see_enemy_time = gpGlobals->time - 0.3f;
   testbot.pEdict->v.idealpitch = 40.0f;
   BotFindEnemy(testbot);
   ASSERT_PTR_NULL(testbot.pBotEnemy);
   ASSERT_FLOAT_NEAR(testbot.pEdict->v.idealpitch, 0.0f, 0.001f);
   ASSERT_PTR_EQ(testbot.pTrackSoundEdict, pEnemy);
   PASS();

   return 0;
}

static int g_last_trace_hull = -1;

static void trace_remember_hull(const float *v1, const float *v2, int fNoMonsters, int hullNumber,
                                edict_t *pentToSkip, TraceResult *ptr)
{
   g_last_trace_hull = hullNumber;
   trace_nohit(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
}

static int test_prediction_of_ducking_player(void)
{
   printf("GetPredictedPlayerPosition with old data only:\n");

   bot_t testbot;

   TEST("present ducking state selects the hull");
   for (int ducking = 0; ducking < 2; ducking++)
   {
      setup_weapon_bot(testbot, 500);
      edict_t *pEnemy = testbot.pBotEnemy;
      if (ducking)
         pEnemy->v.flags |= FL_DUCKING;
      GatherPlayerData(pEnemy);
      gpGlobals->time += 1.0f;  // no new data from the player
      mock_trace_hull_fn = trace_remember_hull;
      GetPredictedPlayerPosition(testbot, pEnemy);
      ASSERT_INT(g_last_trace_hull, ducking ? head_hull : human_hull);
   }
   PASS();

   TEST("negative latency setting: all data is removed");
   setup_weapon_bot(testbot, 500);
   skill_settings[4].ping_emu_latency = -1.0f;
   GatherPlayerData(testbot.pBotEnemy);
   ASSERT_PTR_NULL(players[ENTINDEX(testbot.pBotEnemy) - 1].position_latest);
   ASSERT_PTR_NULL(players[ENTINDEX(testbot.pBotEnemy) - 1].position_oldest);
   PASS();

   return 0;
}

// ============================================================
// Main
// ============================================================

int main(void)
{
   int rc = 0;

   printf("=== bot_combat.cpp tests ===\n\n");

   // Group 7: Small remaining functions
   rc |= test_get_modified_enemy_distance();
   printf("\n");
   rc |= test_bot_reset_reaction_time();
   printf("\n");

   // Group 1: Position data & prediction
   rc |= test_free_posdata_list();
   printf("\n");
   rc |= test_gather_player_data();
   printf("\n");
   rc |= test_prediction_velocity_variation();
   printf("\n");
   rc |= test_prediction_position_variation();
   printf("\n");
   rc |= test_trace_predicted_movement();
   printf("\n");
   rc |= test_get_predicted_player_position();
   printf("\n");

   // Group 2: Aiming
   rc |= test_bot_aims_at_something();
   printf("\n");
   rc |= test_bot_point_gun();
   printf("\n");
   rc |= test_bot_aim_pre();
   printf("\n");
   rc |= test_bot_aim_post();
   printf("\n");

   // Group 3: Hearing & sound enemy
   rc |= test_hearing_sensitivity();
   printf("\n");
   rc |= test_find_visible_sound_enemy();
   printf("\n");

   // Group 4: Enemy detection
   rc |= test_are_team_mates();
   printf("\n");
   rc |= test_f_can_shoot_in_head();
   printf("\n");
   rc |= test_find_enemy_nearest_to_point();
   printf("\n");
   rc |= test_bot_remove_enemy_tracking();
   printf("\n");
   rc |= test_fpredicted_visible();
   printf("\n");
   rc |= test_bot_find_enemy_expanded();
   printf("\n");

   // Group 5: Weapon firing
   rc |= test_have_room_for_throw();
   printf("\n");
   rc |= test_check_weapon_fire_conditions();
   rc |= test_mp5_grenade_flight();
   printf("\n");
   rc |= test_try_select_weapon();
   printf("\n");
   rc |= test_bot_fire_selected_weapon();
   printf("\n");
   rc |= test_bot_fire_weapon();
   printf("\n");

   // Group 6: BotShootAtEnemy + special weapons
   rc |= test_bot_shoot_at_enemy();
   printf("\n");
   rc |= test_bot_should_detonate_satchel();
   printf("\n");
   rc |= test_bot_detonate_satchel();
   printf("\n");
   rc |= test_bot_shoot_tripmine();
   rc |= test_deploy_tripmine();
   rc |= test_deploy_tripmine_conditions();
   rc |= test_duck_under_own_tripmines();
   rc |= test_team_tripmines();
   printf("\n");

   // Original breakable tests
   rc |= test_mode0_no_breakables_targeted();
   printf("\n");
   rc |= test_mode1_breakable_targeted();
   printf("\n");
   rc |= test_mode1_dead_breakable_not_targeted();
   printf("\n");
   rc |= test_mode1_unbreakable_glass_not_targeted();
   printf("\n");
   rc |= test_mode1_high_health_breakable_skipped();
   printf("\n");
   rc |= test_mode2_breakable_not_blocking();
   printf("\n");
   rc |= test_mode2_breakable_blocking_path();
   printf("\n");
   rc |= test_mode2_breakable_on_ladder();
   rc |= test_shoots_breakable();
   rc |= test_mode2_breakable_behind();
   rc |= test_mode2_dead_breakable_blocking();
   printf("\n");

   // Group 8: RANDOM mock-dependent tests
   rc |= test_bot_find_enemy_jump_on_kill();
   printf("\n");
   rc |= test_bot_find_enemy_sound_enemy_path();
   printf("\n");
   rc |= test_bot_point_gun_negative_pitch();
   printf("\n");
   rc |= test_bot_fire_weapon_percent_selection();
   printf("\n");
   rc |= test_bot_fire_weapon_reuse_with_choice();
   printf("\n");
   rc |= test_bot_fire_weapon_min_skill_both();
   printf("\n");
   rc |= test_bot_fire_weapon_avoid_skill_strip();
   printf("\n");
   rc |= test_bot_fire_weapon_underwater();
   printf("\n");
   rc |= test_bot_fire_selected_weapon_delays();
   printf("\n");
   rc |= test_bot_shoot_at_enemy_feet_player_hit();
   printf("\n");
   rc |= test_bot_shoot_at_enemy_angle_wrap();
   printf("\n");
   rc |= test_bot_shoot_at_enemy_not_visible_reset();
   printf("\n");
   rc |= test_bot_detonate_satchel_switch();
   printf("\n");
   rc |= test_bot_fire_weapon_melee_throttle();
   printf("\n");
   rc |= test_bot_fire_weapon_charging_delays();
   printf("\n");
   rc |= test_bot_remove_enemy_random_track_time();
   printf("\n");
   rc |= test_bot_reset_reaction_time_random();
   printf("\n");
   rc |= test_bot_fire_weapon_better_choice();
   printf("\n");
   rc |= test_try_select_weapon_random();
   printf("\n");
   rc |= test_prediction_random_variation();
   printf("\n");

   // Group 9: Additional coverage tests
   rc |= test_mode1_distance_and_monster_skips();
   printf("\n");
   rc |= test_sound_enemy_detailed();
   printf("\n");
   rc |= test_percent_selection_multi_weapon();
   printf("\n");
   rc |= test_reuse_weapon_conditions();
   printf("\n");
   rc |= test_percent_skill_strip();
   printf("\n");
   rc |= test_min_skill_secondary_path();
   printf("\n");
   rc |= test_shoot_at_enemy_head_aim();
   printf("\n");
   rc |= test_shoot_at_enemy_sniping();
   printf("\n");
   rc |= test_shoot_at_enemy_fire_not_visible();
   printf("\n");
   rc |= test_bot_point_gun_no_enemy();
   printf("\n");

   // Group 10: Numerical validation
   rc |= test_bot_point_gun_aim_smoothing();
   printf("\n");
   rc |= test_turn_at_default_think_rate();
   printf("\n");
   rc |= test_turn_at_each_think_rate();
   printf("\n");
   rc |= test_turn_with_extreme_settings();
   printf("\n");

   // Group 11: Weapon choice, deployed satchels and lost enemies
   rc |= test_weapon_table_attacks();
   printf("\n");
   rc |= test_reuse_current_weapon_checks();
   printf("\n");
   rc |= test_fallback_weapon_choice();
   printf("\n");
   rc |= test_satchel_throw();
   rc |= test_satchel_detonate_in_hand();
   printf("\n");
   rc |= test_satchel_timeout();
   printf("\n");
   rc |= test_handgrenade_throw();
   printf("\n");
   rc |= test_handgrenade_conditions();
   printf("\n");
   rc |= test_shoot_tripmine_pitch();
   printf("\n");
   rc |= test_lose_enemy_after_looking_elsewhere();
   printf("\n");
   rc |= test_prediction_of_ducking_player();

   printf("\n%d/%d tests passed.\n", tests_passed, tests_run);

   if (rc || tests_passed != tests_run) {
      printf("SOME TESTS FAILED!\n");
      return 1;
   }

   printf("All tests passed.\n");
   return 0;
}
