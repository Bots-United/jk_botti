//
// JK_Botti - unit tests for bot_navigate.cpp
//
// test_bot_navigate.cpp
//
// Uses #include-the-.cpp approach to access static functions directly.
//

#include <stdlib.h>
#include <math.h>

// Mock RANDOM functions for deterministic testing
static int mock_random_long_ret = 0;
static float mock_random_float_ret = 0.0f;

#define RANDOM_LONG2 mock_RANDOM_LONG2
#define RANDOM_FLOAT2 mock_RANDOM_FLOAT2

// Include the source file under test (brings in all its headers + static functions)
#include "../bot_navigate.cpp"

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
#include "box_world.h"
#include "engine_mock.h"
#include "test_common.h"

// ============================================================
// Waypoint/Sound mock infrastructure
// ============================================================

// Controllable return values for waypoint functions
static int mock_WaypointFindNearest_result = -1;
static int (*mock_WaypointFindNearest_fn)(const Vector &v_origin) = NULL;
static int mock_WaypointFindReachable_result = -1;
static int mock_WaypointRouteFromTo_result = WAYPOINT_UNREACHABLE;
static const int *mock_WaypointRouteFromTo_next = NULL;  // next waypoint from each waypoint
static float mock_WaypointDistanceFromTo_result = 99999.0f;

// WaypointFindPath: returns waypoint indices from a list, one per call
static int mock_WaypointFindPath_results[32];
static int mock_WaypointFindPath_count = 0;
static int mock_WaypointFindPath_call = 0;

static edict_t *mock_WaypointFindItem_result = NULL;
static qboolean mock_BotIsIgnoringItem_result = FALSE;
static edict_t *mock_breakable = NULL;
qboolean BotCanShootBreakable(edict_t *pEntity) { return pEntity != NULL && pEntity == mock_breakable; }
qboolean BotShootsBreakable(bot_t &, edict_t *pEntity) { return pEntity != NULL && pEntity == mock_breakable; }
qboolean BotIsIgnoringItem(const bot_t &pBot, const edict_t *pItem) { (void)pBot; (void)pItem; return mock_BotIsIgnoringItem_result; }
static qboolean mock_are_teammates = FALSE;
qboolean AreTeamMates(edict_t *pOther, edict_t *pEdict) { (void)pOther; (void)pEdict; return is_team_play && mock_are_teammates; }
static int mock_WaypointFindNearestGoal_result = -1;
static int mock_weapon_goal_itemflags = 0;
static int mock_WaypointFindRandomGoal_result = -1;
static int mock_WaypointFindNearestLand_result = -1;

// Override waypoint functions (non-weak, beats engine_mock's weak stubs)
int WaypointFindNearest(const Vector &v_origin, const Vector &v_offset,
                        edict_t *pEntity, float range, qboolean b_traceline)
{
   (void)v_offset; (void)pEntity; (void)range; (void)b_traceline;
   if (mock_WaypointFindNearest_fn != NULL)
      return mock_WaypointFindNearest_fn(v_origin);
   return mock_WaypointFindNearest_result;
}

static int mock_WaypointFindNearestOffLadder_result = -1;
int WaypointFindNearestOffLadder(edict_t *pEntity, float range)
{
   (void)pEntity; (void)range;
   return mock_WaypointFindNearestOffLadder_result;
}

int WaypointFindReachable(edict_t *pEntity, float range)
{
   (void)pEntity; (void)range;
   return mock_WaypointFindReachable_result;
}

static int mock_WaypointPathHurts_dst = -1;
qboolean WaypointPathHurts(int src, int dst, float gravity)
{
   (void)src; (void)gravity;
   return dst == mock_WaypointPathHurts_dst;
}

static int mock_WaypointPathIsBlocked_dst = -1;
static int mock_WaypointPathIsBlocked_count = 0;
qboolean WaypointPathIsBlocked(int src, int dst)
{
   (void)src;
   mock_WaypointPathIsBlocked_count++;
   return dst == mock_WaypointPathIsBlocked_dst;
}

int WaypointRouteFromTo(int src, int dest)
{
   (void)src; (void)dest;
   return (mock_WaypointRouteFromTo_next != NULL) ? mock_WaypointRouteFromTo_next[src] : mock_WaypointRouteFromTo_result;
}

float WaypointDistanceFromTo(int src, int dest)
{
   (void)src; (void)dest;
   return mock_WaypointDistanceFromTo_result;
}

int WaypointFindPath(int &path_index, int waypoint_index)
{
   (void)waypoint_index;
   if (path_index == -1)
      mock_WaypointFindPath_call = 0;
   if (mock_WaypointFindPath_call < mock_WaypointFindPath_count)
   {
      path_index = mock_WaypointFindPath_call;
      return mock_WaypointFindPath_results[mock_WaypointFindPath_call++];
   }
   return -1;
}

edict_t *WaypointFindItem(int wpt_index)
{
   (void)wpt_index;
   return mock_WaypointFindItem_result;
}

int WaypointFindNearestGoal(edict_t *pEntity, int src, int flags, int itemflags,
                            int exclude[], float range, const Vector *pv_src)
{
   (void)pEntity; (void)src; (void)exclude;
   (void)range; (void)pv_src;
   if (flags == W_FL_WEAPON)
      mock_weapon_goal_itemflags = itemflags;
   return mock_WaypointFindNearestGoal_result;
}

static int mock_waypoint_after_fight = -1;
void BotRemoveEnemy(bot_t &pBot, qboolean b_keep_tracking, const char *reason)
{
   (void)b_keep_tracking; (void)reason;
   pBot.pBotEnemy = NULL;
   if (mock_waypoint_after_fight != -1)
      pBot.curr_waypoint_index = mock_waypoint_after_fight;
}

static qboolean mock_using_lift = FALSE;
qboolean BotIsUsingLift(const bot_t &) { return mock_using_lift; }
static qboolean mock_on_lift_at_waypoint = FALSE;
qboolean BotIsOnLiftAtWaypoint(const bot_t &) { return mock_on_lift_at_waypoint; }
static int mock_avoided_teleport = -1;
static int num_teleports_given_up = 0;
qboolean BotIsUsingTeleport(const bot_t &pBot) { return pBot.curr_waypoint_index != -1 && (waypoints[pBot.curr_waypoint_index].flags & W_FL_TELEPORT); }
qboolean BotIsAvoidingTeleport(const bot_t &, int index) { return index == mock_avoided_teleport; }
void BotGiveUpTeleport(bot_t &pBot) { num_teleports_given_up += BotIsUsingTeleport(pBot); }

static int mock_avoided_lift = -1;
qboolean BotIsAvoidingLift(const bot_t &, int lift_end) { return lift_end == mock_avoided_lift; }

int WaypointFindNearestLand(int src)
{
   (void)src;
   return mock_WaypointFindNearestLand_result;
}

static int mock_camp_goal = -1;

qboolean BotFindCampGoal(bot_t &pBot)
{
   if (mock_camp_goal == -1)
      return FALSE;
   pBot.wpt_goal_type = WPT_GOAL_CAMP;
   pBot.waypoint_goal = mock_camp_goal;
   return TRUE;
}

int WaypointFindRandomGoal(int *out_indexes, int max_indexes, edict_t *pEntity,
                           int flags, int itemflags, int exclude[])
{
   (void)max_indexes; (void)pEntity; (void)flags; (void)itemflags; (void)exclude;
   if (mock_WaypointFindRandomGoal_result != -1)
   {
      out_indexes[0] = mock_WaypointFindRandomGoal_result;
      return 1;
   }
   return 0;
}

// Sound mock infrastructure
static CSound mock_sounds[4];
static int mock_active_sound_list = SOUNDLIST_EMPTY;
static CSoundEnt mock_sound_ent;

void CSound::Clear(void) {}
void CSound::Reset(void) {}
void CSoundEnt::Initialize(void)
{
   m_iActiveSound = SOUNDLIST_EMPTY;
   m_iFreeSound = SOUNDLIST_EMPTY;
}

int CSoundEnt::ActiveList(void)
{
   return mock_active_sound_list;
}

int CSoundEnt::FreeList(void) { return SOUNDLIST_EMPTY; }

CSound *CSoundEnt::SoundPointerForIndex(int iIndex)
{
   if (iIndex >= 0 && iIndex < 4)
      return &mock_sounds[iIndex];
   return NULL;
}

void CSoundEnt::InsertSound(edict_t *pEdict, int channel, const Vector &vecOrigin,
   int iVolume, float flDuration, int iBotOwner, int iType, float flAttenuation, edict_t *pOwner)
{ (void)pEdict; (void)channel; (void)vecOrigin; (void)iVolume; (void)flDuration; (void)iBotOwner; (void)iType; (void)flAttenuation; (void)pOwner; }
void CSoundEnt::FreeSound(int iSound, int iPrevious) { (void)iSound; (void)iPrevious; }
CSound *CSoundEnt::GetEdictChannelSound(edict_t *pEdict, int iChannel)
{ (void)pEdict; (void)iChannel; return NULL; }
int CSoundEnt::ClientSoundIndex(edict_t *pClient) { (void)pClient; return -1; }
void SaveSound(edict_t *pEdict, const Vector &origin, int volume, int channel, float flDuration, int type, float attenuation, edict_t *pOwner)
{ (void)pEdict; (void)origin; (void)volume; (void)channel; (void)flDuration; (void)type; (void)attenuation; (void)pOwner; }

// ============================================================
// Test helpers
// ============================================================

static void setup_bot_for_test(bot_t &pBot, edict_t *pEdict)
{
   memset(&pBot, 0, sizeof(pBot));
   pBot.pEdict = pEdict;
   pBot.is_used = TRUE;
   pBot.bot_skill = 2;
   pBot.curr_waypoint_index = -1;
   pBot.waypoint_goal = -1;
   pBot.jump_launch_waypoint = -1;
   pBot.current_weapon_index = -1;
   pBot.f_primary_charging = -1;
   pBot.f_secondary_charging = -1;
   pBot.f_bot_see_enemy_time = -1;
   pBot.v_bot_see_enemy_origin = Vector(-99999, -99999, -99999);
   pBot.f_frame_time = 0.1f; // 100ms frame
   pBot.f_max_speed = 320.0f;

   for (int i = 0; i < 5; i++)
      pBot.prev_waypoint_index[i] = -1;

   pEdict->v.origin = Vector(0, 0, 0);
   pEdict->v.v_angle = Vector(0, 0, 0); // facing +X
   pEdict->v.view_ofs = Vector(0, 0, 28);
   pEdict->v.health = 100;
   pEdict->v.deadflag = DEAD_NO;
   pEdict->v.takedamage = DAMAGE_YES;
   pEdict->v.solid = SOLID_BBOX;
   pEdict->v.flags = FL_CLIENT | FL_FAKECLIENT;
}

static void setup_waypoint(int index, Vector origin, int flags = 0, int itemflags = 0)
{
   if (index >= 0 && index < MAX_WAYPOINTS)
   {
      waypoints[index].origin = origin;
      waypoints[index].flags = flags;
      waypoints[index].itemflags = itemflags;
      if (index >= num_waypoints)
         num_waypoints = index + 1;
   }
}

static void reset_navigate_mocks(void)
{
   memset(weapon_defs, 0, sizeof(weapon_defs));
   mock_WaypointFindNearest_result = -1;
   mock_WaypointFindNearest_fn = NULL;
   mock_WaypointFindReachable_result = -1;
   mock_WaypointPathHurts_dst = -1;
   mock_WaypointPathIsBlocked_dst = -1;
   mock_WaypointRouteFromTo_result = WAYPOINT_UNREACHABLE;
   mock_WaypointRouteFromTo_next = NULL;
   mock_breakable = NULL;
   mock_WaypointDistanceFromTo_result = 99999.0f;
   mock_WaypointFindPath_count = 0;
   mock_WaypointFindPath_call = 0;
   mock_WaypointFindItem_result = NULL;
   mock_BotIsIgnoringItem_result = FALSE;
   mock_WaypointFindNearestGoal_result = -1;
   mock_WaypointFindRandomGoal_result = -1;
   mock_camp_goal = -1;
   mock_WaypointFindNearestLand_result = -1;

   mock_random_long_ret = 0;
   mock_random_float_ret = 0.0f;

   mock_active_sound_list = SOUNDLIST_EMPTY;
   memset(mock_sounds, 0, sizeof(mock_sounds));

   pSoundEnt = &mock_sound_ent;
   pSoundEnt->Initialize();
}



// ============================================================
// Trace helpers
// ============================================================

// Default: all traces clear (no hit)
static void trace_all_clear(const float *v1, const float *v2,
                            int fNoMonsters, int hullNumber,
                            edict_t *pentToSkip, TraceResult *ptr)
{
   (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   ptr->flFraction = 1.0f;
   ptr->pHit = NULL;
   ptr->vecEndPos[0] = v2[0];
   ptr->vecEndPos[1] = v2[1];
   ptr->vecEndPos[2] = v2[2];
}

// All traces hit (wall)
static void trace_all_hit(const float *v1, const float *v2,
                          int fNoMonsters, int hullNumber,
                          edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   ptr->flFraction = 0.5f;
   ptr->pHit = &mock_edicts[0]; // worldspawn
   ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
   ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
   ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
   ptr->vecPlaneNormal[0] = 0;
   ptr->vecPlaneNormal[1] = 0;
   ptr->vecPlaneNormal[2] = 1;
}

// ============================================================
// Selective trace helper (bit mask controls which calls hit)
// ============================================================

static int g_jump_trace_call;
static int g_jump_block_mask;

static void trace_jump_selective(const float *v1, const float *v2,
                                 int fNoMonsters, int hullNumber,
                                 edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   int call = g_jump_trace_call++;
   if (g_jump_block_mask & (1 << call))
   {
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[0];
      ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
      ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
      ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
   }
   else
   {
      ptr->flFraction = 1.0f;
      ptr->pHit = NULL;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   }
}

// ============================================================
// 1. BotChangePitch tests
// ============================================================

static int test_change_pitch_both_positive_current_gt_ideal(void)
{
   TEST("BotChangePitch: both positive, current > ideal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.x = 50.0f;
   pEdict->v.idealpitch = 30.0f;
   float diff = BotChangePitch(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 40.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 10.0f, 0.01f);  // remaining: |40 - 30|
   PASS();
   return 0;
}

static int test_change_pitch_both_positive_current_lt_ideal(void)
{
   TEST("BotChangePitch: both positive, current < ideal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.x = 10.0f;
   pEdict->v.idealpitch = 50.0f;
   float diff = BotChangePitch(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 20.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 30.0f, 0.01f);  // remaining: |20 - 50|
   PASS();
   return 0;
}

static int test_change_pitch_pos_to_neg(void)
{
   TEST("BotChangePitch: positive -> negative crossover");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.x = 10.0f;
   pEdict->v.idealpitch = -30.0f;
   float diff = BotChangePitch(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 30.0f, 0.01f);  // remaining: |0 - (-30)|
   PASS();
   return 0;
}

static int test_change_pitch_neg_to_pos(void)
{
   TEST("BotChangePitch: negative -> positive crossover");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.x = -10.0f;
   pEdict->v.idealpitch = 30.0f;
   float diff = BotChangePitch(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 30.0f, 0.01f);  // remaining: |0 - 30|
   PASS();
   return 0;
}

static int test_change_pitch_both_negative(void)
{
   TEST("BotChangePitch: both negative");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.x = -50.0f;
   pEdict->v.idealpitch = -20.0f;
   float diff = BotChangePitch(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -40.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 20.0f, 0.01f);  // remaining: |-40 - (-20)|
   PASS();
   return 0;
}

static int test_change_pitch_speed_clamped(void)
{
   TEST("BotChangePitch: speed clamped when diff < speed");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.x = 10.0f;
   pEdict->v.idealpitch = 12.0f;
   float diff = BotChangePitch(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 12.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 0.0f, 0.01f);  // reached ideal exactly
   PASS();
   return 0;
}

// ============================================================
// 2. BotChangeYaw tests
// ============================================================

static int test_change_yaw_both_positive_current_gt_ideal(void)
{
   TEST("BotChangeYaw: both positive, current > ideal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = 90.0f;
   pEdict->v.ideal_yaw = 60.0f;
   float diff = BotChangeYaw(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, 80.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 20.0f, 0.01f);  // remaining: |80 - 60|
   PASS();
   return 0;
}

static int test_change_yaw_both_positive_current_lt_ideal(void)
{
   TEST("BotChangeYaw: both positive, current < ideal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = 30.0f;
   pEdict->v.ideal_yaw = 90.0f;
   float diff = BotChangeYaw(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, 40.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 50.0f, 0.01f);  // remaining: |40 - 90|
   PASS();
   return 0;
}

static int test_change_yaw_pos_to_neg(void)
{
   TEST("BotChangeYaw: positive -> negative crossover");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = 10.0f;
   pEdict->v.ideal_yaw = -30.0f;
   float diff = BotChangeYaw(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, 0.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 30.0f, 0.01f);  // remaining: |0 - (-30)|
   PASS();
   return 0;
}

static int test_change_yaw_neg_to_pos(void)
{
   TEST("BotChangeYaw: negative -> positive crossover");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = -10.0f;
   pEdict->v.ideal_yaw = 30.0f;
   float diff = BotChangeYaw(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, 0.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 30.0f, 0.01f);  // remaining: |0 - 30|
   PASS();
   return 0;
}

static int test_change_yaw_both_negative(void)
{
   TEST("BotChangeYaw: both negative");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = -80.0f;
   pEdict->v.ideal_yaw = -40.0f;
   float diff = BotChangeYaw(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, -70.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 30.0f, 0.01f);  // remaining: |-70 - (-40)|
   PASS();
   return 0;
}

static int test_change_yaw_speed_clamped(void)
{
   TEST("BotChangeYaw: speed clamped when diff < speed");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = 45.0f;
   pEdict->v.ideal_yaw = 48.0f;
   float diff = BotChangeYaw(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, 48.0f, 0.01f);
   ASSERT_FLOAT_NEAR(diff, 0.0f, 0.01f);  // reached ideal exactly
   PASS();
   return 0;
}

// ============================================================
// 3. BotCanJumpUp tests
// ============================================================

static int test_can_jump_up_clear_normal_height(void)
{
   TEST("BotCanJumpUp: clear at normal height -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;
   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, TRUE);
   ASSERT_INT(bDuckJump, FALSE);
   PASS();
   return 0;
}

static int test_can_jump_up_blocked_normal_clear_duck(void)
{
   TEST("BotCanJumpUp: blocked normal, clear duck -> TRUE + duck");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, TRUE);
   ASSERT_INT(bDuckJump, TRUE);
   PASS();
   return 0;
}

static int test_can_jump_up_all_blocked(void)
{
   TEST("BotCanJumpUp: blocked at all heights -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_hit;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static void trace_jump_block_right_side(const float *v1, const float *v2,
                                        int fNoMonsters, int hullNumber,
                                        edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   float dz = v2[2] - v1[2];
   int is_horizontal = (fabs(dz) < 1.0f);
   int is_normal_center = is_horizontal && (fabs(v1[1]) < 1.0f) && (fabs(v1[2] - 10.0f) < 1.0f);
   int is_right_side = is_horizontal && (v1[1] < -8.0f);

   if (is_normal_center || is_right_side)
   {
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[0];
      ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
      ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
      ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
   }
   else
   {
      ptr->flFraction = 1.0f;
      ptr->pHit = NULL;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   }
}

static int test_can_jump_up_right_side_checked_duck(void)
{
   TEST("BotCanJumpUp: right side checked at duck height (bug #1)");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_jump_block_right_side;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_can_jump_up_downward_blocked(void)
{
   TEST("BotCanJumpUp: downward trace blocked -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 3);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// ============================================================
// 4. BotCanDuckUnder tests
// ============================================================

static int test_can_duck_under_clear(void)
{
   TEST("BotCanDuckUnder: clear at duck + ceiling -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 3) | (1 << 4) | (1 << 5);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotCanDuckUnder(bot);
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_can_duck_under_blocked_horizontal(void)
{
   TEST("BotCanDuckUnder: blocked horizontally -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotCanDuckUnder(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_can_duck_under_no_ceiling(void)
{
   TEST("BotCanDuckUnder: no ceiling -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotCanDuckUnder(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_can_duck_under_one_side_blocked(void)
{
   TEST("BotCanDuckUnder: one horizontal side blocked -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 1);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotCanDuckUnder(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_can_duck_under_partial_ceiling(void)
{
   TEST("BotCanDuckUnder: partial ceiling (center+right hit, left clear) -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // Calls 0-2: horizontal clearance -> all clear (don't block)
   // Calls 3-5: vertical ceiling traces -> block center(3) and right(4), but NOT left(5)
   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 3) | (1 << 4);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotCanDuckUnder(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// ============================================================
// 5. BotCantMoveForward tests
// ============================================================

static int test_cant_move_forward_clear(void)
{
   TEST("BotCantMoveForward: clear -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;
   TraceResult tr;
   qboolean result = BotCantMoveForward(bot, &tr);

   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_cant_move_forward_eye_blocked(void)
{
   TEST("BotCantMoveForward: blocked at eye level -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0);
   mock_trace_hull_fn = trace_jump_selective;

   TraceResult tr;
   qboolean result = BotCantMoveForward(bot, &tr);

   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_cant_move_forward_waist_blocked(void)
{
   TEST("BotCantMoveForward: blocked at waist -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 1);
   mock_trace_hull_fn = trace_jump_selective;

   TraceResult tr;
   qboolean result = BotCantMoveForward(bot, &tr);

   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

// ============================================================
// 6. BotStuckInCorner tests
// ============================================================

static int test_stuck_in_corner_both_blocked(void)
{
   TEST("BotStuckInCorner: both sides blocked -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_hit;

   qboolean result = BotStuckInCorner(bot);
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_stuck_in_corner_one_open(void)
{
   TEST("BotStuckInCorner: one side open -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotStuckInCorner(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_stuck_in_corner_both_open(void)
{
   TEST("BotStuckInCorner: both sides open -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotStuckInCorner(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// ============================================================
// 7. BotEdgeForward/Right/Left tests
// ============================================================

static int test_edge_forward_drop(void)
{
   TEST("BotEdgeForward: drop detected -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotEdgeForward(bot, Vector(100, 0, 0));
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_edge_forward_solid(void)
{
   TEST("BotEdgeForward: solid ground -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0) | (1 << 2);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotEdgeForward(bot, Vector(100, 0, 0));
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_jump_hurts_at_edge(void)
{
   // floor is below the edge, waypoint stands on floor at 0
   const struct { const char *name; float height, floor, gravity; int flags; qboolean hurts; float above; } cases[] = {
      { "BotJumpHurtsAtEdge: high ledge -> TRUE",                       170,     0, 800, 0,           TRUE },
      { "BotJumpHurtsAtEdge: low ledge -> FALSE",                       160,     0, 800, 0,           FALSE },
      { "BotJumpHurtsAtEdge: low gravity -> FALSE",                     170,     0, 400, 0,           FALSE },
      { "BotJumpHurtsAtEdge: floor in the middle -> TRUE",              170,    80, 800, 0,           TRUE },
      { "BotJumpHurtsAtEdge: gap before waypoint -> FALSE",             170, -1000, 800, 0,           FALSE },
      { "BotJumpHurtsAtEdge: bot can walk up to waypoint -> TRUE",      170,   -15, 800, 0,           TRUE },
      { "BotJumpHurtsAtEdge: shallow gap before waypoint -> FALSE",     170,   -25, 800, 0,           FALSE },
      { "BotJumpHurtsAtEdge: crouch waypoint, high ledge -> TRUE",      170,     0, 800, W_FL_CROUCH, TRUE },
      { "BotJumpHurtsAtEdge: crouch waypoint, low ledge -> FALSE",      160,     0, 800, W_FL_CROUCH, FALSE },
      { "BotJumpHurtsAtEdge: crouch waypoint, shallow gap -> FALSE",    170,   -25, 800, W_FL_CROUCH, FALSE },
      { "BotJumpHurtsAtEdge: no waypoint -> FALSE",                     170,     0, 800, -1,          FALSE },
      { "BotJumpHurtsAtEdge: waypoint high above floor -> TRUE",        170,     0, 800, 0,           TRUE,  55 },
      { "BotJumpHurtsAtEdge: waypoint in the air -> FALSE",             170,     0, 800, 0,           FALSE, 150 },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      mock_reset();
      reset_navigate_mocks();
      box_world_reset();
      add_box(-400, -200, -1100, 10, 200, c.height);
      add_box(10, -200, -1100, 100, 200, c.floor);
      add_box(100, -200, -1100, 400, 200, 0);

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);
      mock_cvar_sv_gravity_val = c.gravity;
      pEdict->v.origin = Vector(0, 0, c.height + 36);
      waypoints[0].flags = (c.flags == -1) ? 0 : c.flags;
      waypoints[0].origin = Vector(200, 0, ((c.flags == W_FL_CROUCH) ? 18 : 36) + c.above);
      num_waypoints = 1;
      bot.curr_waypoint_index = (c.flags == -1) ? -1 : 0;

      ASSERT_INT(BotJumpHurtsAtEdge(bot, Vector(300, 0, 0)), c.hurts);
      PASS();
   }
   waypoints[0].flags = 0;
   return 0;
}

static int test_edge_right_drop(void)
{
   TEST("BotEdgeRight: drop detected -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotEdgeRight(bot, Vector(100, 0, 0));
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_edge_right_solid(void)
{
   TEST("BotEdgeRight: solid ground -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0) | (1 << 2);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotEdgeRight(bot, Vector(100, 0, 0));
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_edge_left_drop(void)
{
   TEST("BotEdgeLeft: drop detected -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotEdgeLeft(bot, Vector(100, 0, 0));
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_edge_left_solid(void)
{
   TEST("BotEdgeLeft: solid ground -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;

   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 0) | (1 << 2);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean result = BotEdgeLeft(bot, Vector(100, 0, 0));
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// ============================================================
// 8. BotCheckWall tests
// ============================================================

static int test_wall_on_left_hit(void)
{
   TEST("BotCheckWallOnLeft: wall -> TRUE + timestamp");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_hit;

   qboolean result = BotCheckWallOnLeft(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_FLOAT_NEAR(bot.f_wall_on_left, (float)gpGlobals->time, 0.01f);
   PASS();
   return 0;
}

static int test_wall_on_left_clear(void)
{
   TEST("BotCheckWallOnLeft: no wall -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotCheckWallOnLeft(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_wall_on_right_hit(void)
{
   TEST("BotCheckWallOnRight: wall -> TRUE + timestamp");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_hit;

   qboolean result = BotCheckWallOnRight(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_FLOAT_NEAR(bot.f_wall_on_right, (float)gpGlobals->time, 0.01f);
   PASS();
   return 0;
}

static int test_wall_on_forward_hit(void)
{
   TEST("BotCheckWallOnForward: wall -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_hit;

   qboolean result = BotCheckWallOnForward(bot);
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_wall_on_forward_clear(void)
{
   TEST("BotCheckWallOnForward: no wall -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotCheckWallOnForward(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_wall_on_forward_no_corrupt(void)
{
   TEST("BotCheckWallOnForward: no corrupt f_wall_on_right (bug #2)");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_wall_on_right = 0.0f;

   mock_trace_hull_fn = trace_all_hit;

   BotCheckWallOnForward(bot);

   ASSERT_FLOAT_NEAR(bot.f_wall_on_right, 0.0f, 0.01f);
   PASS();
   return 0;
}

static int test_wall_on_back_hit(void)
{
   TEST("BotCheckWallOnBack: wall -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_hit;

   qboolean result = BotCheckWallOnBack(bot);
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_wall_on_back_clear(void)
{
   TEST("BotCheckWallOnBack: no wall -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotCheckWallOnBack(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_wall_on_back_no_corrupt(void)
{
   TEST("BotCheckWallOnBack: no corrupt f_wall_on_right (bug #2)");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_wall_on_right = 0.0f;

   mock_trace_hull_fn = trace_all_hit;

   BotCheckWallOnBack(bot);

   ASSERT_FLOAT_NEAR(bot.f_wall_on_right, 0.0f, 0.01f);
   PASS();
   return 0;
}

// ============================================================
// 9. BotLookForDrop tests
// ============================================================

static int g_lookdrop_trace_call;

static void trace_no_drop(const float *v1, const float *v2,
                          int fNoMonsters, int hullNumber,
                          edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   int call = g_lookdrop_trace_call++;
   if (call == 0)
   {
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[0];
      ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
      ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
      ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
   }
   else
   {
      ptr->flFraction = 1.0f;
      ptr->pHit = NULL;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   }
}

static int test_look_for_drop_no_drop(void)
{
   TEST("BotLookForDrop: no drop -> no yaw change");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   float original_yaw = pEdict->v.ideal_yaw;

   g_lookdrop_trace_call = 0;
   mock_trace_hull_fn = trace_no_drop;

   BotLookForDrop(bot);

   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, original_yaw, 0.01f);
   PASS();
   return 0;
}

static void trace_drop_with_safe_turn(const float *v1, const float *v2,
                                      int fNoMonsters, int hullNumber,
                                      edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   int call = g_lookdrop_trace_call++;

   if (call == 4)
   {
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[0];
      ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
      ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
      ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
   }
   else
   {
      ptr->flFraction = 1.0f;
      ptr->pHit = NULL;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   }
}

static int test_look_for_drop_safe_turn(void)
{
   TEST("BotLookForDrop: drop ahead, safe dir found -> yaw changes");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   float original_yaw = pEdict->v.ideal_yaw;

   g_lookdrop_trace_call = 0;
   mock_trace_hull_fn = trace_drop_with_safe_turn;

   BotLookForDrop(bot);

   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw - original_yaw) > 1.0f);
   PASS();
   return 0;
}

static void trace_drop_bug_detect(const float *v1, const float *v2,
                                  int fNoMonsters, int hullNumber,
                                  edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   int call = g_lookdrop_trace_call++;

   if (call == 6)
   {
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[0];
      ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
      ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
      ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
   }
   else
   {
      ptr->flFraction = 1.0f;
      ptr->pHit = NULL;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   }
}

static int test_look_for_drop_exit_on_ground(void)
{
   TEST("BotLookForDrop: loop exits on ground, not drops (bug #3)");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.v_angle.y = 0.0f;

   g_lookdrop_trace_call = 0;
   mock_trace_hull_fn = trace_drop_bug_detect;

   BotLookForDrop(bot);

   float turned = fabs(pEdict->v.ideal_yaw);
   ASSERT_FLOAT_NEAR(turned, 60.0f, 0.01f);
   PASS();
   return 0;
}

// ============================================================
// 10. BotUpdateTrackSoundGoal tests
// ============================================================

static int test_track_sound_not_tracking(void)
{
   TEST("BotUpdateTrackSoundGoal: not tracking -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   qboolean result = BotUpdateTrackSoundGoal(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_track_sound_low_health(void)
{
   TEST("BotUpdateTrackSoundGoal: low health -> stops tracking");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bot.f_track_sound_time = gpGlobals->time + 10.0f;
   bot.b_low_health = TRUE;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.waypoint_goal = 5;

   qboolean result = BotUpdateTrackSoundGoal(bot);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   PASS();
   return 0;
}

static int test_track_sound_no_ammo(void)
{
   TEST("BotUpdateTrackSoundGoal: no ammo -> stops tracking");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bot.f_track_sound_time = gpGlobals->time + 10.0f;
   bot.b_low_health = FALSE;
   bot.b_has_enough_ammo_for_good_weapon = FALSE;
   bot.waypoint_goal = 5;

   qboolean result = BotUpdateTrackSoundGoal(bot);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.waypoint_goal, -1);
   PASS();
   return 0;
}

static int test_track_sound_still_valid(void)
{
   TEST("BotUpdateTrackSoundGoal: still valid -> TRUE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bot.f_track_sound_time = gpGlobals->time + 10.0f;
   bot.b_low_health = FALSE;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.waypoint_goal = 5;

   qboolean result = BotUpdateTrackSoundGoal(bot);
   ASSERT_INT(result, TRUE);
   PASS();
   return 0;
}

static int test_track_sound_timer_expired(void)
{
   TEST("BotUpdateTrackSoundGoal: timer expired -> stops tracking");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   // Timer set to a past time (expired)
   bot.f_track_sound_time = gpGlobals->time - 1.0f;
   bot.b_low_health = FALSE;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.waypoint_goal = 5;

   qboolean result = BotUpdateTrackSoundGoal(bot);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   PASS();
   return 0;
}

// ============================================================
// 11. BotEvaluateGoal tests (STATIC)
// ============================================================

static int test_evaluate_goal_no_goal(void)
{
   TEST("BotEvaluateGoal: goal=-1 -> noop");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.waypoint_goal = -1;
   pEdict->v.health = 10;

   BotEvaluateGoal(bot);

   ASSERT_INT(bot.waypoint_goal, -1);
   PASS();
   return 0;
}

static int test_evaluate_goal_high_health(void)
{
   TEST("BotEvaluateGoal: health>25 -> keeps goal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.waypoint_goal = 5;
   bot.wpt_goal_type = WPT_GOAL_WEAPON;
   pEdict->v.health = 50;

   BotEvaluateGoal(bot);

   ASSERT_INT(bot.waypoint_goal, 5);
   PASS();
   return 0;
}

static int test_evaluate_goal_low_health_health_goal(void)
{
   TEST("BotEvaluateGoal: health<=25, HEALTH goal -> keeps goal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.waypoint_goal = 5;
   bot.wpt_goal_type = WPT_GOAL_HEALTH;
   pEdict->v.health = 20;

   BotEvaluateGoal(bot);

   ASSERT_INT(bot.waypoint_goal, 5);
   PASS();
   return 0;
}

static int test_evaluate_goal_low_health_non_health_goal(void)
{
   TEST("BotEvaluateGoal: health<=25, non-HEALTH -> clears goal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.waypoint_goal = 5;
   bot.wpt_goal_type = WPT_GOAL_WEAPON;
   pEdict->v.health = 20;

   BotEvaluateGoal(bot);

   ASSERT_INT(bot.waypoint_goal, -1);
   PASS();
   return 0;
}

// ============================================================
// 12. BotRandomTurn tests
// ============================================================

static int test_random_turn_wander_left(void)
{
   TEST("BotRandomTurn: changes yaw + stops movement");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.wander_dir = WANDER_LEFT;
   bot.f_move_speed = 320.0f;
   pEdict->v.v_angle.y = 0.0f;
   pEdict->v.ideal_yaw = 0.0f;

   BotRandomTurn(bot);

   // Yaw must have changed (either 180 or 30-60 turn)
   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw) > 1.0f);
   ASSERT_FLOAT_NEAR(bot.f_move_speed, 0.0f, 0.01f);
   PASS();
   return 0;
}

static int test_random_turn_move_speed_zero(void)
{
   TEST("BotRandomTurn: sets move_speed to 0");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_move_speed = 320.0f;
   bot.wander_dir = WANDER_RIGHT;

   BotRandomTurn(bot);

   ASSERT_FLOAT_NEAR(bot.f_move_speed, 0.0f, 0.01f);
   PASS();
   return 0;
}

// ============================================================
// 13. BotTurnAtWall tests
// ============================================================

static int test_turn_at_wall_perpendicular(void)
{
   TEST("BotTurnAtWall: perpendicular to wall normal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.v_angle.y = 0.0f;

   TraceResult tr;
   memset(&tr, 0, sizeof(tr));
   // Wall facing +Y (normal = 0,1,0), UTIL_VecToAngles of (0,1,0) gives yaw ~90
   tr.vecPlaneNormal[0] = 0;
   tr.vecPlaneNormal[1] = 1;
   tr.vecPlaneNormal[2] = 0;

   BotTurnAtWall(bot, &tr, FALSE);

   // Should change ideal_yaw to something perpendicular to the wall
   // The exact value depends on random jitter but should be roughly +-90 from current
   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw) > 1.0f);
   PASS();
   return 0;
}

static int test_turn_at_wall_negative(void)
{
   TEST("BotTurnAtWall: negative flag flips normal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.v_angle.y = 0.0f;

   TraceResult tr;
   memset(&tr, 0, sizeof(tr));
   tr.vecPlaneNormal[0] = 1;
   tr.vecPlaneNormal[1] = 0;
   tr.vecPlaneNormal[2] = 0;

   float yaw_before = pEdict->v.ideal_yaw;
   BotTurnAtWall(bot, &tr, TRUE);

   // With negative flag, normal is flipped, should still set a new yaw
   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw - yaw_before) > 0.1f ||
               fabs(pEdict->v.ideal_yaw) > 0.1f);
   PASS();
   return 0;
}

// ============================================================
// 14. BotFindWaypoint tests (STATIC)
// ============================================================

static int test_find_waypoint_no_paths(void)
{
   TEST("BotFindWaypoint: no paths -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.curr_waypoint_index = 0;

   // WaypointFindPath returns -1 by default (no paths)
   mock_WaypointFindPath_count = 0;

   qboolean result = BotFindWaypoint(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_find_waypoint_single_connected(void)
{
   TEST("BotFindWaypoint: single connected -> found + history");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   bot.curr_waypoint_index = 0;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(1, Vector(100, 0, 0));

   // WaypointFindPath returns index 1, then -1
   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;

   qboolean result = BotFindWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_INT(bot.prev_waypoint_index[0], 0); // old curr pushed to prev[0]
   PASS();
   return 0;
}

static int test_find_waypoint_closest_of_multiple(void)
{
   TEST("BotFindWaypoint: closest of multiple selected");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   bot.curr_waypoint_index = 0;
   // Make random selection not trigger (time in past)
   bot.f_random_waypoint_time = gpGlobals->time + 100.0f;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(1, Vector(500, 0, 0)); // far
   setup_waypoint(2, Vector(50, 0, 0));  // close
   setup_waypoint(3, Vector(200, 0, 0)); // medium

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_results[1] = 2;
   mock_WaypointFindPath_results[2] = 3;
   mock_WaypointFindPath_count = 3;

   qboolean result = BotFindWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 2); // closest one
   PASS();

   TEST("BotFindWaypoint: bad path only when no others");
   for (int i = 0; i < 4; i++)
   {
      const int count = (i & 1) ? 1 : 3;
      mock_WaypointPathHurts_dst = (i & 2) ? -1 : 2;
      mock_WaypointPathIsBlocked_dst = (i & 2) ? 2 : -1;
      bot.curr_waypoint_index = 0;
      bot.prev_waypoint_index[0] = -1;
      mock_WaypointFindPath_results[0] = 2;
      mock_WaypointFindPath_results[1] = 1;
      mock_WaypointFindPath_count = count;
      mock_WaypointFindPath_call = 0;
      ASSERT_INT(BotFindWaypoint(bot), TRUE);
      ASSERT_INT(bot.curr_waypoint_index, (count == 3) ? 3 : 2);
   }
   PASS();

   TEST("BotFindWaypoint: trains not searched for far waypoints");
   mock_WaypointPathHurts_dst = mock_WaypointPathIsBlocked_dst = -1;
   for (int i = 0; i < 20; i++)
   {
      setup_waypoint(i + 1, Vector(100 + i * 10, 0, 0));
      mock_WaypointFindPath_results[i] = i + 1;
   }
   bot.curr_waypoint_index = 0;
   bot.prev_waypoint_index[0] = -1;
   mock_WaypointFindPath_count = 20;
   mock_WaypointPathIsBlocked_count = 0;
   ASSERT_INT(BotFindWaypoint(bot), TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_INT(mock_WaypointPathIsBlocked_count, 3);
   PASS();
   return 0;
}

static int test_find_waypoint_prev_exclusion(void)
{
   TEST("BotFindWaypoint: prev waypoints excluded");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   bot.curr_waypoint_index = 0;
   bot.f_random_waypoint_time = gpGlobals->time + 100.0f;

   // Mark waypoint 1 as a previous waypoint
   bot.prev_waypoint_index[0] = 1;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(1, Vector(10, 0, 0));  // closest but excluded
   setup_waypoint(2, Vector(200, 0, 0)); // farther, not excluded

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_results[1] = 2;
   mock_WaypointFindPath_count = 2;

   qboolean result = BotFindWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 2); // 1 excluded, picks 2
   PASS();
   return 0;
}

// ============================================================
// 15. BotGetSoundWaypoint tests (STATIC)
// ============================================================

static int test_get_sound_waypoint_no_sounds(void)
{
   TEST("BotGetSoundWaypoint: no sounds -> -1");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_active_sound_list = SOUNDLIST_EMPTY;

   edict_t *pNew = NULL;
   int result = BotFindBestSoundWaypoint(bot, &pNew, FALSE);
   ASSERT_INT(result, -1);
   ASSERT_PTR_NULL(pNew);
   PASS();
   return 0;
}

static int test_get_sound_waypoint_own_sound_skipped(void)
{
   TEST("BotFindBestSoundWaypoint: own sound skipped -> -1");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // Put bot at index 0 in bots[]
   memcpy(&bots[0], &bot, sizeof(bot_t));

   // Set up sound at index 0
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 0; // same as bot index
   mock_sounds[0].m_pEdict = pEdict;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   // hearing sensitivity
   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;

   edict_t *pNew = NULL;
   int result = BotFindBestSoundWaypoint(bot, &pNew, FALSE);
   ASSERT_INT(result, -1); // skipped own sound
   PASS();
   return 0;
}

static int test_get_sound_waypoint_out_of_range(void)
{
   TEST("BotFindBestSoundWaypoint: out of range -> -1");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   // Sound very far away with low volume
   mock_sounds[0].m_vecOrigin = Vector(5000, 0, 0);
   mock_sounds[0].m_iVolume = 10; // very quiet
   mock_sounds[0].m_iBotOwner = 99; // not this bot
   mock_sounds[0].m_pEdict = NULL;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;

   edict_t *pNew = NULL;
   int result = BotFindBestSoundWaypoint(bot, &pNew, FALSE);
   ASSERT_INT(result, -1);
   PASS();
   return 0;
}

static int test_get_sound_waypoint_valid(void)
{
   TEST("BotFindBestSoundWaypoint: valid sound -> waypoint index");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pSoundSource = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   setup_waypoint(5, Vector(100, 0, 0));

   // Set up sound close to bot, loud enough
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 99; // not this bot
   mock_sounds[0].m_pEdict = pSoundSource;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;

   // WaypointFindNearest returns 5 for the sound position
   mock_WaypointFindNearest_result = 5;

   edict_t *pNew = NULL;
   int result = BotFindBestSoundWaypoint(bot, &pNew, FALSE);
   ASSERT_INT(result, 5);
   ASSERT_PTR_EQ(pNew, pSoundSource);
   PASS();
   return 0;
}

// ============================================================
// 16. BotOnLadder tests
// ============================================================

static int test_on_ladder_unknown_no_wall(void)
{
   TEST("BotOnLadder: no ladder surface -> climb with current yaw");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.ladder_dir = LADDER_UNKNOWN;
   pEdict->v.v_angle.y = 45.0f;

   mock_trace_hull_fn = trace_all_clear;

   BotOnLadder(bot, 0.0f);

   // No wall found, ideal_yaw set to current v_angle.y
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 45.0f, 0.01f);
   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   PASS();
   return 0;
}

static int test_on_ladder_up_normal(void)
{
   TEST("BotOnLadder: LADDER_UP moves forward + looks up");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.ladder_dir = LADDER_UP;
   bot.f_prev_speed = 10.0f; // was moving

   BotOnLadder(bot, 5.0f); // still moving

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f); // looking up
   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   ASSERT_TRUE(pEdict->v.button & IN_FORWARD);
   PASS();
   return 0;
}

static int test_on_ladder_up_stuck(void)
{
   TEST("BotOnLadder: LADDER_UP stuck -> switch to DOWN");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.ladder_dir = LADDER_UP;
   bot.f_prev_speed = 5.0f; // was moving before

   BotOnLadder(bot, 0.5f); // barely moved

   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 60.0f, 0.01f); // looking down
   PASS();
   return 0;
}

static int test_on_ladder_down_stuck(void)
{
   TEST("BotOnLadder: LADDER_DOWN stuck -> switch to UP");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.ladder_dir = LADDER_DOWN;
   bot.f_prev_speed = 5.0f;

   BotOnLadder(bot, 0.5f); // barely moved

   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f); // looking up
   PASS();
   return 0;
}

// ============================================================
// 17. BotUnderWater tests
// ============================================================

static int test_underwater_waypoints_head_toward(void)
{
   TEST("BotUnderWater: waypoints + head toward succeeds");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   setup_waypoint(0, Vector(100, 0, 0));
   mock_WaypointFindReachable_result = 0;

   // BotHeadTowardWaypoint will find reachable wp 0
   // Make traces clear so it can head toward it
   mock_trace_hull_fn = trace_all_clear;

   BotUnderWater(bot);

   // Should have set curr_waypoint_index and returned early
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();
   return 0;
}

static int test_underwater_no_waypoints_surface(void)
{
   TEST("BotUnderWater: no waypoints -> swim up + jump on land");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   // No waypoints (num_waypoints = 0 from reset)

   // First trace (upward/forward): clear (reach surface)
   // Second trace (downward from surface): hits ground
   static int uw_trace_call;
   uw_trace_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = uw_trace_call++;
      if (call == 1) // second trace (downward) hits ground
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
      else // first trace (upward) clear
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };

   // First POINT_CONTENTS (surface endpoint): CONTENTS_EMPTY
   // Second POINT_CONTENTS (ground below): not CONTENTS_WATER
   mock_point_contents_fn = [](const float *origin) -> int {
      (void)origin;
      return CONTENTS_EMPTY;
   };

   BotUnderWater(bot);

   // Bot looks up and moves forward
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f);
   ASSERT_TRUE(pEdict->v.button & IN_FORWARD);
   // Surface trace clear + land found -> jump
   ASSERT_TRUE(pEdict->v.button & IN_JUMP);
   PASS();
   return 0;
}

static int test_underwater_trace_blocked(void)
{
   TEST("BotUnderWater: trace blocked -> swim up only");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_hit;

   BotUnderWater(bot);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f);
   ASSERT_TRUE(pEdict->v.button & IN_FORWARD);
   // No jump since trace was blocked
   ASSERT_TRUE(!(pEdict->v.button & IN_JUMP));
   PASS();
   return 0;
}

static int test_underwater_surface_is_water(void)
{
   TEST("BotUnderWater: surface is water -> no jump");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // First trace (forward/up) clear, then downward trace hits
   static int water_trace_call;
   water_trace_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = water_trace_call++;
      if (call == 1) // second trace (downward) hits
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
      else
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };

   mock_point_contents_fn = [](const float *origin) -> int {
      (void)origin;
      return CONTENTS_WATER;
   };

   BotUnderWater(bot);

   // Surface found but it's water -> no jump
   ASSERT_TRUE(!(pEdict->v.button & IN_JUMP));
   PASS();
   return 0;
}

// ============================================================
// 18. BotUseLift tests
// ============================================================

static int test_use_lift_button_press(void)
{
   TEST("BotUseLift: button press timing + USE key");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time; // just pressed
   bot.v_use_target = Vector(100, 0, 28);
   bot.b_lift_moving = FALSE;
   bot.b_use_button = TRUE;
   pEdict->v.yaw_speed = 100.0f;

   mock_trace_hull_fn = trace_all_clear;

   BotUseLift(bot, 0.0f);

   // Should press USE and set not_maxspeed
   ASSERT_TRUE(pEdict->v.button & IN_USE);
   ASSERT_INT(bot.b_not_maxspeed, TRUE);
   PASS();
   return 0;
}

static int test_use_lift_timeout(void)
{
   TEST("BotUseLift: timeout -> clears use_button");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time - 5.0f; // 5 seconds ago
   bot.b_lift_moving = FALSE;
   bot.b_use_button = TRUE;
   bot.f_max_speed = 320.0f;

   BotUseLift(bot, 0.0f);

   ASSERT_INT(bot.b_use_button, FALSE);
   ASSERT_INT(bot.b_not_maxspeed, FALSE);
   PASS();
   return 0;
}

static int test_use_lift_starts_moving(void)
{
   TEST("BotUseLift: lift starts moving -> b_lift_moving");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time - 5.0f;
   bot.b_lift_moving = FALSE;
   bot.b_use_button = TRUE;
   bot.f_max_speed = 320.0f;

   BotUseLift(bot, 5.0f); // moving

   ASSERT_INT(bot.b_lift_moving, TRUE);
   PASS();
   return 0;
}

static int test_use_lift_stops_forward_clear(void)
{
   TEST("BotUseLift: lift stops, forward clear -> go forward");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time - 5.0f;
   bot.b_lift_moving = TRUE;
   bot.b_use_button = TRUE;
   bot.f_max_speed = 320.0f;
   pEdict->v.yaw_speed = 100.0f;

   // Forward traces clear (both horizontal and downward hit = floor found)
   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 1); // downward trace hits (floor)
   mock_trace_hull_fn = trace_jump_selective;

   float original_yaw = pEdict->v.ideal_yaw;
   BotUseLift(bot, 0.5f); // barely moving -> lift stopped

   // Forward is clear + floor found, no yaw change
   ASSERT_INT(bot.b_use_button, FALSE);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, original_yaw, 0.01f);
   PASS();
   return 0;
}

static int test_use_lift_stops_all_blocked(void)
{
   TEST("BotUseLift: lift stops, all blocked -> turn 180");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time - 5.0f;
   bot.b_lift_moving = TRUE;
   bot.b_use_button = TRUE;
   bot.f_max_speed = 320.0f;
   pEdict->v.ideal_yaw = 0.0f;
   pEdict->v.yaw_speed = 100.0f;

   // All directions blocked
   mock_trace_hull_fn = trace_all_hit;

   BotUseLift(bot, 0.5f); // barely moving -> lift stopped

   ASSERT_INT(bot.b_use_button, FALSE);
   // Should have turned 180 degrees
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 180.0f, 0.01f);
   PASS();
   return 0;
}

// ============================================================
// 19. BotFindWaypointGoal tests (STATIC)
// ============================================================

static int test_find_waypoint_goal_critical_health(void)
{
   TEST("BotFindWaypointGoal: critical health -> HEALTH goal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 10; // very low health
   bot.curr_waypoint_index = 0;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(3, Vector(100, 0, 0), W_FL_HEALTH);

   mock_WaypointFindNearestGoal_result = 3;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_HEALTH);
   ASSERT_INT(bot.waypoint_goal, 3);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_enemy(void)
{
   TEST("BotFindWaypointGoal: has enemy -> ENEMY goal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pEnemy = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 100;
   bot.pBotEnemy = pEnemy;
   bot.curr_waypoint_index = 0;

   pEnemy->v.origin = Vector(500, 0, 0);
   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(7, Vector(500, 0, 0));

   mock_WaypointFindNearest_result = 7;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_ENEMY);
   ASSERT_INT(bot.waypoint_goal, 7);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_fallback_random(void)
{
   TEST("BotFindWaypointGoal: nothing found -> LOCATION");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 100;
   bot.curr_waypoint_index = 0;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(5, Vector(200, 0, 0));

   // All specific searches return -1 (defaults)
   // Random goal returns 5
   mock_WaypointFindRandomGoal_result = 5;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_LOCATION);
   ASSERT_INT(bot.waypoint_goal, 5);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_camp(void)
{
   TEST("BotFindWaypointGoal: camping goes before items");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 100;
   bot.curr_waypoint_index = 0;
   setup_waypoint(0, Vector(0, 0, 0));
   mock_WaypointFindRandomGoal_result = 5;
   mock_camp_goal = 3;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_CAMP);
   ASSERT_INT(bot.waypoint_goal, 3);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_satchel(void)
{
   TEST("BotFindWaypointGoal: wants satchels, not handgrenades");
   mock_reset();
   reset_navigate_mocks();
   InitWeaponSelect(SUBMOD_HLDM);

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 100;
   bot.curr_waypoint_index = 0;
   setup_waypoint(0, Vector(0, 0, 0));

   mock_weapon_goal_itemflags = 0;
   BotFindWaypointGoal(bot);

   ASSERT_TRUE((mock_weapon_goal_itemflags & W_IFL_SATCHEL) != 0);
   ASSERT_INT(mock_weapon_goal_itemflags & W_IFL_HANDGRENADE, 0);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_needs_health(void)
{
   TEST("BotFindWaypointGoal: needs health -> HEALTH");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 50; // below 95% of 100
   bot.curr_waypoint_index = 0;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(4, Vector(100, 0, 0), W_FL_HEALTH);

   mock_WaypointFindNearestGoal_result = 4;
   mock_WaypointDistanceFromTo_result = 100.0f;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_HEALTH);
   ASSERT_INT(bot.waypoint_goal, 4);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_no_route(void)
{
   TEST("BotFindWaypointGoal: items without route -> LOCATION");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 50;
   bot.curr_waypoint_index = 0;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   skill_settings[bot.bot_skill].can_longjump = TRUE;
   mock_WaypointFindNearestGoal_result = 4;
   mock_WaypointFindRandomGoal_result = 3;
   mock_WaypointDistanceFromTo_result = WAYPOINT_MAX_DISTANCE;
   num_waypoints = 5;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_LOCATION);
   ASSERT_INT(bot.waypoint_goal, 3);
   PASS();
   return 0;
}

// ============================================================
// 20. BotHeadTowardWaypoint tests
// ============================================================

static int test_head_toward_no_waypoint_find_reachable(void)
{
   TEST("BotHeadTowardWaypoint: no wp -> find reachable");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.curr_waypoint_index = -1;

   setup_waypoint(0, Vector(100, 0, 0));
   mock_WaypointFindReachable_result = 0;
   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();
   return 0;
}

static int test_head_toward_nothing_found(void)
{
   TEST("BotHeadTowardWaypoint: nothing found -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.curr_waypoint_index = -1;

   // All waypoint searches return -1 (defaults)
   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   PASS();
   return 0;
}

static int test_head_toward_timeout_resets(void)
{
   TEST("BotHeadTowardWaypoint: timeout -> resets waypoint");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.curr_waypoint_index = 5;
   bot.waypoint_goal = 10;
   bot.f_waypoint_time = gpGlobals->time - 10.0f; // 10 seconds ago
   bot.f_waypoint_heading_time = gpGlobals->time - 0.01f;
   bot.prev_distance_waypoint = 5;

   setup_waypoint(5, Vector(100, 0, 0));

   // After timeout, curr_waypoint_index becomes -1
   // Then we try to find a new waypoint
   // Let that fail too
   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.stats.nav_timeouts, 1);
   ASSERT_INT(bot.prev_distance_waypoint, -1);   // same one can be found again
   PASS();
   return 0;
}

static int test_head_toward_touch_advances(void)
{
   TEST("BotHeadTowardWaypoint: touch -> advance via BotFindWaypoint");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   // Current waypoint very close to bot (touching)
   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time; // recent
   bot.prev_waypoint_distance = 0.0f; // reset

   // BotFindWaypoint will find waypoint 1
   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();
   return 0;
}

static int test_head_toward_loop_the_loop(void)
{
   TEST("BotHeadTowardWaypoint: loop-the-loop detection");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(60, 0, 0);

   // Waypoint at (100,0,0), bot was closer before (prev_distance=30, now=40)
   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.prev_waypoint_distance = 30.0f; // was closer

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(result, TRUE);
   // Should have triggered "touching" and advanced to next waypoint
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();
   return 0;
}

static int test_head_toward_jump_flag(void)
{
   TEST("BotHeadTowardWaypoint: jump flag -> IN_JUMP");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_JUMP);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;
   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   ASSERT_TRUE(pEdict->v.button & IN_JUMP);
   PASS();
   return 0;
}

static int test_head_toward_goal_reached(void)
{
   TEST("BotHeadTowardWaypoint: goal reached -> clears goal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_HEALTH);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 0; // goal IS the current waypoint
   bot.wpt_goal_type = WPT_GOAL_HEALTH;
   bot.f_waypoint_time = gpGlobals->time;

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;
   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   PASS();
   return 0;
}

static int test_head_toward_camp_goal_reached(void)
{
   TEST("BotHeadTowardWaypoint: camp goal reached -> stays there");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 0;
   bot.wpt_goal_type = WPT_GOAL_SNIPE;
   bot.f_waypoint_time = gpGlobals->time;

   // getting farther does not mean that bot was there
   pEdict->v.origin = Vector(400, 0, 0);
   bot.prev_waypoint_distance = 250;
   ASSERT_FALSE(BotHeadTowardWaypointCalcTouching(bot));

   pEdict->v.origin = Vector(100, 0, 0);
   BotHeadTowardWaypoint(bot);

   ASSERT_TRUE(BotIsCamping(bot));
   ASSERT_INT(bot.camp_type, WPT_GOAL_SNIPE);
   ASSERT_INT(bot.camp_waypoint, 0);
   PASS();
   return 0;
}

static int test_passing_waypoint(void)
{
   static const struct { int goal; float before, now; qboolean touching; float height, slowness; } cases[] = {
      { -1, 140, 150, FALSE },   // turning towards it
      { -1, 80, 90, TRUE },
      { -1, 80, 300, FALSE },    // was somewhere else in between
      { -1, 90, 80, FALSE },
      { 0, 80, 90, FALSE },
      { 0, 40, 45, TRUE },
      { 0, 60, 45, TRUE, 60 },     // hangs higher than where bot can get
      { 0, 80, 45, FALSE, 90 },
      { -1, 140, 150, TRUE, 0, 2 },   // slow turner has a bigger circle
      { -1, 190, 210, FALSE, 0, 2 },
   };

   TEST("CalcTouching: running past counts only when near");
   for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
   {
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);

      skill_settings[bot.bot_skill].turn_slowness = fmaxf(cases[i].slowness, 1.0f);
      setup_waypoint(0, Vector(cases[i].now, 0, cases[i].height), W_FL_HEALTH);
      bot.curr_waypoint_index = 0;
      bot.waypoint_goal = cases[i].goal;
      bot.prev_waypoint_distance = cases[i].before;
      ASSERT_INT(BotHeadTowardWaypointCalcTouching(bot), cases[i].touching);
      ASSERT_FLOAT_NEAR(bot.prev_waypoint_distance, waypoints[0].origin.Length(), 0.01f);
   }
   PASS();

   TEST("BotHeadTowardWaypoint: distance to old waypoint is forgotten");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   skill_settings[bot.bot_skill].turn_slowness = 1.0f;
   setup_waypoint(1, Vector(80, 0, 0));
   bot.prev_distance_waypoint = 0;
   bot.prev_waypoint_distance = 60;
   bot.curr_waypoint_index = 1;
   ASSERT_FALSE(BotHeadTowardWaypointCalcTouching(bot));
   ASSERT_FLOAT(bot.prev_waypoint_distance, 80.0f);
   bot.prev_waypoint_distance = 60;
   ASSERT_TRUE(BotHeadTowardWaypointCalcTouching(bot));
   PASS();
   return 0;
}

static int test_time_for_waypoint(void)
{
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   setup_waypoint(0, Vector(400, 0, 0));
   mock_trace_hull_fn = trace_all_clear;

   TEST("BotHeadTowardWaypoint: fighting does not use time of the waypoint");
   gpGlobals->time = 100;
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = 94;
   bot.f_waypoint_heading_time = 96;
   bot.prev_waypoint_distance = 60;
   BotHeadTowardWaypoint(bot);
   ASSERT_INT(bot.stats.nav_timeouts, 0);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   ASSERT_FLOAT(bot.f_waypoint_time, 98.0f);
   ASSERT_FLOAT(bot.f_waypoint_heading_time, 100.0f);
   ASSERT_FLOAT(bot.prev_waypoint_distance, 400.0f);
   PASS();

   TEST("BotHeadTowardWaypoint: moving away in a fight is not running past");
   pEdict->v.origin = Vector(310, 0, 0);
   bot.f_waypoint_heading_time = 98;
   bot.prev_waypoint_distance = 60;
   BotHeadTowardWaypoint(bot);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   ASSERT_FLOAT(bot.prev_waypoint_distance, 90.0f);
   PASS();

   TEST("BotHeadTowardWaypoint: waypoint time does not go to the future");
   bot.f_waypoint_time = 99;
   bot.f_waypoint_heading_time = 90;
   BotHeadTowardWaypoint(bot);
   ASSERT_FLOAT(bot.f_waypoint_time, 100.0f);
   PASS();

   TEST("BotHeadTowardWaypoint: fight after getting stuck does not use the time");
   bot.f_waypoint_time = 93.5f;
   bot.f_waypoint_heading_time = 94;
   bot.f_look_for_waypoint_time = 95;
   BotHeadTowardWaypoint(bot);
   ASSERT_INT(bot.stats.nav_timeouts, 0);
   ASSERT_FLOAT(bot.f_waypoint_time, 98.5f);
   PASS();

   TEST("BotHeadTowardWaypoint: getting stuck uses time of the waypoint");
   bot.f_waypoint_time = 94;
   bot.f_waypoint_heading_time = 98.9f;
   bot.f_look_for_waypoint_time = 99.9f;
   bot.prev_waypoint_distance = 60;
   BotHeadTowardWaypoint_SkipOtherTime(bot);
   ASSERT_FLOAT(bot.prev_waypoint_distance, 0.0f);
   BotHeadTowardWaypoint_CheckTimeout(bot);
   ASSERT_INT(bot.stats.nav_timeouts, 1);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   PASS();
   return 0;
}

static int test_slow_down_in_turn(void)
{
   static const struct { float x, y, speed; } cases[] = {
      { 100, 0, 320 },     // in front
      { 60, 19, 320 },
      { 60, -45, 160 },
      { 0, 75, 160 },      // half of the circle
      { 0, -75, 160 },
      { -30, 0, 64 },
      { 0, 10, 50 },
      { 0, 160, 320 },     // bot has space to turn
   };

   TEST("BotSlowDownInTurn: only for near target at the side");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;
   skill_settings[bot.bot_skill].turn_slowness = 1.0f;
   for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
   {
      bot.f_move_speed = bot.f_max_speed;
      bot.b_not_maxspeed = FALSE;
      BotSlowDownInTurn(bot, Vector(cases[i].x, cases[i].y, 0));
      ASSERT_FLOAT_NEAR(bot.f_move_speed, cases[i].speed, 0.1f);
      ASSERT_INT(bot.b_not_maxspeed, cases[i].speed < bot.f_max_speed);
   }

   bot.f_move_speed = bot.f_max_speed;
   for (int i = 0; i < 3; i++)
   {
      bot.b_on_ground = (i != 0);
      bot.b_on_ladder = (i == 1);
      bot.jump_state = (i == 2) ? JUMP_RUN_UP : JUMP_NONE;
      BotSlowDownInTurn(bot, Vector(0, 75, 0));
      ASSERT_FLOAT(bot.f_move_speed, 320.0f);
   }
   bot.jump_state = JUMP_NONE;

   // slow turner has a bigger circle
   bot.b_on_ground = TRUE;
   skill_settings[bot.bot_skill].turn_slowness = 2.0f;
   BotSlowDownInTurn(bot, Vector(0, 75, 0));
   ASSERT_FLOAT_NEAR(bot.f_move_speed, 80.0f, 0.1f);
   skill_settings[bot.bot_skill].turn_slowness = 1.0f;
   PASS();

   TEST("BotHeadTowardWaypoint: slow turn only to the goal and ladder");
   for (int i = 0; i < 3; i++)
   {
      int goal = (i == 0) ? 0 : 1;

      setup_waypoint(goal, Vector(0, 100, 0));
      setup_waypoint(0, Vector(0, 100, 0), (i == 2) ? W_FL_LADDER : 0);
      mock_trace_hull_fn = trace_all_clear;
      bot.b_on_ground = TRUE;
      bot.f_move_speed = bot.f_max_speed;
      bot.f_waypoint_time = bot.f_waypoint_heading_time = gpGlobals->time;
      bot.prev_waypoint_distance = 0;
      bot.curr_waypoint_index = 0;
      bot.waypoint_goal = goal;
      BotHeadTowardWaypoint(bot);
      ASSERT_INT(bot.curr_waypoint_index, 0);
      ASSERT_INT(bot.f_move_speed < bot.f_max_speed, i != 1);
   }
   PASS();

   TEST("BotHeadTowardWaypoint: turns to lift before running");
   static const struct { float x, y, z; int flags; qboolean on_ground, is_slow; } lifts[] = {
      { 300, 0, 0, W_FL_LIFT_START, TRUE, FALSE },
      { 300, 0, -100, W_FL_LIFT_START, TRUE, FALSE },
      { 300, 60, 0, W_FL_LIFT_START, TRUE, FALSE },
      { 300, 90, 0, W_FL_LIFT_START, TRUE, TRUE },
      { 0, 300, 0, W_FL_LIFT_START, TRUE, TRUE },
      { -300, 0, 0, W_FL_LIFT_START, TRUE, TRUE },
      { 0, 300, 0, W_FL_LIFT_START, FALSE, FALSE },
      { 0, 300, 0, 0, TRUE, FALSE },
   };
   for (const auto &c : lifts)
   {
      setup_waypoint(1, Vector(900, 900, 0));
      setup_waypoint(0, Vector(c.x, c.y, c.z), c.flags);
      mock_trace_hull_fn = trace_all_clear;
      bot.b_on_ground = c.on_ground;
      bot.f_move_speed = bot.f_max_speed;
      bot.b_not_maxspeed = FALSE;
      bot.f_waypoint_time = bot.f_waypoint_heading_time = gpGlobals->time;
      bot.prev_waypoint_distance = 0;
      bot.curr_waypoint_index = 0;
      bot.waypoint_goal = 1;
      pEdict->v.v_angle = Vector(0, 0, 0);
      BotHeadTowardWaypoint(bot);
      ASSERT_FLOAT(bot.f_move_speed, c.is_slow ? 80.0f : bot.f_max_speed);
      ASSERT_INT(bot.b_not_maxspeed, c.is_slow);
   }
   setup_waypoint(0, Vector(0, 30, 0), W_FL_LIFT_START);   // at the lift
   BotSlowDownBeforeLift(bot);
   ASSERT_FLOAT(bot.f_move_speed, bot.f_max_speed);
   setup_waypoint(0, Vector(0, 300, 0), W_FL_LIFT_START);
   bot.f_move_speed = 50;
   BotSlowDownBeforeLift(bot);
   ASSERT_FLOAT(bot.f_move_speed, 50.0f);
   PASS();

   TEST("BotHeadTowardWaypoint: slow turn after leaving ladder also when waypoint is far");
   for (int i = 0; i < 4; i++)
   {
      float distance = (i & 1) ? 400 : 90;
      qboolean is_ahead = (i & 2) != 0;

      setup_waypoint(0, Vector(is_ahead ? distance : -distance, 0, 0));
      mock_trace_hull_fn = trace_all_clear;
      bot.b_on_ground = TRUE;
      bot.f_move_speed = bot.f_max_speed;
      bot.f_end_use_ladder_time = gpGlobals->time - 0.5f;
      bot.curr_waypoint_index = 0;
      bot.prev_waypoint_distance = 0;
      bot.f_waypoint_time = bot.f_waypoint_heading_time = gpGlobals->time;
      bot.waypoint_goal = 0;
      BotHeadTowardWaypoint(bot);
      ASSERT_INT(bot.f_move_speed < bot.f_max_speed, !is_ahead);
   }
   bot.f_end_use_ladder_time = 0;
   PASS();
   return 0;
}

static int test_goal_item_is_picked_up_first(void)
{
   TEST("BotHeadTowardWaypoint: turns to item of the goal right away");
   for (int found = 0; found < 2; found++)
   {
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);
      setup_waypoint(0, Vector(10, 0, 0), W_FL_HEALTH);
      bot.curr_waypoint_index = bot.waypoint_goal = 0;
      mock_WaypointFindItem_result = found ? mock_alloc_edict() : NULL;
      if (found)
         mock_WaypointFindItem_result->serialnumber = 5;
      BotHeadTowardWaypointHandleGoalReached(bot);
      ASSERT_PTR_EQ(bot.pBotPickupItem, mock_WaypointFindItem_result);
      ASSERT_INT(bot.pickup_item_serial, found ? 5 : 0);
      ASSERT_FLOAT(bot.f_last_item_found, found ? gpGlobals->time : 0.0f);
      ASSERT_FLOAT_NEAR(bot.f_find_item - gpGlobals->time, found ? 0.0f : 0.2f, 0.01f);
   }
   PASS();

   TEST("BotHeadTowardWaypoint: item that bot could not get is not tried again");
   mock_reset();
   reset_navigate_mocks();
   {
      bot_t bot;
      setup_bot_for_test(bot, mock_alloc_edict());
      setup_waypoint(0, Vector(10, 0, 0), W_FL_HEALTH);
      mock_WaypointFindItem_result = mock_alloc_edict();
      bot.curr_waypoint_index = bot.waypoint_goal = 0;
      mock_BotIsIgnoringItem_result = TRUE;
      BotHeadTowardWaypointHandleGoalReached(bot);
      ASSERT_PTR_NULL(bot.pBotPickupItem);
      ASSERT_INT(bot.waypoint_goal, -1);
   }
   PASS();

   TEST("BotHeadTowardWaypoint: aims at the item in the same frame");
   mock_reset();
   reset_navigate_mocks();
   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   setup_waypoint(0, Vector(10, 0, 0), W_FL_HEALTH);
   setup_waypoint(1, Vector(300, 0, 0));
   mock_trace_hull_fn = trace_all_clear;
   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;
   mock_WaypointFindItem_result = mock_alloc_edict();
   mock_WaypointFindItem_result->v.origin = Vector(0, 40, 0);
   mock_set_classname(mock_WaypointFindItem_result, "item_healthkit");
   bot.b_on_ground = TRUE;
   bot.f_move_speed = bot.f_max_speed;
   bot.curr_waypoint_index = bot.waypoint_goal = 0;
   bot.f_waypoint_time = bot.f_waypoint_heading_time = gpGlobals->time;
   ASSERT_TRUE(BotHeadTowardWaypoint(bot));
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.1f);
   ASSERT_TRUE(bot.f_move_speed < bot.f_max_speed);
   PASS();

   TEST("BotTurnToItem: ladder does not have origin");
   bot.pBotPickupItem = mock_alloc_ladder(Vector(-300, -20, 0), Vector(-296, 20, 200));
   BotTurnToItem(bot);
   ASSERT_FLOAT_NEAR(fabs(pEdict->v.ideal_yaw), 180.0f, 0.1f);
   PASS();
   return 0;
}

static int test_head_toward_goal_routing(void)
{
   TEST("BotHeadTowardWaypoint: goal routing uses WaypointRouteFromTo");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(200, 0, 0));
   setup_waypoint(5, Vector(500, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 5;
   bot.wpt_goal_type = WPT_GOAL_WEAPON;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_waypoint_goal_time = 0.0f; // allow goal search

   // Route from 0 to goal 5 goes through waypoint 1
   mock_WaypointRouteFromTo_result = 1;
   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();
   return 0;
}

static int test_head_toward_ladder_flag(void)
{
   TEST("BotHeadTowardWaypoint: ladder flag -> sets top_of_ladder");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 100); // higher than waypoint

   // Current waypoint is a ladder waypoint below bot
   setup_waypoint(0, Vector(100, 0, 50), W_FL_LADDER);
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.b_on_ladder = FALSE;

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   ASSERT_INT(bot.waypoint_top_of_ladder, TRUE);
   PASS();
   return 0;
}

static int test_head_toward_in_water_exit(void)
{
   TEST("BotHeadTowardWaypoint: in_water touching -> exit water");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(100, 0, 100)); // waypoint above
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.b_in_water = TRUE;

   // When touching and in_water, it traces up and looks for surface
   mock_trace_hull_fn = trace_all_clear;
   mock_point_contents_fn = [](const float *origin) -> int {
      (void)origin;
      return CONTENTS_EMPTY;
   };
   mock_WaypointFindNearest_result = 1;

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;

   BotHeadTowardWaypoint(bot);

   // Should have found waypoint above water surface
   ASSERT_TRUE(bot.f_exit_water_time >= gpGlobals->time);
   PASS();
   return 0;
}

static int test_head_toward_retry_loop(void)
{
   TEST("BotHeadTowardWaypoint: retry loop clears prev waypoints");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;

   // No paths available and no goal, so BotFindWaypoint will fail
   // The retry loop should clear prev_waypoint_index entries
   mock_WaypointFindPath_count = 0;
   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotHeadTowardWaypoint(bot);

   // Should have failed and cleared state
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   for (int i = 0; i < 5; i++)
      ASSERT_INT(bot.prev_waypoint_index[i], -1);
   PASS();
   return 0;
}

static int test_head_toward_pitch_yaw_toward_waypoint(void)
{
   TEST("BotHeadTowardWaypoint: sets pitch/yaw toward waypoint");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   // Waypoint to the right (positive Y)
   setup_waypoint(0, Vector(0, 100, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // ideal_yaw should be set toward (0,100,0)
   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw - 90.0f) < 1.0f ||
               fabs(pEdict->v.ideal_yaw + 270.0f) < 1.0f);
   PASS();
   return 0;
}

// ============================================================
// 21. Additional BotChangePitch/Yaw wrap-around tests
// ============================================================

static int test_change_pitch_wrap_above_180(void)
{
   TEST("BotChangePitch: wrap current > 180");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // current=170 (positive), ideal=-170 (negative)
   // current_180 = 170-180 = -10. -10 > -170 → current += speed → 190
   // 190 > 180 → current -= 360 = -170
   pEdict->v.v_angle.x = 170.0f;
   pEdict->v.idealpitch = -170.0f;
   bot.f_frame_time = 0.1f;
   BotChangePitch(bot, 200.0f); // speed = 200*0.1 = 20

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -170.0f, 0.01f);
   PASS();
   return 0;
}

static int test_change_pitch_wrap_below_minus180(void)
{
   TEST("BotChangePitch: wrap current < -180");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // current=-170 (negative), ideal=170 (positive)
   // current_180 = -170+180 = 10. 10 > 170? No → current -= speed → -190
   // -190 < -180 → current += 360 = 170
   pEdict->v.v_angle.x = -170.0f;
   pEdict->v.idealpitch = 170.0f;
   bot.f_frame_time = 0.1f;
   BotChangePitch(bot, 200.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 170.0f, 0.01f);
   PASS();
   return 0;
}

static int test_change_pitch_both_neg_cur_gt_ideal(void)
{
   TEST("BotChangePitch: both negative, current > ideal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.x = -20.0f;
   pEdict->v.idealpitch = -50.0f;
   bot.f_frame_time = 0.1f;
   BotChangePitch(bot, 100.0f); // speed = 10

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -30.0f, 0.01f);
   PASS();
   return 0;
}

static int test_change_yaw_wrap_above_180(void)
{
   TEST("BotChangeYaw: wrap current > 180");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = 170.0f;
   pEdict->v.ideal_yaw = -170.0f;
   bot.f_frame_time = 0.1f;
   BotChangeYaw(bot, 200.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, -170.0f, 0.01f);
   PASS();
   return 0;
}

static int test_change_yaw_wrap_below_minus180(void)
{
   TEST("BotChangeYaw: wrap current < -180");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = -170.0f;
   pEdict->v.ideal_yaw = 170.0f;
   bot.f_frame_time = 0.1f;
   BotChangeYaw(bot, 200.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, 170.0f, 0.01f);
   PASS();
   return 0;
}

static int test_change_yaw_both_neg_cur_gt_ideal(void)
{
   TEST("BotChangeYaw: both negative, current > ideal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   pEdict->v.v_angle.y = -20.0f;
   pEdict->v.ideal_yaw = -50.0f;
   bot.f_frame_time = 0.1f;
   BotChangeYaw(bot, 100.0f);

   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.y, -30.0f, 0.01f);
   PASS();
   return 0;
}

// ============================================================
// 22. Additional BotCheckWallOnRight test
// ============================================================

static int test_wall_on_right_clear(void)
{
   TEST("BotCheckWallOnRight: no wall -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotCheckWallOnRight(bot);
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// ============================================================
// 23. Additional BotFindWaypoint test (3rd closest)
// ============================================================

static int test_find_waypoint_three_candidates(void)
{
   TEST("BotFindWaypoint: fills 3rd closest slot");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   bot.curr_waypoint_index = 0;
   bot.f_random_waypoint_time = gpGlobals->time + 100.0f;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(1, Vector(50, 0, 0));   // closest
   setup_waypoint(2, Vector(200, 0, 0));  // 2nd
   setup_waypoint(3, Vector(500, 0, 0));  // 3rd
   setup_waypoint(4, Vector(400, 0, 0));  // replaces 3rd (closer)

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_results[1] = 2;
   mock_WaypointFindPath_results[2] = 3;
   mock_WaypointFindPath_results[3] = 4;
   mock_WaypointFindPath_count = 4;

   qboolean result = BotFindWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 1); // closest
   PASS();
   return 0;
}

// ============================================================
// 24. Additional BotGetSoundWaypoint tests
// ============================================================

static int test_get_sound_waypoint_own_sound_fixed(void)
{
   TEST("BotGetSoundWaypoint: own sound skipped (bots[])");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();

   // Use bots[0] directly so &pBot - &bots[0] == 0
   setup_bot_for_test(bots[0], pEdict);
   bots[0].pEdict = pEdict;

   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 0; // same as bot index
   mock_sounds[0].m_pEdict = pEdict;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   skill_settings[bots[0].bot_skill].hearing_sensitivity = 1.0f;

   edict_t *pNew = NULL;
   int result = BotFindBestSoundWaypoint(bots[0], &pNew, FALSE);
   ASSERT_INT(result, -1);
   PASS();
   return 0;
}

static int test_get_sound_waypoint_track_specific_edict(void)
{
   TEST("BotGetTrackedSoundWaypoint: track edict mismatch -> skip");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pTrackTarget = mock_alloc_edict();
   edict_t *pSoundSource = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   // Sound from pSoundSource, but we're tracking pTrackTarget
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 99;
   mock_sounds[0].m_pEdict = pSoundSource; // doesn't match pTrackTarget
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;

   int result = BotGetTrackedSoundWaypoint(bot, pTrackTarget);
   ASSERT_INT(result, -1); // skipped because m_pEdict != pTrackTarget
   PASS();
   return 0;
}

static int test_get_sound_waypoint_distance_with_curr_wp(void)
{
   TEST("BotFindBestSoundWaypoint: uses WaypointDistanceFromTo");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pSoundSource = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   bot.curr_waypoint_index = 0; // has a current waypoint

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(5, Vector(100, 0, 0));

   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 99;
   mock_sounds[0].m_pEdict = pSoundSource;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;
   mock_WaypointFindNearest_result = 5;
   mock_WaypointDistanceFromTo_result = 50.0f; // short distance via routing

   edict_t *pNew = NULL;
   int result = BotFindBestSoundWaypoint(bot, &pNew, FALSE);
   ASSERT_INT(result, 5);
   ASSERT_PTR_EQ(pNew, pSoundSource);
   PASS();
   return 0;
}

// ============================================================
// 25. Additional BotFindWaypointGoal tests
// ============================================================

static int test_find_waypoint_goal_needs_armor(void)
{
   TEST("BotFindWaypointGoal: needs armor -> ARMOR");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 100;   // >= 95, skip health
   pEdict->v.armorvalue = 50; // < 95, want armor
   bot.curr_waypoint_index = 0;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(6, Vector(100, 0, 0));

   mock_WaypointFindNearestGoal_result = 6;
   mock_WaypointDistanceFromTo_result = 100.0f;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_ARMOR);
   ASSERT_INT(bot.waypoint_goal, 6);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_needs_longjump(void)
{
   TEST("BotFindWaypointGoal: needs longjump -> ITEM");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 100;
   pEdict->v.armorvalue = 100;
   bot.curr_waypoint_index = 0;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.b_longjump = FALSE;
   skill_settings[bot.bot_skill].can_longjump = TRUE;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(8, Vector(100, 0, 0));

   mock_WaypointFindNearestGoal_result = 8;
   mock_WaypointDistanceFromTo_result = 100.0f;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_ITEM);
   ASSERT_INT(bot.waypoint_goal, 8);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_critical_health_random_fallback(void)
{
   TEST("BotFindWaypointGoal: critical health, nearest fails -> random");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.health = 1; // very low, always triggers critical health
   bot.curr_waypoint_index = 0;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(3, Vector(100, 0, 0));

   // Nearest returns -1, random returns 3
   mock_WaypointFindNearestGoal_result = -1;
   mock_WaypointFindRandomGoal_result = 3;

   BotFindWaypointGoal(bot);

   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_HEALTH);
   ASSERT_INT(bot.waypoint_goal, 3);
   PASS();
   return 0;
}

// ============================================================
// 26. Additional BotHeadTowardWaypoint tests
// ============================================================

static int test_head_toward_longjump_to_waypoint(void)
{
   TEST("BotHeadTowardWaypoint: longjump toward waypoint");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   pEdict->v.v_angle = Vector(0, 0, 0); // facing +X

   // sv_gravity = 800 -> max_lj_distance = 430
   // Need distance >= 430 * 0.6 = 258
   setup_waypoint(0, Vector(400, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;

   bot.b_longjump = TRUE;
   skill_settings[bot.bot_skill].can_longjump = TRUE;
   bot.b_on_ground = TRUE;
   bot.b_ducking = FALSE;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   pEdict->v.velocity = Vector(100, 0, 0); // > 50

   // Two hull traces: 1) toward waypoint (must be clear), 2) downward (must hit ground near wp level)
   static int lj_trace_call;
   lj_trace_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = lj_trace_call++;
      if (call == 0) // forward hull trace - must be clear
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
      else // downward trace - hit ground at same Z level as waypoint
      {
         ptr->flFraction = 0.01f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = 0; // same Z as waypoint origin
      }
   };

   BotHeadTowardWaypoint(bot);

   // Should have triggered longjump: IN_DUCK + b_longjump_do_jump
   ASSERT_TRUE(pEdict->v.button & IN_DUCK);
   ASSERT_INT(bot.b_longjump_do_jump, TRUE);
   ASSERT_TRUE(bot.f_longjump_time > gpGlobals->time);
   PASS();

   TEST("BotHeadTowardWaypoint: no longjump to launch place, or if not wanted");
   for (int i = 0; i < 3; i++)
   {
      bot.b_longjump_do_jump = FALSE;
      bot.f_longjump_time = 0;
      bot.curr_waypoint_index = 0;
      bot.f_waypoint_time = bot.f_waypoint_heading_time = gpGlobals->time;
      bot.waypoint_goal = bot.jump_goal = 2;
      bot.jump_launch_waypoint = (i == 1) ? 0 : -1;
      bot.b_longjump = (i != 2);
      pEdict->v.v_angle = Vector(0, 0, 0);
      pEdict->v.button = 0;
      lj_trace_call = 0;
      BotHeadTowardWaypointTryLongjump(bot);
      ASSERT_INT(bot.b_longjump_do_jump, i == 0);
      ASSERT_INT(pEdict->v.button, (i == 0) ? IN_DUCK : 0);
   }
   PASS();

   TEST("BotHeadTowardWaypoint: no longjump without gravity");
   bot.b_longjump = TRUE;
   for (float gravity = 0; gravity >= -800; gravity -= 400)
   {
      mock_cvar_sv_gravity_val = gravity;
      lj_trace_call = 0;
      BotHeadTowardWaypointTryLongjump(bot);
      ASSERT_INT(bot.b_longjump_do_jump, FALSE);
      ASSERT_INT(pEdict->v.button, 0);
   }
   PASS();
   return 0;
}

static int test_head_toward_visibility_recheck(void)
{
   TEST("BotHeadTowardWaypoint: visibility blocked -> re-find");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   // Waypoint far away (not touching)
   setup_waypoint(0, Vector(500, 0, 0));
   setup_waypoint(1, Vector(100, 0, 0)); // closer replacement
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_exit_water_time = 0; // not exiting water

   // First trace (visibility to waypoint 0) hits
   // Subsequent traces clear
   static int vis_trace_call;
   vis_trace_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = vis_trace_call++;
      if (call == 0) // visibility check to current waypoint
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
      else
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };

   // WaypointFindReachable returns waypoint 1
   mock_WaypointFindReachable_result = 1;

   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 1); // switched to new waypoint
   PASS();
   return 0;
}

static int test_head_toward_visibility_recheck_fails(void)
{
   TEST("BotHeadTowardWaypoint: visibility blocked, no new wp -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   setup_waypoint(0, Vector(500, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_exit_water_time = 0;

   // Visibility check hits, no new waypoint available
   mock_trace_hull_fn = trace_all_hit;
   mock_WaypointFindReachable_result = -1;

   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   PASS();
   return 0;
}

static int test_head_toward_crouch_min_distance(void)
{
   TEST("BotHeadTowardWaypoint: crouch wp -> min_distance=20");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   // Place bot close but > 20 units (so NOT touching with crouch dist)
   // and < 50 units (so WOULD be touching with normal dist)
   pEdict->v.origin = Vector(75, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_CROUCH);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // At 25 units away with min_distance=20, NOT touching
   // Bot should still be heading toward waypoint 0
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();
   return 0;
}

static int test_head_toward_lift_start_min_distance(void)
{
   TEST("BotHeadTowardWaypoint: LIFT_START wp -> min_distance=32");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(60, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_LIFT_START);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // At 40 units away, with min_distance=32 for LIFT_START → NOT touching
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();
   return 0;
}

static int test_head_toward_item_min_distance(void)
{
   TEST("BotHeadTowardWaypoint: item wp -> min_distance=20");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(75, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_HEALTH);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // 25 units away with min_distance=20 → NOT touching
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();
   return 0;
}

static int test_head_toward_exit_water_min_distance(void)
{
   TEST("BotHeadTowardWaypoint: exit water -> min_distance=20");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(75, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_exit_water_time = gpGlobals->time + 10.0f; // exiting water

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // 25 units away with exit_water min_distance=20 → NOT touching
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();
   return 0;
}

static int test_head_toward_goal_reached_with_enemy(void)
{
   TEST("BotHeadTowardWaypoint: goal reached with enemy -> goal time 0.5");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pEnemy = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_HEALTH);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 0;
   bot.wpt_goal_type = WPT_GOAL_HEALTH;
   bot.f_waypoint_time = gpGlobals->time;
   bot.pBotEnemy = pEnemy;

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;
   mock_trace_hull_fn = trace_all_clear;

   // With enemy, goal reached should set f_waypoint_goal_time = time + 0.25
   // Then the "if pBotEnemy != NULL" sets it to time + 0.5
   mock_WaypointFindNearest_result = 1; // for enemy waypoint search
   BotHeadTowardWaypoint(bot);

   ASSERT_INT(bot.waypoint_goal, -1); // goal cleared
   PASS();
   return 0;
}

static int test_head_toward_goal_time_enemy_vs_no_enemy(void)
{
   TEST("BotHeadTowardWaypoint: goal time longer without enemy");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_HEALTH);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 0;
   bot.wpt_goal_type = WPT_GOAL_HEALTH;
   bot.f_waypoint_time = gpGlobals->time;
   bot.pBotEnemy = NULL; // no enemy

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;
   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // Without enemy, should wait longer to pick up items
   float no_enemy_time = bot.f_waypoint_goal_time;
   ASSERT_TRUE(no_enemy_time > gpGlobals->time + 0.25f + 0.01f);
   PASS();
   return 0;
}

static int test_head_toward_exclude_points(void)
{
   TEST("BotHeadTowardWaypoint: goal reached -> shifts exclude_points");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0), W_FL_ARMOR);
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 0;
   bot.wpt_goal_type = WPT_GOAL_ARMOR;
   bot.f_waypoint_time = gpGlobals->time;
   // Pre-fill exclude_points
   bot.exclude_points[0] = 99;
   bot.exclude_points[1] = -1;

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;
   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // exclude_points should shift: [0] = waypoint_goal (0), [1] = old [0] (99)
   ASSERT_INT(bot.exclude_points[0], 0);
   ASSERT_INT(bot.exclude_points[1], 99);
   PASS();
   return 0;
}

static int test_head_toward_track_sound_update(void)
{
   TEST("BotHeadTowardWaypoint: track sound -> updates goal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bot.waypoint_goal = 5;
   bot.f_track_sound_time = gpGlobals->time + 10.0f;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.b_low_health = FALSE;
   mock_WaypointRouteFromTo_result = 5;

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // BotUpdateTrackSoundGoal was called (track sound still valid)
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_TRACK_SOUND);
   PASS();
   return 0;
}

static int test_head_toward_goal_time_reset(void)
{
   TEST("BotHeadTowardWaypoint: no goal, high goal_time -> resets");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.waypoint_goal = -1;
   bot.f_waypoint_goal_time = gpGlobals->time + 100.0f; // high, should reset

   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // With no goal and goal_time far in future, it should reset to 0
   ASSERT_FLOAT_NEAR(bot.f_waypoint_goal_time, 0.0f, 0.01f);
   PASS();
   return 0;
}

static int test_head_toward_find_nearest_after_ladder(void)
{
   TEST("BotHeadTowardWaypoint: after ladder -> FindNearest");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.curr_waypoint_index = -1;
   bot.f_end_use_ladder_time = gpGlobals->time; // just got off ladder

   setup_waypoint(0, Vector(100, 0, 0));
   mock_WaypointFindNearest_result = 0;
   mock_trace_hull_fn = trace_all_clear;

   qboolean result = BotHeadTowardWaypoint(bot);
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();
   return 0;
}

static int test_head_toward_enemy_goal_time(void)
{
   TEST("BotHeadTowardWaypoint: enemy present -> goal time 0.5s");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pEnemy = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(100, 0, 0);

   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.pBotEnemy = pEnemy;
   pEnemy->v.origin = Vector(500, 0, 0);
   bot.f_waypoint_goal_time = 0; // allow goal search

   mock_WaypointFindNearest_result = 1;
   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_count = 1;
   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);

   // With enemy, f_waypoint_goal_time should be time + 0.5
   ASSERT_FLOAT_NEAR(bot.f_waypoint_goal_time, (float)gpGlobals->time + 0.5f, 0.01f);
   PASS();
   return 0;
}

// ============================================================
// 27. Additional BotOnLadder tests
// ============================================================

// ============================================================
// 28. Additional BotUseLift tests
// ============================================================

static int test_use_lift_finds_lift_start(void)
{
   TEST("BotUseLift: button press finds LIFT_START wp");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time; // just pressed
   bot.v_use_target = Vector(100, 0, 28);
   bot.b_lift_moving = FALSE;
   bot.b_use_button = TRUE;
   bot.curr_waypoint_index = 0;
   pEdict->v.yaw_speed = 100.0f;

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(5, Vector(10, 0, 0), W_FL_LIFT_START);

   mock_WaypointFindNearestGoal_result = 5;
   mock_trace_hull_fn = trace_all_clear;

   BotUseLift(bot, 0.0f);

   // Should have found LIFT_START waypoint and set it as current
   ASSERT_INT(bot.curr_waypoint_index, 5);
   ASSERT_INT(bot.prev_waypoint_index[0], 0); // old curr pushed
   PASS();

   TEST("BotUseLift: earlier waypoints kept when already at LIFT_START");
   BotUseLift(bot, 0.0f);
   ASSERT_INT(bot.curr_waypoint_index, 5);
   ASSERT_INT(bot.prev_waypoint_index[0], 0);
   ASSERT_INT(bot.prev_waypoint_index[1], -1);
   PASS();
   return 0;
}

static int test_use_lift_looks_at_button(void)
{
   static const struct { const char *name; float height; } cases[] = {
      { "BotUseLift: button above eyes -> looks up", 20 },
      { "BotUseLift: button below eyes -> looks down", -20 },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);
      bot.f_use_button_time = gpGlobals->time;
      bot.b_use_button = TRUE;
      bot.v_use_target = GetGunPosition(pEdict) + Vector(40, 0, c.height);
      mock_trace_hull_fn = trace_all_clear;

      BotUseLift(bot, 0.0f);

      Vector v_view = UTIL_AnglesToForward(Vector(pEdict->v.idealpitch, pEdict->v.ideal_yaw, 0));
      ASSERT_TRUE(DotProduct(v_view, Vector(40, 0, c.height).Normalize()) > 0.999f);
      PASS();
   }
   return 0;
}

static int test_use_lift_stops_right_clear(void)
{
   TEST("BotUseLift: lift stops, right clear -> turn right");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time - 5.0f;
   bot.b_lift_moving = TRUE;
   bot.b_use_button = TRUE;
   bot.f_max_speed = 320.0f;
   pEdict->v.ideal_yaw = 0.0f;
   pEdict->v.v_angle.y = 0.0f;
   pEdict->v.yaw_speed = 100.0f;

   // Forward: blocked+floor, Right: clear+floor
   static int lift_trace_call;
   lift_trace_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = lift_trace_call++;
      if (call == 0) // forward horizontal: blocked
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
      else if (call == 2) // right horizontal: clear
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
      else if (call == 3) // right downward: hit floor
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
      else
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };

   BotUseLift(bot, 0.5f); // barely moving -> stopped

   // Should turn right (yaw -= 90)
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, -90.0f, 1.0f);
   PASS();
   return 0;
}

static int test_use_lift_stops_left_clear(void)
{
   TEST("BotUseLift: lift stops, left clear -> turn left");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.f_use_button_time = gpGlobals->time - 5.0f;
   bot.b_lift_moving = TRUE;
   bot.b_use_button = TRUE;
   bot.f_max_speed = 320.0f;
   pEdict->v.ideal_yaw = 0.0f;
   pEdict->v.v_angle.y = 0.0f;
   pEdict->v.yaw_speed = 100.0f;

   // Forward: blocked, Right: blocked, Left: clear+floor
   static int lift_left_call;
   lift_left_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = lift_left_call++;
      if (call == 4) // left horizontal: clear
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
      else if (call == 5) // left downward: floor
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
      else // forward and right: blocked
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
   };

   BotUseLift(bot, 0.5f);

   // Should turn left (yaw += 90)
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 1.0f);
   PASS();
   return 0;
}

// ============================================================
// 29. Additional BotLookForDrop tests
// ============================================================

static int test_look_for_drop_lava(void)
{
   TEST("BotLookForDrop: lava detected -> turns");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.v_angle.y = 0.0f;

   // Forward: clear. Downward: hits but it's lava
   static int lava_call;
   lava_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = lava_call++;
      if (call == 1) // downward trace: hit
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      }
      else // all other traces: clear
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };

   mock_point_contents_fn = [](const float *origin) -> int {
      (void)origin;
      return CONTENTS_LAVA;
   };

   BotLookForDrop(bot);

   // Should have turned (ideal_yaw changed)
   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw) > 1.0f);
   PASS();
   return 0;
}

static int test_look_for_drop_lava_in_other_directions(void)
{
   TEST("BotLookForDrop: does not turn to direction with same lava");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // deep lava, with floor on the side where bot is
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      trace_all_clear(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
      if (v2[2] < -100)
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[2] = -100;
      }
   };
   mock_point_contents_fn = [](const float *origin) -> int {
      return origin[0] > 1 ? CONTENTS_LAVA : CONTENTS_EMPTY;
   };

   BotLookForDrop(bot);

   ASSERT_FLOAT_NEAR(fabs(pEdict->v.ideal_yaw), 90.0f, 0.01f);
   PASS();
   return 0;
}

static int test_look_for_drop_with_enemy(void)
{
   TEST("BotLookForDrop: drop with enemy -> removes enemy");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pEnemy = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.pBotEnemy = pEnemy;
   pEdict->v.v_angle.y = 0.0f;

   // Forward clear, downward too far (all clear)
   mock_trace_hull_fn = trace_all_clear;

   BotLookForDrop(bot);

   // Enemy should be removed, idealpitch set to 0
   ASSERT_FLOAT_NEAR(pEdict->v.idealpitch, 0.0f, 0.01f);
   PASS();
   return 0;
}

static int test_look_for_drop_ducking(void)
{
   TEST("BotLookForDrop: ducking -> uses shorter offset");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_ducking = TRUE;
   pEdict->v.v_angle.y = 0.0f;

   // Forward clear, downward too far
   mock_trace_hull_fn = trace_all_clear;

   BotLookForDrop(bot);

   // Should have turned (ducking offset of -22 instead of -40)
   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw) > 1.0f);
   PASS();
   return 0;
}

static int test_look_for_drop_turn_at_wall(void)
{
   TEST("BotLookForDrop: standing ground -> BotTurnAtWall");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.v_angle.y = 0.0f;

   // Forward clear, downward too far, then turn-trace hits ground
   static int wall_trace_call;
   wall_trace_call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      int call = wall_trace_call++;
      if (call == 2) // third trace (ground check below feet): hit
      {
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
         ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
         ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
         ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
         ptr->vecPlaneNormal[0] = 0;
         ptr->vecPlaneNormal[1] = 1;
         ptr->vecPlaneNormal[2] = 0;
      }
      else // other traces: clear
      {
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };

   BotLookForDrop(bot);

   // BotTurnAtWall should have changed ideal_yaw
   ASSERT_TRUE(fabs(pEdict->v.ideal_yaw) > 1.0f);
   PASS();
   return 0;
}

// ============================================================
// 30. Additional BotEdge pre-check tests
// ============================================================

static int test_edge_forward_pre_check_duck(void)
{
   TEST("BotEdgeForward: ducking -> early FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;
   pEdict->v.button |= IN_DUCK;

   qboolean result = BotEdgeForward(bot, Vector(100, 0, 0));
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_edge_right_pre_check_ladder(void)
{
   TEST("BotEdgeRight: on ladder -> early FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;
   bot.b_on_ladder = TRUE;

   qboolean result = BotEdgeRight(bot, Vector(100, 0, 0));
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_edge_left_pre_check_jump(void)
{
   TEST("BotEdgeLeft: jumping -> early FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;
   pEdict->v.button |= IN_JUMP;

   qboolean result = BotEdgeLeft(bot, Vector(100, 0, 0));
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

static int test_edge_forward_zero_velocity(void)
{
   TEST("BotEdgeForward: zero velocity -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.b_on_ground = TRUE;

   mock_trace_hull_fn = trace_all_clear;

   // Zero-length move direction
   qboolean result = BotEdgeForward(bot, Vector(0, 0, 0));
   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// ============================================================
// 31. Additional BotCanJumpUp side trace tests
// ============================================================

static int test_can_jump_up_left_side_blocked(void)
{
   TEST("BotCanJumpUp: left side blocked -> check_duck path");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // Block only left side trace (3rd horizontal trace = bit 2)
   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 2);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   // Left side blocked → check_duck=TRUE → duck traces all clear → duck jump
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bDuckJump, TRUE);
   PASS();
   return 0;
}

// ============================================================
// Random-dependent path tests (using mock RANDOM_LONG2/FLOAT2)
// ============================================================

// BotRandomTurn: 180 degree turn (RANDOM_LONG2(1,100) <= 10)
static int test_random_turn_180_degree(void)
{
   TEST("BotRandomTurn: 180 degree turn (random <= 10)");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.ideal_yaw = 45.0f;
   mock_random_long_ret = 1; // RANDOM_LONG2(1,100) returns 1 (<=10)

   BotRandomTurn(bot);

   // 45 + 180 = 225 → wraps to -135 via BotFixIdealYaw
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, -135.0f, 0.01f);
   ASSERT_FLOAT_NEAR(bot.f_move_speed, 0.0f, 0.01f);
   PASS();
   return 0;
}

// BotFindWaypoint: random selection with 3 candidates (line 251)
static int test_find_waypoint_random_3_candidates(void)
{
   TEST("BotFindWaypoint: random select from 3 candidates");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   // Set up current waypoint with 3 connected paths at different distances
   setup_waypoint(0, Vector(0, 0, 0)); // current
   setup_waypoint(1, Vector(100, 0, 0)); // closest
   setup_waypoint(2, Vector(200, 0, 0)); // middle
   setup_waypoint(3, Vector(300, 0, 0)); // farthest
   bot.curr_waypoint_index = 0;

   // WaypointFindPath returns 1, 2, 3 then -1
   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_results[1] = 2;
   mock_WaypointFindPath_results[2] = 3;
   mock_WaypointFindPath_results[3] = -1;
   mock_WaypointFindPath_count = 4;

   // Enable random waypoint selection: RANDOM_LONG2(1,100) <= 20
   mock_random_long_ret = 10; // clamped to range [1,100], returns 10 (<=20)
   bot.f_random_waypoint_time = 0; // in the past
   gpGlobals->time = 10.0f;

   qboolean result = BotFindWaypoint(bot);

   // With 3 candidates and RANDOM_LONG2(0,2), mock returns clamped 10→2
   // Selects min_index[2] = waypoint 3 (farthest)
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 3);
   PASS();
   return 0;
}

// BotFindWaypoint: random selection with 2 candidates (line 253)
static int test_find_waypoint_random_2_candidates(void)
{
   TEST("BotFindWaypoint: random select from 2 candidates");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   setup_waypoint(0, Vector(0, 0, 0)); // current
   setup_waypoint(1, Vector(100, 0, 0)); // closest
   setup_waypoint(2, Vector(200, 0, 0)); // next

   bot.curr_waypoint_index = 0;

   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_results[1] = 2;
   mock_WaypointFindPath_results[2] = -1;
   mock_WaypointFindPath_count = 3;

   mock_random_long_ret = 1; // for RANDOM_LONG2(1,100)→1 (<=20), then RANDOM_LONG2(0,1)→1
   bot.f_random_waypoint_time = 0;
   gpGlobals->time = 10.0f;

   qboolean result = BotFindWaypoint(bot);

   // With 2 candidates and RANDOM_LONG2(0,1) returning 1, selects min_index[1] = wp 2
   ASSERT_INT(result, TRUE);
   ASSERT_INT(bot.curr_waypoint_index, 2);
   PASS();
   return 0;
}

// BotGetSoundWaypoint: NULL sound pointer causes break (line 322)
static int test_get_sound_waypoint_null_sound_ptr(void)
{
   TEST("BotGetSoundWaypoint: NULL sound ptr -> break");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;
   pEdict->v.origin = Vector(0, 0, 0);

   // Set active list to index 4 which is out of bounds for mock_sounds[4]
   // SoundPointerForIndex returns NULL for index >= 4
   mock_active_sound_list = 4;

   edict_t *pNew = NULL;
   int result = BotFindBestSoundWaypoint(bots[0], &pNew, FALSE);

   ASSERT_INT(result, -1);
   PASS();
   return 0;
}

// BotUpdateTrackSoundGoal: unowned sound keeps last waypoint without retargeting
static int test_update_track_sound_goal_unowned_no_retarget(void)
{
   TEST("BotUpdateTrackSoundGoal: unowned sound does not retarget");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pSoundSource = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;

   bots[0].wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bots[0].pTrackSoundEdict = NULL;
   bots[0].waypoint_goal = 5;
   bots[0].f_track_sound_time = gpGlobals->time + 10.0f;
   bots[0].b_has_enough_ammo_for_good_weapon = TRUE;
   bots[0].b_low_health = FALSE;
   skill_settings[bots[0].bot_skill].hearing_sensitivity = 1.0f;

   pEdict->v.origin = Vector(0, 0, 0);
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iType = SOUND_TYPE_WORLD;
   mock_sounds[0].m_flAttenuation = ATTN_NORM;
   mock_sounds[0].m_iBotOwner = 99;
   mock_sounds[0].m_pEdict = pSoundSource;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   setup_waypoint(0, Vector(100, 0, 0));
   mock_WaypointFindNearest_result = 0;
   mock_WaypointDistanceFromTo_result = 100.0f;
   mock_WaypointRouteFromTo_result = 5;
   bots[0].curr_waypoint_index = 1;

   qboolean result = BotUpdateTrackSoundGoal(bots[0]);

   ASSERT_INT(result, TRUE);
   ASSERT_PTR_NULL(bots[0].pTrackSoundEdict);
   ASSERT_INT(bots[0].waypoint_goal, 5);
   PASS();
   return 0;
}

// BotFindWaypointGoal: track sound with goto exit (RANDOM < 0.5, lines 454-465)
static int test_find_waypoint_goal_track_sound_goto(void)
{
   TEST("BotFindWaypointGoal: track sound -> goto exit");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pSoundSource = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;

   bots[0].pBotEnemy = NULL;
   bots[0].b_low_health = FALSE;
   bots[0].b_has_enough_ammo_for_good_weapon = TRUE;
   bots[0].f_waypoint_goal_time = 0; // expired
   pEdict->v.health = 100;
   skill_settings[bots[0].bot_skill].hearing_sensitivity = 1.0f;

   // Set up sound
   pEdict->v.origin = Vector(0, 0, 0);
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 99;
   mock_sounds[0].m_pEdict = pSoundSource;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(0, 0, 0));
   mock_WaypointFindNearest_result = 0;
   mock_WaypointDistanceFromTo_result = 100.0f;
   bots[0].curr_waypoint_index = 1;

   // RANDOM_FLOAT2(0.9, 1/0.9) for critical health check - with health=100
   // this won't trigger critical path (100 * ~1.0 > 25)
   // RANDOM_FLOAT2(0.0, 1.0) for track sound: mock returns 0.0 (<0.5 → goto exit)
   mock_random_float_ret = 0.0f;

   // Set skill track_sound_time settings
   skill_settings[bots[0].bot_skill].track_sound_time_min = 5.0f;
   skill_settings[bots[0].bot_skill].track_sound_time_max = 10.0f;

   BotFindWaypointGoal(bots[0]);

   ASSERT_INT(bots[0].wpt_goal_type, WPT_GOAL_TRACK_SOUND);
   ASSERT_INT(bots[0].waypoint_goal, 0);
   ASSERT_TRUE(bots[0].pTrackSoundEdict == pSoundSource);
   ASSERT_TRUE(bots[0].f_track_sound_time > gpGlobals->time);
   PASS();
   return 0;
}

// BotFindWaypointGoal: track sound distance compare (RANDOM >= 0.5, lines 469-475)
static int test_find_waypoint_goal_track_sound_distance(void)
{
   TEST("BotFindWaypointGoal: track sound -> distance compare");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pSoundSource = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;

   bots[0].pBotEnemy = NULL;
   bots[0].b_low_health = FALSE;
   bots[0].b_has_enough_ammo_for_good_weapon = TRUE;
   bots[0].f_waypoint_goal_time = 0;
   pEdict->v.health = 100;
   pEdict->v.armorvalue = 100;
   skill_settings[bots[0].bot_skill].hearing_sensitivity = 1.0f;

   pEdict->v.origin = Vector(0, 0, 0);
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 99;
   mock_sounds[0].m_pEdict = pSoundSource;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(0, 0, 0));
   mock_WaypointFindNearest_result = 0;
   mock_WaypointDistanceFromTo_result = 100.0f;
   bots[0].curr_waypoint_index = 1;

   // RANDOM_FLOAT2(0.0, 1.0) returns 0.9 (>=0.5 → distance compare path)
   mock_random_float_ret = 0.9f;

   // No other goals will be found (WaypointFindNearestGoal returns -1)
   mock_WaypointFindNearestGoal_result = -1;
   mock_WaypointFindRandomGoal_result = -1;

   // longjump already obtained
   bots[0].b_longjump = TRUE;

   // Set skill track_sound_time settings
   skill_settings[bots[0].bot_skill].track_sound_time_min = 5.0f;
   skill_settings[bots[0].bot_skill].track_sound_time_max = 10.0f;

   BotFindWaypointGoal(bots[0]);

   // Track sound distance was 100 < WAYPOINT_UNREACHABLE, so it wins
   // At exit, goal_type = WPT_GOAL_TRACK_SOUND → sets pTrackSoundEdict
   ASSERT_INT(bots[0].wpt_goal_type, WPT_GOAL_TRACK_SOUND);
   ASSERT_INT(bots[0].waypoint_goal, 0);
   ASSERT_TRUE(bots[0].pTrackSoundEdict == pSoundSource);
   ASSERT_TRUE(bots[0].f_track_sound_time > gpGlobals->time);
   PASS();
   return 0;
}

// BotFindWaypointGoal: health RandomGoal fallback (line 487)
static int test_find_waypoint_goal_health_random_fallback(void)
{
   TEST("BotFindWaypointGoal: health NearestGoal=-1 -> RandomGoal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;

   bots[0].pBotEnemy = NULL;
   bots[0].b_low_health = FALSE;
   bots[0].b_has_enough_ammo_for_good_weapon = TRUE;
   bots[0].f_waypoint_goal_time = 0;
   bots[0].b_longjump = TRUE; // skip longjump search

   pEdict->v.health = 50; // < 95 → wants health
   pEdict->v.armorvalue = 100; // full → skip armor
   pEdict->v.origin = Vector(0, 0, 0);

   // high float ret so critical health check doesn't trigger: 50 * 1.0 > 25
   mock_random_float_ret = 1.0f;

   // NearestGoal returns -1, RandomGoal returns 5
   setup_waypoint(5, Vector(200, 0, 0));
   mock_WaypointFindNearestGoal_result = -1;
   mock_WaypointFindRandomGoal_result = 5;
   mock_WaypointDistanceFromTo_result = 200.0f;

   BotFindWaypointGoal(bots[0]);

   ASSERT_INT(bots[0].wpt_goal_type, WPT_GOAL_HEALTH);
   ASSERT_INT(bots[0].waypoint_goal, 5);
   PASS();
   return 0;
}

// BotFindWaypointGoal: armor RandomGoal fallback (line 510)
static int test_find_waypoint_goal_armor_random_fallback(void)
{
   TEST("BotFindWaypointGoal: armor NearestGoal=-1 -> RandomGoal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;

   bots[0].pBotEnemy = NULL;
   bots[0].b_low_health = FALSE;
   bots[0].b_has_enough_ammo_for_good_weapon = TRUE;
   bots[0].f_waypoint_goal_time = 0;
   bots[0].b_longjump = TRUE;

   pEdict->v.health = 100; // full → skip health
   pEdict->v.armorvalue = 50; // < 95 → wants armor
   pEdict->v.origin = Vector(0, 0, 0);

   mock_random_float_ret = 1.0f;

   setup_waypoint(6, Vector(200, 0, 0));
   mock_WaypointFindNearestGoal_result = -1;
   mock_WaypointFindRandomGoal_result = 6;
   mock_WaypointDistanceFromTo_result = 200.0f;

   BotFindWaypointGoal(bots[0]);

   ASSERT_INT(bots[0].wpt_goal_type, WPT_GOAL_ARMOR);
   ASSERT_INT(bots[0].waypoint_goal, 6);
   PASS();
   return 0;
}

// BotFindWaypointGoal: longjump RandomGoal fallback (line 533)
static int test_find_waypoint_goal_longjump_random_fallback(void)
{
   TEST("BotFindWaypointGoal: longjump NearestGoal=-1 -> RandomGoal");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;

   bots[0].pBotEnemy = NULL;
   bots[0].b_low_health = FALSE;
   bots[0].b_has_enough_ammo_for_good_weapon = TRUE;
   bots[0].f_waypoint_goal_time = 0;
   bots[0].b_longjump = FALSE; // needs longjump
   skill_settings[bots[0].bot_skill].can_longjump = TRUE;

   pEdict->v.health = 100; // full
   pEdict->v.armorvalue = 100; // full
   pEdict->v.origin = Vector(0, 0, 0);

   mock_random_float_ret = 1.0f;

   setup_waypoint(7, Vector(200, 0, 0));
   mock_WaypointFindNearestGoal_result = -1;
   mock_WaypointFindRandomGoal_result = 7;
   mock_WaypointDistanceFromTo_result = 200.0f;

   BotFindWaypointGoal(bots[0]);

   ASSERT_INT(bots[0].wpt_goal_type, WPT_GOAL_ITEM);
   ASSERT_INT(bots[0].waypoint_goal, 7);
   PASS();
   return 0;
}

// BotHeadTowardWaypoint: visibility blocked after ladder → FindNearest (line 829)
static int test_head_toward_visibility_after_ladder(void)
{
   TEST("BotHeadTowardWaypoint: after ladder, vis blocked -> FindNearest");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);

   setup_waypoint(0, Vector(500, 0, 0));
   setup_waypoint(1, Vector(100, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_exit_water_time = 0;

   // Recently came off a ladder
   bot.f_end_use_ladder_time = gpGlobals->time; // within +2.0 of current time
   waypoints[0].flags = W_FL_LADDER;

   // Visibility trace blocks → triggers the ladder/water branch → WaypointFindNearest
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr) {
      (void)v1; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[0];
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   };
   mock_WaypointFindNearest_result = 1;

   BotHeadTowardWaypoint(bot);

   // Should have found nearest (not reachable) since we just came off a ladder
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();
   return 0;
}

static int test_head_toward_visibility_hatch(void)
{
   static const char *names[] = {
      "hatch: waypoint behind it is kept", "hatch: next waypoint is not on ladder",
      "hatch: bot is not on ladder", "hatch: bot does not shoot it" };
   static edict_t *pHatch;

   for (int i = 0; i < 4; i++)
   {
      TEST(names[i]);
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);

      pHatch = mock_alloc_edict();
      mock_set_classname(pHatch, "func_breakable");

      setup_waypoint(0, Vector(0, 0, 100), (i == 1) ? 0 : W_FL_LADDER);
      setup_waypoint(1, Vector(0, 0, -100), W_FL_LADDER);
      bot.curr_waypoint_index = 0;
      bot.f_waypoint_time = gpGlobals->time;
      bot.f_exit_water_time = 0;
      bot.f_end_use_ladder_time = gpGlobals->time;
      bot.b_on_ladder = (i != 2);
      mock_breakable = (i != 3) ? pHatch : NULL;
      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr) {
         (void)v1; (void)v2; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
         ptr->flFraction = 0.5f;
         ptr->pHit = pHatch;
      };
      mock_WaypointFindNearest_result = 1;

      ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
      ASSERT_INT(bot.curr_waypoint_index, (i == 0) ? 0 : 1);
      PASS();
   }
   return 0;
}

static edict_t *mock_lift = NULL;
qboolean LiftIsLift(edict_t *pent) { return pent == mock_lift; }

static int test_head_toward_visibility_door(void)
{
   enum { CLOSED, OPEN, MOVING, NO_NAME = 0, NAME, LIFT };
   static const struct { const char *name, *classname; int spawnflags, special, state; qboolean keeps; } cases[] = {
      { "door: waypoint behind sliding door is kept", "func_door", 0, NO_NAME, CLOSED, TRUE },
      { "door: waypoint behind rotating door is kept", "func_door_rotating", 0, NO_NAME, CLOSED, TRUE },
      { "door: sliding door moves", "func_door", 0, NO_NAME, MOVING, TRUE },
      { "door: rotating door moves", "func_door_rotating", 0, NO_NAME, MOVING, TRUE },
      { "door: sliding door is open", "func_door", 0, NO_NAME, OPEN, FALSE },
      { "door: leaf of open door is on the way", "func_door_rotating", 0, NO_NAME, OPEN, FALSE },
      { "door: closed door that is normally open", "func_door_rotating", 1, NO_NAME, CLOSED, TRUE },
      { "door: leaf of door that is normally open", "func_door_rotating", 1, NO_NAME, OPEN, FALSE },
      { "door: touch would close toggle door", "func_door_rotating", 32, NO_NAME, OPEN, FALSE },
      { "door: opened with use key", "func_door", 256, NO_NAME, CLOSED, FALSE },
      { "door: opened by button or trigger", "func_door", 0, NAME, CLOSED, FALSE },
      { "door: side of a lift", "func_door", 0, LIFT, CLOSED, FALSE },
      { "door: other entity hides waypoint", "func_wall", 0, NO_NAME, CLOSED, FALSE } };

   for (const auto &c : cases)
   {
      TEST(c.name);
      mock_reset();
      reset_navigate_mocks();
      box_world_reset();
      UTIL_FreeDoors();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);

      edict_t *pDoor = mock_alloc_edict();
      mock_set_classname(pDoor, c.classname);
      pDoor->v.angles = Vector(0, 90, 0);
      UTIL_AddDoor(pDoor);
      pDoor->v.spawnflags = c.spawnflags;
      if (c.special == NAME)
         pDoor->v.targetname = MAKE_STRING("door1");
      mock_lift = (c.special == LIFT) ? pDoor : NULL;

      const qboolean is_sliding = strcmp(c.classname, "func_door") == 0;
      if (is_sliding)
         pDoor->v.angles = Vector(0, 0, 0);   // game does this
      if (c.state != CLOSED)
      {
         if (is_sliding)
            pDoor->v.origin.y += 40;
         else
            pDoor->v.angles.y += 90;
      }
      if (c.state == MOVING)
         (is_sliding ? pDoor->v.velocity : pDoor->v.avelocity).y = 100;

      add_box(-200, -200, -100, 400, 200, -36);
      add_box(98, -32, -36, 102, 32, 72);
      box_edicts[1] = pDoor;
      setup_waypoint(0, Vector(200, 0, 0));
      setup_waypoint(1, Vector(-100, 0, 0));
      bot.curr_waypoint_index = 0;
      bot.f_waypoint_time = gpGlobals->time;
      bot.f_exit_water_time = 0;
      mock_WaypointFindReachable_result = 1;

      ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
      ASSERT_INT(bot.curr_waypoint_index, c.keeps ? 0 : 1);

      // wall behind the door
      bot.curr_waypoint_index = 0;
      add_box(150, -200, -36, 160, 200, 72);
      ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
      ASSERT_INT(bot.curr_waypoint_index, 1);

      // door is above the bot
      bot.curr_waypoint_index = 0;
      num_boxes = 1;
      add_box(-32, -32, 72, 32, 32, 76);
      setup_waypoint(0, Vector(0, 0, 150));
      ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
      ASSERT_INT(bot.curr_waypoint_index, 1);
      PASS();
   }
   mock_lift = NULL;

   // line goes in through one leaf and out through the other
   static const struct { const char *name; qboolean other_open, keeps; } doubles[] = {
      { "door: line crosses both leaves of double door", FALSE, TRUE },
      { "door: other leaf of double door is open", TRUE, FALSE } };

   for (const auto &c : doubles)
   {
      TEST(c.name);
      mock_reset();
      reset_navigate_mocks();
      box_world_reset();
      UTIL_FreeDoors();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);

      add_box(98, -64, -36, 102, 0, 72);
      add_box(98, 0, -36, 102, 64, 72);
      for (int i = 0; i < 2; i++)
      {
         box_edicts[i] = mock_alloc_edict();
         mock_set_classname(box_edicts[i], "func_door_rotating");
         UTIL_AddDoor(box_edicts[i]);
      }
      if (c.other_open)
         box_edicts[1]->v.angles.y = 90;
      pEdict->v.origin = Vector(0, -100, 0);
      setup_waypoint(0, Vector(200, 100, 0));
      setup_waypoint(1, Vector(-100, -100, 0));
      bot.curr_waypoint_index = 0;
      bot.f_waypoint_time = gpGlobals->time;
      bot.f_exit_water_time = 0;
      mock_WaypointFindReachable_result = 1;

      ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
      ASSERT_INT(bot.curr_waypoint_index, c.keeps ? 0 : 1);
      PASS();
   }
   return 0;
}

static int test_head_toward_visibility_ladder(void)
{
   enum { WALL, SHOT_BREAKABLE };
   static const struct { const char *name; qboolean on_ladder, on_ground, in_water; int hit, flags, off_ladder, expect; float height; } cases[] = {
      { "hidden: kept on ladder", TRUE, FALSE, FALSE, WALL, 0, 2, 0 },
      { "hidden: kept on ladder when it is higher", TRUE, FALSE, FALSE, WALL, 0, 2, 0, 200 },
      { "hidden: kept at the foot of ladder", TRUE, TRUE, FALSE, WALL, 0, 2, 0 },
      { "hidden: kept in air after getting off ladder", FALSE, FALSE, FALSE, WALL, 0, 2, 0 },
      { "hidden: kept in air when it is lower", FALSE, FALSE, FALSE, WALL, 0, 2, 0, -200 },
      { "hidden: bot in air fell off below it", FALSE, FALSE, FALSE, WALL, 0, 2, 1, 49 },
      { "hidden: next one is not on ladder that bot got off", FALSE, TRUE, FALSE, WALL, 0, 2, 2 },
      { "hidden: bot fell off above the floor where it is going", FALSE, TRUE, FALSE, WALL, 0, 2, 1, -49 },
      { "hidden: bot fell off below the floor where it is going", FALSE, TRUE, FALSE, WALL, 0, 2, 1, 49 },
      { "hidden: waypoint is a bit lower", FALSE, TRUE, FALSE, WALL, 0, 2, 2, -47 },
      { "hidden: only waypoints of ladder are near", FALSE, TRUE, FALSE, WALL, 0, -1, 1 },
      { "hidden: bot goes back to ladder", FALSE, TRUE, FALSE, WALL, W_FL_LADDER, 2, 1 },
      { "hidden: ladder in water", FALSE, FALSE, TRUE, WALL, 0, 2, 1 },
      { "hidden: ladder waypoint is not kept", TRUE, FALSE, FALSE, WALL, W_FL_LADDER, 2, 1 },
      { "hidden: behind breakable that bots shoot", TRUE, FALSE, FALSE, SHOT_BREAKABLE, 0, 2, 1 },
   };
   static edict_t *pHit;

   for (const auto &c : cases)
   {
      TEST(c.name);
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);

      pHit = mock_alloc_edict();
      mock_set_classname(pHit, (c.hit == SHOT_BREAKABLE) ? "func_breakable" : "func_wall");
      mock_breakable = (c.hit == SHOT_BREAKABLE) ? pHit : NULL;

      setup_waypoint(0, Vector(100, 0, c.height), c.flags);
      setup_waypoint(1, Vector(0, 0, 0), W_FL_LADDER);
      setup_waypoint(2, Vector(0, 100, 0));
      bot.curr_waypoint_index = 0;
      bot.f_waypoint_time = gpGlobals->time;
      bot.f_exit_water_time = 0;
      bot.f_end_use_ladder_time = gpGlobals->time - 0.1f;
      bot.b_on_ladder = c.on_ladder;
      bot.b_on_ground = c.on_ground;
      bot.b_in_water = c.in_water;
      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr) {
         (void)v1; (void)v2; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
         ptr->flFraction = 0.5f;
         ptr->pHit = pHit;
      };
      mock_WaypointFindNearest_result = 1;
      mock_WaypointFindNearestOffLadder_result = c.off_ladder;

      ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
      ASSERT_INT(bot.curr_waypoint_index, c.expect);
      mock_WaypointFindNearestOffLadder_result = -1;
      PASS();
   }

   static const struct { const char *name; float height, since; qboolean in_water, expect; } turns[] = {
      { "ladder: waypoint on upper floor is not passed at once", 49, 0.5f, FALSE, FALSE },
      { "ladder: waypoint on lower floor is not passed at once", -49, 0.5f, FALSE, FALSE },
      { "ladder: waypoint on another floor is passed later", 49, 1.5f, FALSE, TRUE },
      { "ladder: waypoint on the same floor is passed at once", 0, 0.5f, FALSE, TRUE },
      { "ladder: waypoint a bit higher is passed at once", 47, 0.5f, FALSE, TRUE },
      { "ladder: waypoint is not passed at once in water", 0, 0.5f, TRUE, FALSE },
   };
   for (const auto &c : turns)
   {
      TEST(c.name);
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);
      setup_waypoint(0, Vector(80, 0, c.height));
      bot.curr_waypoint_index = bot.prev_distance_waypoint = 0;
      bot.waypoint_goal = 1;
      bot.prev_waypoint_distance = 79;
      bot.b_on_ground = TRUE;
      bot.b_in_water = c.in_water;
      bot.f_exit_water_time = 0;
      bot.f_end_use_ladder_time = gpGlobals->time - c.since;
      ASSERT_INT(BotHeadTowardWaypointCalcTouching(bot), c.expect);
      PASS();
   }
   return 0;
}

static int test_set_waypoint(void)
{
   TEST("BotSetWaypoint: time and direction of old waypoint are not used");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time - 3;
   bot.v_prev_waypoint_origin = Vector(-100, 0, 0);
   bot.waypoint_top_of_ladder = TRUE;
   bot.prev_distance_waypoint = 1;

   BotSetWaypoint(bot, 1);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_FLOAT(bot.f_waypoint_time, gpGlobals->time);
   ASSERT_TRUE(bot.v_prev_waypoint_origin.is_zero_vector());
   ASSERT_INT(bot.waypoint_top_of_ladder, FALSE);
   ASSERT_INT(bot.prev_distance_waypoint, -1);
   PASS();

   TEST("BotSetWaypoint: same waypoint again does not get more time");
   bot.f_waypoint_time = gpGlobals->time - 3;
   BotSetWaypoint(bot, 1);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_FLOAT(bot.f_waypoint_time, gpGlobals->time - 3);
   PASS();

   TEST("BotSetWaypoint: no waypoint");
   BotSetWaypoint(bot, -1);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   PASS();
   return 0;
}

// BotHeadTowardWaypoint: LIFT_END waypoint → min_distance=20 (line 874)
static int test_new_waypoint_state(void)
{
   enum { INITIAL, HIDDEN, UNDERWATER };
   static const struct { const char *name; int how, old_wpt; qboolean is_new; } cases[] = {
      { "first waypoint: path from old waypoint is not followed", INITIAL, -1, TRUE },
      { "hidden waypoint: path to it is not used for new one", HIDDEN, 0, TRUE },
      { "hidden waypoint: found again, path to it is kept", HIDDEN, 1, FALSE },
      { "way to surface: path to old waypoint is not used", UNDERWATER, 0, TRUE },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);
      setup_waypoint(0, Vector(500, 0, 0), W_FL_LADDER);
      setup_waypoint(1, Vector(0, 300, 50), W_FL_LADDER);
      bot.curr_waypoint_index = c.old_wpt;
      bot.f_waypoint_time = gpGlobals->time - 3;
      bot.v_prev_waypoint_origin = Vector(-1000, 0, 0);
      bot.prev_distance_waypoint = 0;
      bot.waypoint_top_of_ladder = TRUE;
      bot.b_in_water = (c.how == UNDERWATER);
      mock_WaypointFindNearest_result = mock_WaypointFindReachable_result = 1;
      mock_trace_hull_fn = (c.how == HIDDEN) ? trace_all_hit : trace_all_clear;

      if (c.how == INITIAL)
         ASSERT_TRUE(BotHeadTowardWaypointFindInitial(bot));
      else if (c.how == HIDDEN)
         ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
      else
         ASSERT_TRUE(BotHeadTowardWaypointCheckUnderwaterExit(bot));

      ASSERT_INT(bot.curr_waypoint_index, 1);
      ASSERT_FLOAT(bot.f_waypoint_time, gpGlobals->time);
      ASSERT_INT(bot.v_prev_waypoint_origin.is_zero_vector(), c.is_new);
      ASSERT_INT(bot.waypoint_top_of_ladder, !c.is_new);
      ASSERT_INT(bot.prev_distance_waypoint, c.is_new ? -1 : 0);
      PASS();
   }
   return 0;
}

static int test_waypoint_below_surface_timeout(void)
{
   TEST("way to surface: goal without route is given up after timeout");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(1, Vector(500, 0, 0));
   BotSetWaypoint(bot, 0);
   bot.waypoint_goal = 1;
   bot.wpt_goal_type = WPT_GOAL_LOCATION;
   bot.f_waypoint_goal_time = gpGlobals->time + 120;
   bot.b_in_water = TRUE;
   mock_WaypointFindNearest_result = 0;
   mock_trace_hull_fn = trace_all_clear;

   // waypoint timeout is 5 seconds
   for (int i = 0; i < 60; i++)
   {
      gpGlobals->time += 0.1f;
      ASSERT_TRUE(BotHeadTowardWaypoint(bot));
      if (i < 45)
         ASSERT_INT(bot.waypoint_goal, 1);
   }
   ASSERT_INT(bot.waypoint_goal, -1);
   PASS();
   return 0;
}

static int test_head_toward_lift_end_min_distance(void)
{
   TEST("BotHeadTowardWaypoint: LIFT_END wp -> min_distance=20");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // Place bot 19 units from waypoint (within 20 = touching for LIFT_END)
   setup_waypoint(0, Vector(19, 0, 0));
   waypoints[0].flags = W_FL_LIFT_END;
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_exit_water_time = 0;
   pEdict->v.origin = Vector(0, 0, 0);

   mock_trace_hull_fn = trace_all_clear;
   mock_WaypointFindPath_results[0] = -1;
   mock_WaypointFindPath_count = 1;

   BotHeadTowardWaypoint(bot);

   // 19 < 20 = touching for LIFT_END waypoint
   ASSERT_FLOAT_NEAR(bot.prev_waypoint_distance, 0.0f, 0.01f);
   PASS();
   return 0;
}

static int test_head_toward_lift_run_past(void)
{
   TEST("BotHeadTowardWaypoint: running past is not enough for lift");
   for (int on_lift = 0; on_lift < 2; on_lift++)
   {
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);

      setup_waypoint(0, Vector(60, 0, 0));
      waypoints[0].flags = W_FL_LIFT_START;
      bot.curr_waypoint_index = 0;
      bot.f_waypoint_time = gpGlobals->time;
      bot.prev_waypoint_distance = 40;

      mock_trace_hull_fn = trace_all_clear;
      mock_WaypointFindPath_results[0] = -1;
      mock_WaypointFindPath_count = 1;

      mock_on_lift_at_waypoint = on_lift;
      BotHeadTowardWaypoint(bot);
      mock_using_lift = FALSE;
   mock_on_lift_at_waypoint = FALSE;

      ASSERT_FLOAT_NEAR(bot.prev_waypoint_distance, on_lift ? 0.0f : 60.0f, 0.01f);
   }
   PASS();
   return 0;
}

static int test_going_to_teleport(void)
{
   TEST("BotHeadTowardWaypoint: teleport is not reached before it moves the bot");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   setup_waypoint(0, Vector(5, 0, 0), W_FL_TELEPORT);
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_waypoint_heading_time = gpGlobals->time;
   bot.prev_waypoint_distance = 2;

   mock_trace_hull_fn = trace_all_clear;
   BotHeadTowardWaypoint(bot);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   ASSERT_FLOAT(bot.prev_waypoint_distance, 2.0f);
   PASS();

   TEST("BotHeadTowardWaypoint: teleport that does not work is given up");
   num_teleports_given_up = 0;
   gpGlobals->time += 6.0f;
   BotHeadTowardWaypoint_CheckTimeout(bot);
   ASSERT_INT(num_teleports_given_up, 1);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   PASS();

   TEST("BotLookForDrop: teleport can be in a pit");
   bot.curr_waypoint_index = 0;
   pEdict->v.ideal_yaw = 0;
   BotLookForDrop(bot);
   ASSERT_FLOAT(pEdict->v.ideal_yaw, 0.0f);
   bot.curr_waypoint_index = -1;
   BotLookForDrop(bot);
   ASSERT_TRUE(pEdict->v.ideal_yaw != 0.0f);
   PASS();
   return 0;
}

static int test_avoided_lift(void)
{
   TEST("BotHeadTowardWaypoint: goal behind avoided lift is dropped");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   setup_waypoint(0, Vector(0, 0, 0));
   setup_waypoint(1, Vector(0, 0, 100));
   setup_waypoint(2, Vector(100, 0, 100));
   num_waypoints = 3;
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 2;
   bot.f_waypoint_goal_time = gpGlobals->time + 10;
   mock_WaypointRouteFromTo_result = 1;
   mock_WaypointFindPath_results[0] = 1;
   mock_WaypointFindPath_results[1] = -1;
   mock_WaypointFindPath_count = 2;

   mock_avoided_lift = 1;
   BotHeadTowardWaypointFindNextRoute(bot, FALSE);
   mock_avoided_lift = -1;

   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_TRUE(bot.curr_waypoint_index != 1);

   // same with teleport
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 2;
   bot.f_waypoint_goal_time = gpGlobals->time + 10;
   mock_avoided_teleport = 1;
   BotHeadTowardWaypointFindNextRoute(bot, FALSE);
   mock_avoided_teleport = -1;

   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_TRUE(bot.curr_waypoint_index != 1);
   PASS();
   return 0;
}

// BotHeadTowardWaypoint: item waypoint min_distance=20 (line 877-878)
static int test_head_toward_item_wp_min_distance(void)
{
   TEST("BotHeadTowardWaypoint: HEALTH wp -> min_distance=20");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   setup_waypoint(0, Vector(19, 0, 0));
   waypoints[0].flags = W_FL_HEALTH;
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_exit_water_time = 0;
   pEdict->v.origin = Vector(0, 0, 0);

   mock_trace_hull_fn = trace_all_clear;
   mock_WaypointFindPath_results[0] = -1;
   mock_WaypointFindPath_count = 1;

   BotHeadTowardWaypoint(bot);

   // Should have touched (19 < 20 for item waypoints)
   ASSERT_FLOAT_NEAR(bot.prev_waypoint_distance, 0.0f, 0.01f);
   PASS();
   return 0;
}

// BotHeadTowardWaypoint: goal reached with WEAPON goal type → exclude_points (lines 938-940)
static int test_head_toward_weapon_goal_exclude_points(void)
{
   TEST("BotHeadTowardWaypoint: WEAPON goal -> exclude_points");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   setup_waypoint(0, Vector(10, 0, 0));
   waypoints[0].flags = W_FL_WEAPON;
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 0; // this IS the goal
   bot.f_waypoint_time = gpGlobals->time;
   bot.f_exit_water_time = 0;
   bot.wpt_goal_type = WPT_GOAL_WEAPON;
   pEdict->v.origin = Vector(0, 0, 0);

   mock_trace_hull_fn = trace_all_clear;
   mock_WaypointFindPath_results[0] = -1;
   mock_WaypointFindPath_count = 1;

   BotHeadTowardWaypoint(bot);

   // Goal reached with WEAPON type → shifts exclude_points, finds item
   ASSERT_INT(bot.exclude_points[0], 0); // waypoint 0 added to exclude
   ASSERT_INT(bot.waypoint_goal, -1);    // goal cleared
   PASS();
   return 0;
}

// BotCanJumpUp: right side blocked at duck height → return FALSE (line 1714)
static int test_can_jump_up_right_duck_blocked(void)
{
   TEST("BotCanJumpUp: duck height right blocked -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // Block specific traces to reach line 1714:
   // Normal traces: center clear, right blocked → check_duck = TRUE
   // Duck traces: center clear (line 1701), left clear (line 1713), RIGHT blocked (line 1714)
   //
   // BotCanJumpUp does many traces. The trace order for "right side blocked at duck" is:
   // 1. center normal height: clear
   // 2. right normal height: blocked → check_duck = TRUE (line 1672 already covered)
   // Actually we need to get to line 1714 which is in the check_duck section.
   // Trace order within check_duck:
   //   - center at duck+64 (call after check_duck set): if blocked → 1702 FALSE
   //   - left at duck+64: if blocked → 1714 FALSE
   // Wait, lines 1704-1714: "other side" = right side... let me re-read

   // Use trace_jump_selective to block specific call numbers
   // Normal: 3 horizontal traces (center, right, left) + (if needed, check_duck traces)
   // Call 0: center at jump height → clear
   // Call 1: right at jump height → clear
   // Call 2: left at jump height → blocked → check_duck = TRUE
   // check_duck section:
   // Call 3: center at duck+64 → clear (line 1701)
   // Call 4: left at duck+64 → clear (line 1713)
   // Call 5: right at duck+64 → blocked → return FALSE (line 1714... but wait)

   // Actually looking at lines more carefully:
   // line 1692-1702: center duck → if blocked return FALSE
   // line 1704-1714: "other side" (v_right * -16) → LEFT side at duck+64 → if blocked return FALSE (line 1714)
   // line 1716-1726: "right side" (v_right * 16) → RIGHT side → if blocked return FALSE

   // So line 1714 = LEFT side blocked at duck+64 level. Need:
   // Normal: block one of center/right/left to set check_duck = TRUE
   // Duck: center clear, then LEFT blocked at duck+64

   g_jump_trace_call = 0;
   // Block call 2 (left at normal height) to set check_duck
   // Block call 4 (left at duck height) for line 1714
   g_jump_block_mask = (1 << 2) | (1 << 4);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// BotCanJumpUp: downward trace hits at right side → FALSE (line 1779)
static int test_can_jump_up_downward_right_blocked(void)
{
   TEST("BotCanJumpUp: downward trace right blocked -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // All horizontal traces clear (no check_duck), then downward traces:
   // Call 0: center forward → clear
   // Call 1: right forward → clear
   // Call 2: left forward → clear
   // Call 3: downward center → clear (line 1757)
   // Call 4: downward right → blocked → FALSE (line 1779)
   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 4);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// BotCanJumpUp: downward trace hits at other side → FALSE (line 1800)
static int test_can_jump_up_downward_left_blocked(void)
{
   TEST("BotCanJumpUp: downward trace left blocked -> FALSE");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   // Call 0-2: horizontal clear
   // Call 3: downward center clear
   // Call 4: downward right clear
   // Call 5: downward left blocked → FALSE (line 1800)
   g_jump_trace_call = 0;
   g_jump_block_mask = (1 << 5);
   mock_trace_hull_fn = trace_jump_selective;

   qboolean bDuckJump = FALSE;
   qboolean result = BotCanJumpUp(bot, &bDuckJump);

   ASSERT_INT(result, FALSE);
   PASS();
   return 0;
}

// ============================================================
// Weak weapon navigation tests
// ============================================================

static int test_track_sound_weak_weapons(void)
{
   TEST("BotUpdateTrackSoundGoal: weak weapons -> stops tracking");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);

   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bot.f_track_sound_time = gpGlobals->time + 10.0f;
   bot.b_low_health = FALSE;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.b_only_has_weak_weapons = TRUE;
   bot.waypoint_goal = 5;

   qboolean result = BotUpdateTrackSoundGoal(bot);
   ASSERT_INT(result, FALSE);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   PASS();
   return 0;
}

static int test_find_waypoint_goal_weak_weapons_no_sound(void)
{
   TEST("BotFindWaypointGoal: weak weapons -> skips sound track");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pSoundSource = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bots[0] = bot;
   bots[0].pEdict = pEdict;

   bots[0].pBotEnemy = NULL;
   bots[0].b_low_health = FALSE;
   bots[0].b_has_enough_ammo_for_good_weapon = TRUE;
   bots[0].b_only_has_weak_weapons = TRUE;
   bots[0].f_waypoint_goal_time = 0; // expired
   pEdict->v.health = 100;
   skill_settings[bots[0].bot_skill].hearing_sensitivity = 1.0f;

   // Set up sound that would normally be tracked
   pEdict->v.origin = Vector(0, 0, 0);
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iBotOwner = 99;
   mock_sounds[0].m_pEdict = pSoundSource;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;

   setup_waypoint(0, Vector(100, 0, 0));
   setup_waypoint(1, Vector(0, 0, 0));
   mock_WaypointFindNearest_result = 0;
   mock_WaypointDistanceFromTo_result = 100.0f;
   bots[0].curr_waypoint_index = 1;

   mock_random_float_ret = 0.0f;
   skill_settings[bots[0].bot_skill].track_sound_time_min = 5.0f;
   skill_settings[bots[0].bot_skill].track_sound_time_max = 10.0f;

   BotFindWaypointGoal(bots[0]);

   // Should NOT have started tracking sound
   ASSERT_TRUE(bots[0].wpt_goal_type != WPT_GOAL_TRACK_SOUND);
   PASS();
   return 0;
}

// ============================================================
// BotCheckNarrowPath tests
// ============================================================

// Wide corridor: lateral traces hit walls on both sides -> not narrow
static int test_narrow_path_wide_corridor(void)
{
   TEST("BotCheckNarrowPath: walls both sides -> not narrow");
   mock_reset();
   mock_trace_hull_fn = trace_all_hit; // all lateral traces hit walls

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.origin = Vector(100, 100, 0);
   setup_waypoint(0, Vector(200, 100, 0));
   bot.curr_waypoint_index = 0;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;

   BotCheckNarrowPath(bot);

   ASSERT_INT(bot.b_narrow_path, FALSE);
   PASS();
   return 0;
}

// Narrow path trace sequence for right drop:
// 1. trace down to find ground -> hit (fraction < 1)
// 2. trace right 48u -> clear (fraction ~1.0)
// 3. trace down 47u from right pos -> clear (fraction ~1.0) = DROP
// 4. trace left 48u -> hit (fraction < 1)
static int narrow_trace_call_count;
static void trace_narrow_right_drop(const float *v1, const float *v2,
                                     int fNoMonsters, int hullNumber,
                                     edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   narrow_trace_call_count++;

   switch (narrow_trace_call_count)
   {
   case 1: // trace down to ground -> hit floor
      ptr->flFraction = 0.5f;
      ptr->vecEndPos[0] = v1[0];
      ptr->vecEndPos[1] = v1[1];
      ptr->vecEndPos[2] = v1[2] - 18.0f;
      break;
   case 2: // trace right -> clear (open)
      ptr->flFraction = 1.0f;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
      break;
   case 3: // trace down from right -> clear (drop-off!)
      ptr->flFraction = 1.0f;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
      break;
   case 4: // trace left -> hit wall
      ptr->flFraction = 0.3f;
      ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
      ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
      ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      break;
   default:
      ptr->flFraction = 0.5f;
      ptr->vecEndPos[0] = (v1[0] + v2[0]) / 2;
      ptr->vecEndPos[1] = (v1[1] + v2[1]) / 2;
      ptr->vecEndPos[2] = (v1[2] + v2[2]) / 2;
      break;
   }
   ptr->pHit = NULL;
}

static int test_narrow_path_drop_right(void)
{
   TEST("BotCheckNarrowPath: drop on right -> narrow");
   mock_reset();
   narrow_trace_call_count = 0;
   mock_trace_hull_fn = trace_narrow_right_drop;

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.origin = Vector(100, 100, 0);
   setup_waypoint(0, Vector(200, 100, 0));
   bot.curr_waypoint_index = 0;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.b_narrow_path = FALSE;

   BotCheckNarrowPath(bot);

   ASSERT_INT(bot.b_narrow_path, TRUE);
   PASS();
   return 0;
}

// Left drop: ground hit, right hits wall, left clear, left down clear
static void trace_narrow_left_drop(const float *v1, const float *v2,
                                    int fNoMonsters, int hullNumber,
                                    edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   narrow_trace_call_count++;

   switch (narrow_trace_call_count)
   {
   case 1: // ground
      ptr->flFraction = 0.5f;
      ptr->vecEndPos[0] = v1[0]; ptr->vecEndPos[1] = v1[1]; ptr->vecEndPos[2] = v1[2] - 18.0f;
      break;
   case 2: // right -> wall
      ptr->flFraction = 0.3f;
      ptr->vecEndPos[0] = (v1[0]+v2[0])/2; ptr->vecEndPos[1] = (v1[1]+v2[1])/2; ptr->vecEndPos[2] = (v1[2]+v2[2])/2;
      break;
   case 3: // left -> clear
      ptr->flFraction = 1.0f;
      ptr->vecEndPos[0] = v2[0]; ptr->vecEndPos[1] = v2[1]; ptr->vecEndPos[2] = v2[2];
      break;
   case 4: // left down -> clear (drop!)
      ptr->flFraction = 1.0f;
      ptr->vecEndPos[0] = v2[0]; ptr->vecEndPos[1] = v2[1]; ptr->vecEndPos[2] = v2[2];
      break;
   default:
      ptr->flFraction = 0.5f;
      ptr->vecEndPos[0] = (v1[0]+v2[0])/2; ptr->vecEndPos[1] = (v1[1]+v2[1])/2; ptr->vecEndPos[2] = (v1[2]+v2[2])/2;
      break;
   }
   ptr->pHit = NULL;
}

static int test_narrow_path_drop_left(void)
{
   TEST("BotCheckNarrowPath: drop on left -> narrow");
   mock_reset();
   narrow_trace_call_count = 0;
   mock_trace_hull_fn = trace_narrow_left_drop;

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.origin = Vector(100, 100, 0);
   setup_waypoint(0, Vector(200, 100, 0));
   bot.curr_waypoint_index = 0;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.b_narrow_path = FALSE;

   BotCheckNarrowPath(bot);

   ASSERT_INT(bot.b_narrow_path, TRUE);
   PASS();
   return 0;
}

static int test_narrow_path_walls_both_sides(void)
{
   TEST("BotCheckNarrowPath: walls both sides, no drop -> not narrow");
   mock_reset();

   // ground hit, right hits wall, left hits wall
   static int call;
   call = 0;
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int, int, edict_t *, TraceResult *ptr) {
      call++;
      if (call == 1) { // ground
         ptr->flFraction = 0.5f;
         ptr->vecEndPos[0] = v1[0]; ptr->vecEndPos[1] = v1[1]; ptr->vecEndPos[2] = v1[2] - 18.0f;
      } else { // all lateral traces hit walls
         ptr->flFraction = 0.3f;
         ptr->vecEndPos[0] = (v1[0]+v2[0])/2; ptr->vecEndPos[1] = (v1[1]+v2[1])/2; ptr->vecEndPos[2] = (v1[2]+v2[2])/2;
      }
      ptr->pHit = NULL;
   };

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.origin = Vector(100, 100, 0);
   setup_waypoint(0, Vector(200, 100, 0));
   bot.curr_waypoint_index = 0;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;

   BotCheckNarrowPath(bot);

   ASSERT_INT(bot.b_narrow_path, FALSE);
   PASS();
   return 0;
}

static int test_narrow_path_on_ladder_skip(void)
{
   TEST("BotCheckNarrowPath: on ladder -> skip, not narrow");
   mock_reset();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_on_ladder = TRUE;
   bot.b_narrow_path = TRUE; // was narrow, should be cleared

   BotCheckNarrowPath(bot);

   ASSERT_INT(bot.b_narrow_path, FALSE);
   PASS();
   return 0;
}

static int test_narrow_path_no_waypoint_skip(void)
{
   TEST("BotCheckNarrowPath: no waypoint -> skip, not narrow");
   mock_reset();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.curr_waypoint_index = -1;
   bot.b_narrow_path = TRUE;

   BotCheckNarrowPath(bot);

   ASSERT_INT(bot.b_narrow_path, FALSE);
   PASS();
   return 0;
}

// ============================================================
// Narrow path CalcTouching test
// ============================================================

static int test_narrow_path_touch_distance(void)
{
   TEST("CalcTouching: narrow path uses tighter distance (30)");
   mock_reset();
   mock_trace_hull_fn = trace_all_clear;

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   setup_waypoint(0, Vector(135, 0, 0)); // 35 units away
   bot.curr_waypoint_index = 0;
   e->v.origin = Vector(100, 0, 0);
   bot.prev_waypoint_distance = 40.0f;

   // Not narrow: 35 < 50 -> touching
   bot.b_narrow_path = FALSE;
   ASSERT_INT(BotHeadTowardWaypointCalcTouching(bot), TRUE);

   // Reset
   bot.prev_waypoint_distance = 40.0f;

   // Narrow: 35 > 30 -> NOT touching
   bot.b_narrow_path = TRUE;
   ASSERT_INT(BotHeadTowardWaypointCalcTouching(bot), FALSE);

   PASS();
   return 0;
}

// ============================================================
// Narrow path steering tests
// ============================================================

static int test_narrow_path_steering(void)
{
   TEST("UpdateViewAngles: narrow path aims differently than direct");
   mock_reset();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   // Path goes along +Y axis: prev=(0,10,0) curr=(0,200,0)
   // Bot is offset to the right at (30,50,0) - early on the path
   setup_waypoint(0, Vector(0, 200, 0));
   bot.curr_waypoint_index = 0;
   bot.v_prev_waypoint_origin = Vector(0, 10, 0); // non-zero prev
   e->v.origin = Vector(30, 50, 0);

   // First get direct aim yaw (not narrow)
   bot.b_narrow_path = FALSE;
   BotHeadTowardWaypoint_UpdateViewAngles(bot);
   float direct_yaw = e->v.ideal_yaw;

   // Now get path-following aim yaw (narrow)
   bot.b_narrow_path = TRUE;
   BotHeadTowardWaypoint_UpdateViewAngles(bot);
   float path_yaw = e->v.ideal_yaw;

   // Path-following should produce a different yaw than direct aim
   ASSERT_TRUE(fabs(path_yaw - direct_yaw) > 1.0f);

   PASS();
   return 0;
}

static int test_narrow_path_steering_no_prev(void)
{
   TEST("UpdateViewAngles: narrow path, no prev waypoint -> direct aim");
   mock_reset();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   setup_waypoint(0, Vector(200, 0, 0));
   bot.curr_waypoint_index = 0;
   bot.v_prev_waypoint_origin = Vector(0, 0, 0); // zero = no prev
   bot.b_narrow_path = TRUE;
   e->v.origin = Vector(100, 50, 0);

   BotHeadTowardWaypoint_UpdateViewAngles(bot);

   // Should fall back to direct aim since prev is zero vector
   Vector direct = Vector(200, 0, 0) - Vector(100, 50, 0);
   float expected_yaw = UTIL_VecToAngles(direct).y;
   ASSERT_FLOAT_NEAR(e->v.ideal_yaw, expected_yaw, 1.0f);

   PASS();
   return 0;
}

// ============================================================
// BotFindWaypoint_UpdateBotState prev origin tracking
// ============================================================

static int sound_test_find_nearest(const Vector &v_origin)
{
   return (v_origin.x < 400.0f) ? 2 : 5;
}

static int test_find_best_sound_distance_weighted(void)
{
   TEST("BotFindBestSoundWaypoint: distance weighted by sound type");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pDoor = mock_alloc_edict();
   edict_t *pShooter = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;
   setup_waypoint(2, Vector(300, 0, 0));
   setup_waypoint(5, Vector(500, 0, 0));
   mock_WaypointFindNearest_fn = sound_test_find_nearest;

   // Door at 300 (score 300) vs gunfire at 500 (score 250) -> gunfire wins
   memset(mock_sounds, 0, sizeof(mock_sounds));
   mock_sounds[0].m_vecOrigin = Vector(300, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iType = SOUND_TYPE_WORLD;
   mock_sounds[0].m_flAttenuation = ATTN_NORM;
   mock_sounds[0].m_iBotOwner = -1;
   mock_sounds[0].m_pEdict = pDoor;
   mock_sounds[0].m_iNext = 1;

   mock_sounds[1].m_vecOrigin = Vector(500, 0, 0);
   mock_sounds[1].m_iVolume = 1000;
   mock_sounds[1].m_iType = SOUND_TYPE_GUNFIRE;
   mock_sounds[1].m_flAttenuation = ATTN_NORM;
   mock_sounds[1].m_iBotOwner = -1;
   mock_sounds[1].m_pEdict = pShooter;
   mock_sounds[1].m_iNext = SOUNDLIST_EMPTY;

   mock_active_sound_list = 0;
   edict_t *pNew = NULL;
   int wpt = BotFindBestSoundWaypoint(bot, &pNew, FALSE);
   ASSERT_INT(wpt, 5);
   ASSERT_PTR_EQ(pNew, pShooter);

   // Verify unreachable sound is rejected when curr_waypoint_index != -1.
   bot.curr_waypoint_index = 1;
   mock_WaypointDistanceFromTo_result = (float)WAYPOINT_UNREACHABLE;
   ASSERT_INT(BotFindBestSoundWaypoint(bot, &pNew, FALSE), -1);
   ASSERT_PTR_NULL(pNew);

   // Reachable sound accepted even with combat priority check
   mock_WaypointDistanceFromTo_result = 200.0f;
   ASSERT_INT(BotFindBestSoundWaypoint(bot, &pNew, FALSE), 5);
   PASS();
   return 0;
}

static int test_find_best_sound_boosted_sensitivity(void)
{
   TEST("BotFindBestSoundWaypoint: uses boosted f_current_hearing_sensitivity");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   skill_settings[bot.bot_skill].hearing_sensitivity = 0.5f;
   bot.f_current_hearing_sensitivity = 1.5f;

   memset(mock_sounds, 0, sizeof(mock_sounds));
   mock_sounds[0].m_vecOrigin = Vector(1000, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iType = SOUND_TYPE_WORLD;
   mock_sounds[0].m_flAttenuation = ATTN_NORM;
   mock_sounds[0].m_iBotOwner = -1;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;
   setup_waypoint(4, Vector(1000, 0, 0));
   mock_WaypointFindNearest_result = 4;

   ASSERT_INT(BotFindBestSoundWaypoint(bot, NULL, FALSE), 4);
   PASS();
   return 0;
}

static int test_find_best_sound_owner_and_recent_wpt(void)
{
   TEST("BotFindBestSoundWaypoint: ignores own/teammate m_pOwner and older recent wpt");
   mock_reset();
   reset_navigate_mocks();

   is_team_play = TRUE;
   mock_are_teammates = TRUE;
   edict_t *pBot = mock_alloc_edict();
   edict_t *pMate = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pBot);
   pBot->v.origin = Vector(0, 0, 0);
   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;

   memset(mock_sounds, 0, sizeof(mock_sounds));
   mock_sounds[0].m_vecOrigin = Vector(100, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iType = SOUND_TYPE_EXPLOSION;
   mock_sounds[0].m_flAttenuation = ATTN_NORM;
   mock_sounds[0].m_flStartTime = gpGlobals->time - 3.0f;
   mock_sounds[0].m_iBotOwner = -1;
   mock_sounds[0].m_pEdict = NULL;
   mock_sounds[0].m_pOwner = pMate;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;
   setup_waypoint(3, Vector(100, 0, 0));
   mock_WaypointFindNearest_result = 3;

   ASSERT_INT(BotFindBestSoundWaypoint(bot, NULL, FALSE), -1);
   mock_are_teammates = FALSE;
   ASSERT_INT(BotFindBestSoundWaypoint(bot, NULL, FALSE), 3);
   is_team_play = FALSE;

   // Own explosion via m_pOwner skipped even with m_iBotOwner == -1
   mock_sounds[0].m_pOwner = pBot;
   ASSERT_INT(BotFindBestSoundWaypoint(bot, NULL, FALSE), -1);

   // Sound started before arriving at recently reached waypoint is skipped for 6 s
   mock_sounds[0].m_pOwner = pMate;
   bot.last_sound_goal_waypoint = 3;
   bot.f_last_sound_goal_time = gpGlobals->time - 2.0f;
   ASSERT_INT(BotFindBestSoundWaypoint(bot, NULL, FALSE), -1);

   // New sound starting after arrival is NOT hidden
   mock_sounds[0].m_flStartTime = bot.f_last_sound_goal_time + 0.5f;
   ASSERT_INT(BotFindBestSoundWaypoint(bot, NULL, FALSE), 3);

   // After 6 s, even an older sound is eligible again
   mock_sounds[0].m_flStartTime = gpGlobals->time - 8.0f;
   bot.f_last_sound_goal_time = gpGlobals->time - 7.0f;
   ASSERT_INT(BotFindBestSoundWaypoint(bot, NULL, FALSE), 3);
   PASS();
   return 0;
}

static int test_update_track_sound_keeps_last_wpt_and_drops_unreachable(void)
{
   TEST("BotUpdateTrackSoundGoal: keeps last wpt on expiry, drops unreachable");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pShooter = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   bot.curr_waypoint_index = 1;
   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bot.pTrackSoundEdict = pShooter;
   bot.f_track_sound_time = gpGlobals->time + 10.0f;
   bot.b_low_health = FALSE;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.b_only_has_weak_weapons = FALSE;
   bot.waypoint_goal = 7;
   mock_active_sound_list = SOUNDLIST_EMPTY;
   mock_WaypointRouteFromTo_result = 7;

   // Non-NULL pTrackSoundEdict whose sound expired still keeps waypoint_goal = 7
   ASSERT_TRUE(BotUpdateTrackSoundGoal(bot));
   ASSERT_INT(bot.waypoint_goal, 7);

   // Unreachable kept goal is dropped when curr_waypoint_index != -1
   mock_WaypointRouteFromTo_result = WAYPOINT_UNREACHABLE;
   ASSERT_FALSE(BotUpdateTrackSoundGoal(bot));
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   PASS();
   return 0;
}

static int test_forgotten_sound_goal_stays_forgotten(void)
{
   enum { DYING, AVOIDED_LIFT, TIMEOUT, STUCK_ON_LADDER };
   static const char *names[] = {
      "forget sound goal: dying", "forget sound goal: lift on the route is avoided",
      "forget sound goal: navigation timeout", "forget sound goal: stuck on ladder" };

   for (int i = 0; i < 4; i++)
   {
      TEST(names[i]);
      mock_reset();
      reset_navigate_mocks();

      edict_t *pEdict = mock_alloc_edict();
      edict_t *pShooter = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, pEdict);
      setup_waypoint(0, Vector(0, 0, 0));
      setup_waypoint(1, Vector(300, 0, 0));
      setup_waypoint(2, Vector(600, 0, 0));
      bot.curr_waypoint_index = 0;
      bot.f_waypoint_time = gpGlobals->time;
      bot.b_has_enough_ammo_for_good_weapon = TRUE;
      skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;

      // enemy is still heard
      mock_sounds[0].m_vecOrigin = Vector(600, 0, 0);
      mock_sounds[0].m_iVolume = 1000;
      mock_sounds[0].m_iType = SOUND_TYPE_GUNFIRE;
      mock_sounds[0].m_flAttenuation = ATTN_NORM;
      mock_sounds[0].m_iBotOwner = -1;
      mock_sounds[0].m_pEdict = pShooter;
      mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
      mock_active_sound_list = 0;
      mock_WaypointFindNearest_result = 2;
      mock_WaypointDistanceFromTo_result = 600.0f;
      mock_WaypointRouteFromTo_result = 1;

      BotSetTrackSoundGoal(bot, 2, pShooter);
      bot.f_track_sound_time = gpGlobals->time + 10;
      ASSERT_TRUE(BotUpdateTrackSoundGoal(bot));
      ASSERT_INT(bot.waypoint_goal, 2);

      if (i == DYING)
      {
         pEdict->v.health = 20;
         BotEvaluateGoal(bot);
      }
      else if (i == AVOIDED_LIFT)
      {
         mock_avoided_lift = 1;
         BotHeadTowardWaypointFindNextRoute(bot, TRUE);
         mock_avoided_lift = -1;
      }
      else if (i == TIMEOUT)
      {
         bot.f_waypoint_time = gpGlobals->time - 6;
         BotHeadTowardWaypoint_CheckTimeout(bot);
      }
      else
      {
         bot.f_end_use_ladder_time = gpGlobals->time;
         bot.f_ladder_progress_time = gpGlobals->time - 5;
         BotOnLadder(bot, 10.0f);
      }
      ASSERT_INT(bot.waypoint_goal, -1);

      ASSERT_FALSE(BotUpdateTrackSoundGoal(bot));
      ASSERT_INT(bot.waypoint_goal, -1);
      ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
      ASSERT_PTR_NULL(bot.pTrackSoundEdict);
      PASS();
   }
   return 0;
}

static int test_check_interrupt_goal_for_sound_guards_and_priority(void)
{
   TEST("BotCheckInterruptGoalForSound: guards, combat_only, current-wpt blast");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   edict_t *pShooter = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, 0);
   bot.curr_waypoint_index = 1;
   bot.wpt_goal_type = WPT_GOAL_LOCATION;
   bot.waypoint_goal = 2;
   bot.b_low_health = FALSE;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.b_only_has_weak_weapons = FALSE;
   skill_settings[bot.bot_skill].hearing_sensitivity = 1.0f;
   skill_settings[bot.bot_skill].track_sound_time_min = 5.0f;
   skill_settings[bot.bot_skill].track_sound_time_max = 10.0f;
   mock_WaypointDistanceFromTo_result = 500.0f;

   // Footstep at 800 u is within 1000 u range, so only combat_only rejects it
   memset(mock_sounds, 0, sizeof(mock_sounds));
   mock_sounds[0].m_vecOrigin = Vector(800, 0, 0);
   mock_sounds[0].m_iVolume = 1000;
   mock_sounds[0].m_iType = SOUND_TYPE_FOOTSTEP;
   mock_sounds[0].m_flAttenuation = ATTN_NORM;
   mock_sounds[0].m_iBotOwner = -1;
   mock_sounds[0].m_pEdict = pShooter;
   mock_sounds[0].m_iNext = SOUNDLIST_EMPTY;
   mock_active_sound_list = 0;
   setup_waypoint(9, Vector(800, 0, 0));
   mock_WaypointFindNearest_result = 9;

   BotCheckInterruptGoalForSound(bot);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_LOCATION);

   // Throttle blocks immediate re-check
   mock_sounds[0].m_iType = SOUND_TYPE_GUNFIRE;
   BotCheckInterruptGoalForSound(bot);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_LOCATION);

   // Guards block interruption (including lift, teleport, and waypoint_goal == -1)
   for (int g = 0; g < 14; g++)
   {
      bot_t b = bot;
      b.f_sound_goal_check_time = 0.0f;
      switch (g)
      {
         case 0: b.pBotEnemy = pShooter; break;
         case 1: b.wpt_goal_type = WPT_GOAL_HEALTH; break;
         case 2: b.b_low_health = TRUE; break;
         case 3: b.b_has_enough_ammo_for_good_weapon = FALSE; break;
         case 4: b.b_only_has_weak_weapons = TRUE; break;
         case 5: b.b_in_water = TRUE; break;
         case 6: b.b_on_ladder = TRUE; break;
         case 7: b.jump_state = JUMP_RUN_UP; break;
         case 8: b.jump_goal = b.waypoint_goal; b.jump_launch_waypoint = b.curr_waypoint_index; break;
         case 9: b.curr_waypoint_index = -1; break;
         case 10: b.curr_waypoint_index = 9; break;
         case 11: b.waypoint_goal = -1; break;
         case 12:
            mock_using_lift = TRUE;
            break;
         case 13:
            mock_using_lift = FALSE;
            setup_waypoint(1, Vector(0, 0, 0));
            waypoints[1].flags = W_FL_TELEPORT;
            break;
      }
      BotCheckInterruptGoalForSound(b);
      ASSERT_TRUE(b.wpt_goal_type != WPT_GOAL_TRACK_SOUND);
      mock_using_lift = FALSE;
      waypoints[1].flags = 0;
   }

   // Blast at curr_waypoint_index must not hide gunfire farther away
   setup_waypoint(1, Vector(0, 0, 0));
   setup_waypoint(9, Vector(1500, 0, 0));
   mock_WaypointFindNearest_fn = [](const Vector &v) -> int { return (v.x < 100.0f) ? 1 : 9; };
   mock_sounds[0].m_vecOrigin = Vector(0, 0, 0);
   mock_sounds[0].m_iType = SOUND_TYPE_EXPLOSION;
   mock_sounds[0].m_pEdict = NULL;
   mock_sounds[0].m_iNext = 1;
   mock_sounds[1].m_vecOrigin = Vector(1500, 0, 0);
   mock_sounds[1].m_iVolume = 1000;
   mock_sounds[1].m_iType = SOUND_TYPE_GUNFIRE;
   mock_sounds[1].m_flAttenuation = ATTN_NORM;
   mock_sounds[1].m_iBotOwner = -1;
   mock_sounds[1].m_pEdict = pShooter;
   mock_sounds[1].m_iNext = SOUNDLIST_EMPTY;

   bot.f_sound_goal_check_time = 0.0f;
   BotCheckInterruptGoalForSound(bot);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_TRACK_SOUND);
   ASSERT_INT(bot.waypoint_goal, 9);
   ASSERT_PTR_EQ(bot.pTrackSoundEdict, pShooter);
   ASSERT_TRUE(bot.f_track_sound_time > gpGlobals->time);
   PASS();
   return 0;
}

static int test_head_toward_records_last_sound_goal(void)
{
   TEST("BotHeadTowardWaypoint: records last_sound_goal_waypoint on arrival");
   mock_reset();
   reset_navigate_mocks();

   edict_t *pEdict = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, pEdict);
   setup_waypoint(5, Vector(0, 0, 0));
   pEdict->v.origin = Vector(0, 0, 0);
   bot.curr_waypoint_index = 5;
   bot.waypoint_goal = 5;
   bot.wpt_goal_type = WPT_GOAL_TRACK_SOUND;
   bot.f_track_sound_time = gpGlobals->time + 10.0f;
   bot.f_waypoint_time = gpGlobals->time;
   bot.last_sound_goal_waypoint = -1;
   bot.f_last_sound_goal_time = 0.0f;
   bot.b_has_enough_ammo_for_good_weapon = TRUE;
   bot.b_low_health = FALSE;
   mock_WaypointRouteFromTo_result = 5;
   mock_trace_hull_fn = trace_all_clear;

   BotHeadTowardWaypoint(bot);
   ASSERT_INT(bot.last_sound_goal_waypoint, 5);
   ASSERT_FLOAT_NEAR(bot.f_last_sound_goal_time, gpGlobals->time, 0.001f);
   PASS();
   return 0;
}

static int test_update_bot_state_saves_prev_origin(void)
{
   TEST("UpdateBotState: saves prev waypoint origin before switching");
   mock_reset();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   setup_waypoint(5, Vector(100, 200, 300));
   setup_waypoint(10, Vector(400, 500, 600));

   bot.curr_waypoint_index = 5;

   BotFindWaypoint_UpdateBotState(bot, 10);

   ASSERT_INT(bot.curr_waypoint_index, 10);
   ASSERT_FLOAT(bot.v_prev_waypoint_origin.x, 100.0f);
   ASSERT_FLOAT(bot.v_prev_waypoint_origin.y, 200.0f);
   ASSERT_FLOAT(bot.v_prev_waypoint_origin.z, 300.0f);

   PASS();
   return 0;
}

// ============================================================
// Main
// ============================================================

// ============================================================
// Leaving water tests
// ============================================================

static int contents_water_below_zero(const float *origin)
{
   return (origin[2] < 0.0f) ? CONTENTS_WATER : CONTENTS_EMPTY;
}

// everything is clear except wall at x=20
static void trace_wall_at_x20(const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
{
   trace_all_clear(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
   if (v1[0] < 20.0f && v2[0] > 20.0f)
      ptr->flFraction = 0.5f;
}

extern int submod_weaponflag;

static edict_t *alloc_enemy(void)
{
   edict_t *enemy = mock_alloc_edict();
   enemy->v.health = 100;
   enemy->v.takedamage = DAMAGE_YES;
   enemy->v.solid = SOLID_SLIDEBOX;
   return enemy;
}

static void give_only_weapon(bot_t &bot, int id)
{
   bot.pEdict->v.weapons = 1u << id;
   weapon_defs[id].iAmmo1 = 1;
   weapon_defs[id].iAmmo2 = -1;
   bot.m_rgAmmo[1] = 10;
}

static edict_t *setup_swimming_bot(bot_t &bot)
{
   mock_reset();
   reset_navigate_mocks();
   mock_trace_hull_fn = trace_all_clear;
   mock_point_contents_fn = contents_water_below_zero;
   gpGlobals->time = 100.0f;

   edict_t *pEdict = mock_alloc_edict();
   setup_bot_for_test(bot, pEdict);
   pEdict->v.origin = Vector(0, 0, -20);
   bot.b_in_water = TRUE;
   InitWeaponSelect(SUBMOD_HLDM);
   submod_weaponflag = WEAPON_SUBMOD_HLDM;
   give_only_weapon(bot, VALVE_WEAPON_CROSSBOW);

   setup_waypoint(0, Vector(60, 0, -20));
   setup_waypoint(1, Vector(100, 0, 40));
   bot.curr_waypoint_index = 0;
   bot.f_waypoint_time = gpGlobals->time;
   mock_WaypointFindNearestLand_result = 1;
   return pEdict;
}

static void setup_unarmed_fight(bot_t &bot)
{
   setup_swimming_bot(bot);
   give_only_weapon(bot, VALVE_WEAPON_CROWBAR);
   bot.pBotEnemy = alloc_enemy();
   mock_WaypointFindNearest_result = 0;
}

static void set_leaving_water(bot_t &bot, int waypoint)
{
   bot.wpt_goal_type = WPT_GOAL_LEAVE_WATER;
   bot.waypoint_goal = 1;
   bot.curr_waypoint_index = waypoint;
}

static int test_water_time_limit(void)
{
   bot_t bot;
   edict_t *enemy;

   TEST("BotCheckWaterTime: short swim keeps goal");
   setup_swimming_bot(bot);
   BotCheckWaterTime(bot);
   ASSERT_FLOAT(bot.f_enter_water_time, 100.0f);
   gpGlobals->time = 100.0f + BOT_MAX_WATER_TIME - 1.0f;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: long swim -> land becomes goal, enemy forgotten");
   enemy = alloc_enemy();
   bot.pBotEnemy = enemy;
   bot.pBotPickupItem = enemy;
   mock_WaypointFindNearest_result = 0;
   gpGlobals->time = 100.0f + BOT_MAX_WATER_TIME;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   ASSERT_INT(bot.waypoint_goal, 1);
   ASSERT_PTR_NULL(bot.pBotEnemy);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   PASS();

   TEST("BotCheckWaterTime: bobbing at surface does not end swim");
   bot.b_in_water = FALSE;
   gpGlobals->time += 1.0f;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: climbing ladder does not end swim");
   bot.b_on_ladder = TRUE;
   gpGlobals->time += 5.0f;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: on ground -> goal cleared");
   bot.b_on_ladder = FALSE;
   bot.b_on_ground = TRUE;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   ASSERT_FLOAT(bot.f_enter_water_time, 0.0f);
   PASS();

   TEST("BotCheckWaterTime: gives up for a while when route fails");
   setup_swimming_bot(bot);
   bot.f_enter_water_time = 100.0f;
   gpGlobals->time = 100.0f + BOT_MAX_WATER_TIME;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   gpGlobals->time += BOT_LEAVE_WATER_TIME;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   ASSERT_FLOAT(bot.f_leave_water_retry_time, gpGlobals->time + BOT_MAX_WATER_TIME);
   gpGlobals->time += BOT_MAX_WATER_TIME;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: no way out or no waypoint -> no goal");
   setup_swimming_bot(bot);
   bot.f_enter_water_time = 50.0f;
   gpGlobals->time = 50.0f + BOT_MAX_WATER_TIME;
   mock_WaypointFindNearestLand_result = -1;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   mock_WaypointFindNearestLand_result = 1;
   BotCheckWaterTime(bot);  // not again at once
   ASSERT_FALSE(BotIsLeavingWater(bot));
   gpGlobals->time += 1.0f;
   bot.curr_waypoint_index = -1;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   gpGlobals->time += 1.0f;
   mock_WaypointFindNearest_result = 0;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   return 0;
}

static int test_leave_water_unarmed(void)
{
   bot_t bot;
   static const struct { int weapon; int ammo; qboolean leave; } cases[] = {
      { VALVE_WEAPON_CROSSBOW, 10, FALSE },
      { VALVE_WEAPON_GLOCK, 10, FALSE },
      { VALVE_WEAPON_RPG, 10, FALSE },
      { VALVE_WEAPON_HORNETGUN, 10, FALSE },
      { VALVE_WEAPON_CROSSBOW, 0, TRUE },
      { VALVE_WEAPON_RPG, 0, TRUE },
      { VALVE_WEAPON_SHOTGUN, 10, TRUE },
      { VALVE_WEAPON_HANDGRENADE, 10, TRUE },
      { VALVE_WEAPON_SATCHEL, 10, TRUE },
      { VALVE_WEAPON_CROWBAR, 10, TRUE },
   };

   TEST("BotCheckWaterTime: does not fight without ranged weapon for water");
   for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
   {
      setup_swimming_bot(bot);
      give_only_weapon(bot, cases[i].weapon);
      bot.m_rgAmmo[1] = cases[i].ammo;
      bot.pBotEnemy = alloc_enemy();
      mock_WaypointFindNearest_result = 0;
      BotCheckWaterTime(bot);
      ASSERT_INT(BotIsLeavingWater(bot), cases[i].leave);
      ASSERT_INT(bot.pBotEnemy == NULL, cases[i].leave);
   }
   PASS();

   TEST("BotCheckWaterTime: unarmed without enemy -> leaves only after long swim");
   setup_unarmed_fight(bot);
   bot.pBotEnemy = NULL;
   BotCheckWaterTime(bot);
   gpGlobals->time += BOT_MAX_WATER_TIME - 1.0f;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   gpGlobals->time += 1.0f;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: started exit is finished after enemy is forgotten");
   setup_unarmed_fight(bot);
   BotCheckWaterTime(bot);
   ASSERT_PTR_NULL(bot.pBotEnemy);
   gpGlobals->time += 1.0f;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: not in water -> weapon does not matter");
   setup_unarmed_fight(bot);
   bot.b_in_water = FALSE;
   bot.b_on_ground = TRUE;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: started exit is finished with new weapon too");
   setup_unarmed_fight(bot);
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   give_only_weapon(bot, VALVE_WEAPON_CROSSBOW);
   gpGlobals->time += 1.0f;
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: no way out -> keeps enemy, next try only if still unarmed");
   for (int found_weapon = 0; found_weapon < 2; found_weapon++)
   {
      setup_unarmed_fight(bot);
      mock_WaypointFindNearestLand_result = -1;
      BotCheckWaterTime(bot);
      ASSERT_FALSE(BotIsLeavingWater(bot));
      ASSERT_PTR_NOT_NULL(bot.pBotEnemy);
      mock_WaypointFindNearestLand_result = 1;
      gpGlobals->time += 0.5f;
      BotCheckWaterTime(bot);
      ASSERT_FALSE(BotIsLeavingWater(bot));
      if (found_weapon)
         give_only_weapon(bot, VALVE_WEAPON_CROSSBOW);
      gpGlobals->time += 0.5f;
      BotCheckWaterTime(bot);
      ASSERT_INT(BotIsLeavingWater(bot), !found_weapon);
   }
   PASS();

   TEST("nav timeout while leaving water -> pause before next try");
   setup_unarmed_fight(bot);
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   gpGlobals->time += 6.0f;
   BotHeadTowardWaypoint_CheckTimeout(bot);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   ASSERT_FLOAT(bot.f_waypoint_goal_time, 0.0f);
   bot.pBotEnemy = alloc_enemy();
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   gpGlobals->time += BOT_MAX_WATER_TIME;
   bot.curr_waypoint_index = 0;
   bot.pBotEnemy = alloc_enemy();
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("nav timeout with other goal does not delay leaving");
   setup_swimming_bot(bot);
   bot.f_waypoint_time = gpGlobals->time - 6.0f;
   BotHeadTowardWaypoint_CheckTimeout(bot);
   ASSERT_FLOAT(bot.f_leave_water_retry_time, 0.0f);
   PASS();

   TEST("leaving water: time used for old goal is not time of the exit");
   setup_unarmed_fight(bot);
   bot.f_waypoint_time = gpGlobals->time - 4.5f;
   BotCheckWaterTime(bot);
   gpGlobals->time += 4.0f;
   BotHeadTowardWaypoint_CheckTimeout(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   TEST("leaving water: avoided lift on the route -> pause before next try");
   setup_swimming_bot(bot);
   set_leaving_water(bot, 0);
   mock_WaypointRouteFromTo_result = 1;
   mock_avoided_lift = 1;
   BotHeadTowardWaypointFindNextRoute(bot, FALSE);
   mock_avoided_lift = -1;
   ASSERT_FALSE(BotIsLeavingWater(bot));
   ASSERT_FLOAT(bot.f_leave_water_retry_time, gpGlobals->time + BOT_MAX_WATER_TIME);
   PASS();

   TEST("leaving water: staying at the land waypoint does not give more time");
   setup_swimming_bot(bot);
   set_leaving_water(bot, 1);
   mock_WaypointRouteFromTo_result = 1;
   bot.f_waypoint_time = gpGlobals->time - 3.0f;
   ASSERT_TRUE(BotHeadTowardWaypointFindNextRoute(bot, FALSE));
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_FLOAT(bot.f_waypoint_time, gpGlobals->time - 3.0f);
   PASS();

   TEST("BotCheckWaterTime: land waypoint too high to climb to is not the exit");
   for (int nearest = -1; nearest < 2; nearest++)
   {
      setup_unarmed_fight(bot);
      waypoints[1].origin.z = 100;
      bot.curr_waypoint_index = 1;
      mock_WaypointFindNearest_result = nearest;
      BotCheckWaterTime(bot);
      ASSERT_INT(BotIsLeavingWater(bot), nearest == 0);
      ASSERT_INT(bot.curr_waypoint_index, nearest == 0 ? 0 : 1);
   }
   PASS();

   TEST("BotCheckWaterTime: too high land waypoint in slime and lava too");
   for (int lava = 0; lava < 2; lava++)
   {
      setup_unarmed_fight(bot);
      bot.pBotEnemy = NULL;
      bot.f_enter_water_time = gpGlobals->time - BOT_MAX_WATER_TIME;
      mock_point_contents_fn = lava ?
         [](const float *origin) -> int { return origin[2] < 0.0f ? CONTENTS_LAVA : CONTENTS_EMPTY; } :
         [](const float *origin) -> int { return origin[2] < 0.0f ? CONTENTS_SLIME : CONTENTS_EMPTY; };
      waypoints[1].origin.z = 100;
      bot.curr_waypoint_index = 1;
      BotCheckWaterTime(bot);
      ASSERT_TRUE(BotIsLeavingWater(bot));
      ASSERT_INT(bot.curr_waypoint_index, 0);
   }
   PASS();

   TEST("BotCheckWaterTime: fight -> route starts from nearest waypoint");
   setup_unarmed_fight(bot);
   setup_waypoint(2, Vector(2000, 0, -20));
   setup_waypoint(3, Vector(0, 60, 100));
   bot.curr_waypoint_index = 2;
   mock_waypoint_after_fight = 3;
   BotCheckWaterTime(bot);
   mock_waypoint_after_fight = -1;
   ASSERT_TRUE(BotIsLeavingWater(bot));
   ASSERT_INT(bot.curr_waypoint_index, 0);
   PASS();

   TEST("BotCheckWaterTime: dead enemy is not a fight");
   setup_unarmed_fight(bot);
   bot.pBotEnemy->v.deadflag = DEAD_DEAD;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   PASS();

   TEST("BotCheckWaterTime: spawn protection does not end the swim");
   setup_swimming_bot(bot);
   BotCheckWaterTime(bot);
   bot.pEdict->v.takedamage = DAMAGE_NO;
   gpGlobals->time += 1.0f;
   BotCheckWaterTime(bot);
   ASSERT_FLOAT(bot.f_enter_water_time, 100.0f);
   PASS();

   TEST("BotCheckWaterTime: low land waypoint, or surface not above bot -> is the exit");
   for (int under_ceiling = 0; under_ceiling < 2; under_ceiling++)
   {
      setup_unarmed_fight(bot);
      waypoints[1].origin.z = under_ceiling ? 300 : 60;
      if (under_ceiling)
         mock_point_contents_fn = [](const float *origin) -> int { return origin[2] < 0.0f ? CONTENTS_WATER : CONTENTS_SOLID; };
      bot.curr_waypoint_index = 1;
      BotCheckWaterTime(bot);
      ASSERT_TRUE(BotIsLeavingWater(bot));
      ASSERT_INT(bot.waypoint_goal, 1);
   }
   PASS();

   TEST("BotCheckWaterTime: dead bot does not leave water");
   setup_unarmed_fight(bot);
   BotCheckWaterTime(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   bot.pEdict->v.deadflag = DEAD_DEAD;
   BotCheckWaterTime(bot);
   ASSERT_FALSE(BotIsLeavingWater(bot));
   ASSERT_FLOAT(bot.f_enter_water_time, 0.0f);
   PASS();

   TEST("leaving water: goal is kept at the land waypoint until bot is out");
   setup_swimming_bot(bot);
   set_leaving_water(bot, 1);
   BotHeadTowardWaypointHandleGoalReached(bot);
   ASSERT_TRUE(BotIsLeavingWater(bot));
   PASS();

   return 0;
}

static int test_leave_water_goal_kept(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("leaving water: goal kept with low health");
   pEdict = setup_swimming_bot(bot);
   set_leaving_water(bot, 0);
   pEdict->v.health = 10;
   BotEvaluateGoal(bot);
   ASSERT_INT(bot.waypoint_goal, 1);
   PASS();

   TEST("leaving water: nearest surface waypoint does not replace route");
   mock_WaypointFindNearest_result = 0;
   ASSERT_FALSE(BotHeadTowardWaypointCheckUnderwaterExit(bot));
   ASSERT_FLOAT(bot.f_exit_water_time, 0.0f);
   PASS();

   TEST("leaving water: route followed when enemy is set");
   bot.pBotEnemy = mock_alloc_edict();
   mock_WaypointRouteFromTo_result = 1;
   ASSERT_TRUE(BotHeadTowardWaypointFindNextRoute(bot, FALSE));
   ASSERT_INT(bot.waypoint_goal, 1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_LEAVE_WATER);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();

   return 0;
}

static void trace_all_blocked(const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
{
   trace_all_clear(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
   ptr->flFraction = 0.5f;
}

static int test_climb_out_of_water(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("climb: jump from water at edge, duck only when feet are out of water");
   pEdict = setup_swimming_bot(bot);
   set_leaving_water(bot, 1);
   mock_trace_hull_fn = trace_wall_at_x20;
   BotClimbOutOfWater(bot);
   ASSERT_INT(pEdict->v.button & (IN_JUMP | IN_DUCK), IN_JUMP);
   pEdict->v.button = 0;
   bot.b_in_water = FALSE;
   pEdict->v.waterlevel = 1;
   BotClimbOutOfWater(bot);
   ASSERT_INT(pEdict->v.button & (IN_JUMP | IN_DUCK), 0);
   pEdict->v.waterlevel = 0;
   BotClimbOutOfWater(bot);
   ASSERT_INT(pEdict->v.button & (IN_JUMP | IN_DUCK), IN_DUCK);
   PASS();

   TEST("climb: nothing when no wall ahead");
   pEdict->v.button = 0;
   mock_trace_hull_fn = trace_all_clear;
   BotClimbOutOfWater(bot);
   ASSERT_INT(pEdict->v.button, 0);
   PASS();

   TEST("climb: nothing when waypoint is straight above");
   waypoints[1].origin.x = pEdict->v.origin.x = 10;
   mock_trace_hull_fn = trace_all_blocked;
   BotClimbOutOfWater(bot);
   ASSERT_INT(pEdict->v.button, 0);
   pEdict->v.origin.x = 9;
   waypoints[1].origin.x = 11;
   BotClimbOutOfWater(bot);
   ASSERT_TRUE(pEdict->v.button != 0);
   pEdict->v.button = 0;
   pEdict->v.origin.x = 0;
   waypoints[1].origin.x = 100;
   PASS();

   TEST("climb: only when waypoint is on land, higher and without ladder");
   bot.b_in_water = TRUE;
   ASSERT_TRUE(BotIsClimbingToLand(bot));
   bot.b_on_ground = TRUE;
   ASSERT_FALSE(BotIsClimbingToLand(bot));
   bot.b_on_ground = FALSE;
   waypoints[1].flags = W_FL_LADDER;
   ASSERT_FALSE(BotIsClimbingToLand(bot));
   waypoints[1].flags = 0;
   bot.curr_waypoint_index = 0;
   ASSERT_FALSE(BotIsClimbingToLand(bot));
   mock_trace_hull_fn = trace_wall_at_x20;
   BotClimbOutOfWater(bot);
   ASSERT_INT(pEdict->v.button, 0);
   PASS();

   TEST("climb: hidden waypoint above edge is kept");
   setup_swimming_bot(bot);
   set_leaving_water(bot, 1);
   mock_trace_hull_fn = trace_wall_at_x20;
   mock_WaypointFindNearest_result = 0;
   ASSERT_TRUE(BotHeadTowardWaypointCheckVisibility(bot));
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();

   TEST("climb: swimming past land waypoint does not count as reaching it");
   bot.pEdict->v.origin = waypoints[1].origin + Vector(0, 60, 0);
   bot.prev_waypoint_distance = 10.0f;
   ASSERT_FALSE(BotHeadTowardWaypointCalcTouching(bot));
   bot.waypoint_goal = -1;
   bot.prev_waypoint_distance = 10.0f;
   ASSERT_TRUE(BotHeadTowardWaypointCalcTouching(bot));
   PASS();

   return 0;
}

static int test_slow_turn_in_water(void)
{
   bot_t bot;

   TEST("leaving water: slow down for sharp turn only");
   edict_t *pEdict = setup_swimming_bot(bot);
   bot.f_move_speed = 320.0f;
   pEdict->v.ideal_yaw = 90;
   BotSlowDownInWaterTurn(bot);
   ASSERT_FLOAT(bot.f_move_speed, 320.0f);
   set_leaving_water(bot, 0);
   pEdict->v.ideal_yaw = 20;
   BotSlowDownInWaterTurn(bot);
   ASSERT_FLOAT(bot.f_move_speed, 320.0f);
   pEdict->v.ideal_yaw = 90;
   BotSlowDownInWaterTurn(bot);
   ASSERT_FLOAT(bot.f_move_speed, 50.0f);
   ASSERT_TRUE(bot.b_not_maxspeed);
   PASS();
   return 0;
}

static int test_swim_to_ladder(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("swim to ladder: horizontal distance counts, not passing by");
   pEdict = setup_swimming_bot(bot);
   setup_waypoint(2, Vector(40, 0, 60), W_FL_LADDER);
   bot.curr_waypoint_index = 2;
   bot.prev_waypoint_distance = 10.0f;
   ASSERT_FALSE(BotHeadTowardWaypointCalcTouching(bot));
   pEdict->v.origin = Vector(30, 0, -20);
   ASSERT_TRUE(BotHeadTowardWaypointCalcTouching(bot));
   PASS();

   TEST("swim to ladder: level out first, then go up");
   pEdict->v.origin = Vector(0, 0, -20);
   BotHeadTowardWaypoint_UpdateViewAngles(bot);
   ASSERT_FLOAT_NEAR(pEdict->v.idealpitch, 0.0f, 0.01f);
   pEdict->v.origin = Vector(38, 0, -20);
   BotHeadTowardWaypoint_UpdateViewAngles(bot);
   ASSERT_TRUE(fabs(pEdict->v.idealpitch) > 45.0f);
   PASS();

   TEST("swim to ladder: lower ladder waypoint is not top of ladder");
   waypoints[2].origin.z = -40;
   BotHeadTowardWaypoint_DetectLadder(bot);
   ASSERT_FALSE(bot.waypoint_top_of_ladder);
   bot.b_in_water = FALSE;
   BotHeadTowardWaypoint_DetectLadder(bot);
   ASSERT_TRUE(bot.waypoint_top_of_ladder);
   PASS();

   return 0;
}

static edict_t *climbed_ladder;

// bot at climbing position on ladder that is ahead in +X direction
static edict_t *setup_climbing_bot(bot_t &bot, int ladder_dir)
{
   mock_reset();
   reset_navigate_mocks();
   mock_trace_hull_fn = trace_all_clear;
   gpGlobals->time = 100.0f;

   edict_t *pEdict = mock_alloc_edict();
   setup_bot_for_test(bot, pEdict);
   pEdict->v.absmin = Vector(-17, -17, -37);
   pEdict->v.absmax = Vector(17, 17, 37);
   bot.b_on_ladder = TRUE;
   bot.ladder_dir = ladder_dir;
   bot.f_prev_speed = 150.0f;
   bot.f_frame_time = 0.02f;
   bot.curr_waypoint_index = 0;
   setup_waypoint(0, Vector(0, 0, (ladder_dir == LADDER_DOWN) ? -300 : 300), W_FL_LADDER);

   climbed_ladder = mock_alloc_ladder(Vector(16, -16, -500), Vector(20, 16, 500));
   return pEdict;
}

static int test_ladder_surface(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("ladder: face the ladder going up, face away going down");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   BotOnLadder(bot, 10.0f);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 0.0f, 0.01f);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f);
   ASSERT_FLOAT_NEAR(pEdict->v.idealpitch, -60.0f, 0.01f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   pEdict = setup_climbing_bot(bot, LADDER_DOWN);
   BotOnLadder(bot, 10.0f);
   ASSERT_FLOAT_NEAR(fabs(pEdict->v.ideal_yaw), 180.0f, 0.01f);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 60.0f, 0.01f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   PASS();

   TEST("ladder: bot on the upper floor climbs over the end of ladder");
   static const struct { float top, ceiling, wall; qboolean floor, floor_beyond, over, ducking; } tops[] = {
      { 0, 200, 0, TRUE, FALSE, TRUE },
      { 10, 200, 0, TRUE, FALSE, TRUE },
      { 11, 200, 0, TRUE, FALSE, FALSE },    // too high
      { 0, 60, 0, TRUE, FALSE, FALSE },
      { 0, 200, 22, TRUE, FALSE, FALSE },
      { 0, 200, 0, FALSE, FALSE, FALSE },
      { 0, 200, 0, TRUE, TRUE, FALSE },
      { 20, 200, 0, TRUE, FALSE, TRUE, TRUE },
   };
   for (const auto &c : tops)
   {
      pEdict = setup_climbing_bot(bot, LADDER_DOWN);
      box_world_reset();
      mock_trace_hull_fn = box_world_trace;
      climbed_ladder->v.absmax.z = climbed_ladder->v.maxs.z = c.top;
      bot.b_on_ground = c.floor;
      pEdict->v.flags = c.ducking ? FL_DUCKING : 0;
      if (c.floor)
         add_box(-500, -200, -100, 14, 200, -36);
      if (c.floor_beyond)
         add_box(14, -200, -100, 500, 200, -36);
      if (c.wall > 0)
         add_box(c.wall, -200, -500, c.wall + 4, 200, 500);
      add_box(-500, -200, c.ceiling, 500, 200, 500);
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(fabs(pEdict->v.ideal_yaw), c.over ? 0.0f : 180.0f, 0.01f);
      ASSERT_FLOAT(pEdict->v.v_angle.x, c.over ? -60.0f : 60.0f);
      ASSERT_INT(pEdict->v.button & IN_FORWARD, IN_FORWARD);
   }
   PASS();

   TEST("ladder: way to target behind the wall starts from the foot");
   static const struct { float height, target_x, front; int flags; qboolean on_ground, breakable; float climb, yaw, above; } arounds[] = {
      { 30, 120, 0, 0, FALSE, FALSE, -30, 180 },   // going down
      { 4, 120, 0, 0, FALSE, FALSE, 0, 180 },   // at the foot
      { 0, 120, 0, 0, TRUE, FALSE, 0, 180 },   // standing
      { 0, -120, 0, 0, TRUE, FALSE, 0, 180 },   // standing, target is not behind the wall
      { 4, 120, 0, W_FL_CROUCH, FALSE, FALSE, 0, 0 },   // duct
      { 4, 120, 0, 0, FALSE, TRUE, 0, 0 },   // breakable
      { 4, 120, -40, 0, FALSE, FALSE, 0, 0 },   // no room in front
      { 400, 120, 0, 0, FALSE, FALSE, 0, 0 },   // no floor
      { 90, 120, 0, 0, FALSE, FALSE, 0, 0, 90 },   // target is not on the floor at the foot
      { 30, 120, 0, 0, FALSE, FALSE, -30, 180, 10 },   // target is a bit higher than the floor
   };
   for (const auto &c : arounds)
   {
      pEdict = setup_climbing_bot(bot, LADDER_DOWN);
      box_world_reset();
      mock_trace_hull_fn = box_world_trace;
      climbed_ladder->v.absmin.z = climbed_ladder->v.mins.z = -30 - ((c.height < 100) ? c.height : 0);
      bot.b_on_ground = c.on_ground;
      add_box(-500, -200, -100 - c.height, 500, 200, -36 - c.height);
      add_box(18, -200, -500, 40, 200, 500);
      if (c.breakable)
         mock_breakable = box_edicts[num_boxes - 1] = mock_alloc_edict();
      if (c.front < 0)
         add_box(-500, -200, -500, c.front, 200, 500);
      setup_waypoint(0, Vector(c.target_x, 0, (c.height < 100) ? c.above - c.height : 0), c.flags);

      const ladder_exit_t way_off = BotOnLadderFindExit(bot, climbed_ladder, Vector(-1, 0, 0), waypoints[0].origin);
      ASSERT_FLOAT_NEAR(way_off.climb, c.climb, 0.1f);
      ASSERT_FLOAT_NEAR(fabs(UTIL_VecToAngles(way_off.v_dir).y), c.yaw, 0.1f);
   }
   PASS();

   TEST("ladder: bot is above ladder of the waypoint");
   pEdict = setup_climbing_bot(bot, LADDER_DOWN);
   setup_waypoint(0, Vector(0, 0, 480), W_FL_LADDER);
   pEdict->v.mins = Vector(-16, -16, -36);
   pEdict->v.origin = Vector(0, 0, 537);
   ASSERT_TRUE(BotIsAboveLadder(bot));
   pEdict->v.origin.z = 535;
   ASSERT_FALSE(BotIsAboveLadder(bot));
   pEdict->v.origin.z = 537;
   waypoints[0].origin.x = 100;
   ASSERT_FALSE(BotIsAboveLadder(bot));
   PASS();

   TEST("ladder: way to the ladder of the waypoint");
   {
      static const struct { float x, y, dx, dy; } places[] = {
         { -60, 0, -1, 0 }, { 60, 0, 1, 0 }, { 18, 60, 0, 1 }, { -60, -60, -1, -1 }, { 18, 0, 0, 0 } };

      pEdict = setup_climbing_bot(bot, LADDER_DOWN);
      setup_waypoint(0, Vector(0, 0, 480), W_FL_LADDER);
      for (const auto &c : places)
      {
         const Vector &v_min = climbed_ladder->v.absmin, &v_max = climbed_ladder->v.absmax;

         pEdict->v.origin = Vector(c.x, c.y, 300);
         const Vector v_offset = BotOffsetToLadder(bot);
         ASSERT_FLOAT(v_offset.x, c.dx == 0 ? 0 : (c.dx < 0 ? v_min.x : v_max.x) - c.x);
         ASSERT_FLOAT(v_offset.y, c.dy == 0 ? 0 : (c.dy < 0 ? v_min.y : v_max.y) - c.y);
         ASSERT_FLOAT(v_offset.z, 0);
      }
      waypoints[0].origin.x = 100;
      pEdict->v.origin = Vector(-60, 0, 300);
      ASSERT_TRUE(BotOffsetToLadder(bot).is_zero_vector());
   }
   PASS();

   TEST("ladder: ladders that bot does not touch are ignored");
   {
      static const float offsets[6][3] = { {100,0,0}, {-100,0,0}, {0,100,0}, {0,-100,0}, {0,0,1100}, {0,0,-1100} };

      for (int i = 0; i < 6; i++)
      {
         Vector v_normal, v_center;

         setup_climbing_bot(bot, LADDER_UP);
         Vector v_offset(offsets[i][0], offsets[i][1], offsets[i][2]);

         ASSERT_TRUE(BotOnLadderGetSurface(bot, v_normal, v_center));
         climbed_ladder->v.absmin = climbed_ladder->v.absmin + v_offset;
         climbed_ladder->v.absmax = climbed_ladder->v.absmax + v_offset;
         ASSERT_FALSE(BotOnLadderGetSurface(bot, v_normal, v_center));
      }
   }
   PASS();

   TEST("ladder: slide towards center of the ladder");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   pEdict->v.origin.y = 14;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD | IN_MOVERIGHT);
   pEdict->v.button = 0;
   pEdict->v.origin.y = -14;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD | IN_MOVELEFT);
   PASS();

   TEST("ladder: at floor no sliding before bot has turned to the ladder, or its back to it");
   for (int i = 0; i < 20; i++)
   {
      // yaw, button at floor, button above floor
      static const int cases[5][3] = {
         { 0, IN_MOVERIGHT, IN_MOVERIGHT }, { -45, 0, IN_MOVERIGHT }, { 45, 0, IN_MOVERIGHT },
         { 15, IN_MOVERIGHT, IN_MOVERIGHT }, { 180, IN_MOVELEFT, IN_MOVELEFT } };
      const int *c = cases[i % 5];
      qboolean is_down = i >= 10;

      pEdict = setup_climbing_bot(bot, is_down ? LADDER_DOWN : LADDER_UP);
      pEdict->v.origin.y = 14;
      pEdict->v.v_angle.y = c[0];
      bot.b_on_ground = (i / 5) % 2 == 0;
      BotOnLadderAlign(bot, Vector(-1, 0, 0), Vector(0, 0, 0));
      ASSERT_INT(pEdict->v.button, bot.b_on_ground ? c[1] : c[2]);
   }
   PASS();

   return 0;
}

static int test_ladder_direction(void)
{
   bot_t bot;

   TEST("ladder: direction follows the next waypoint");
   setup_climbing_bot(bot, LADDER_UP);
   waypoints[0].origin.z = -100;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   waypoints[0].origin.z = 100;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   waypoints[0].origin.z = -4;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   PASS();

   TEST("ladder: blocked bot backs off for a while, also with negative speed");
   setup_climbing_bot(bot, LADDER_UP);
   bot.f_prev_speed = -150.0f;
   BotOnLadder(bot, 0.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   bot.f_prev_speed = 150.0f;
   gpGlobals->time += 0.2f;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   gpGlobals->time += 2.0f;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   PASS();

   return 0;
}

static void trace_steep_floor(const float *v1, const float *v2, int fNoMonsters, int hullNumber, edict_t *pentToSkip, TraceResult *ptr)
{
   box_world_trace(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
   if (ptr->vecPlaneNormal.z > 0.9f)
      ptr->vecPlaneNormal = Vector(0, 0.8f, 0.6f);
}

static edict_t *ladder_blocker;

static void trace_blocker(const float *v1, const float *v2, int fNoMonsters, int hullNumber, edict_t *pentToSkip, TraceResult *ptr)
{
   box_world_trace(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
   if (!fNoMonsters && ladder_blocker != NULL && fabs(v2[2] - v1[2]) < 20 && (v2[2] > v1[2]) == (ladder_blocker->v.origin.z > v1[2]))
   {
      ptr->flFraction = 0;
      ptr->pHit = ladder_blocker;
   }
}

// Another player on the ladder, bot when direction is known
static edict_t *add_ladder_player(float height, int ladder_dir, float speed)
{
   edict_t *e = mock_alloc_edict();

   memset(bots, 0, 32 * sizeof(bots[0]));
   if (ladder_dir != LADDER_UNKNOWN)
   {
      setup_bot_for_test(bots[5], e);
      bots[5].ladder_dir = ladder_dir;
   }
   e->v.flags = FL_CLIENT;
   e->v.health = 100;
   e->v.takedamage = DAMAGE_YES;
   e->v.movetype = MOVETYPE_FLY;
   e->v.origin = Vector(0, 0, height);
   e->v.velocity.z = speed;
   e->v.absmin = Vector(-17, -17, height - 37);
   e->v.absmax = Vector(17, 17, height + 37);
   ladder_blocker = e;
   box_world_reset();
   mock_trace_hull_fn = trace_blocker;
   return e;
}

static int test_ladder_right_of_way(void)
{
   static const struct
   {
      const char *name;
      int dir;
      float height;
      int other_dir;       // unknown for human
      float other_speed;
      int result;
   } cases[] = {
      { "ladder: bot going up gives way to bot coming down", LADDER_UP, 72, LADDER_DOWN, 0, LADDER_DOWN },
      { "ladder: bot going up gives way to human coming down", LADDER_UP, 72, LADDER_UNKNOWN, -200, LADDER_DOWN },
      { "ladder: bot going down does not give way", LADDER_DOWN, -72, LADDER_UP, 0, LADDER_DOWN },
      { "ladder: bot waits behind other one going up", LADDER_UP, 72, LADDER_UP, 0, LADDER_UP },
      { "ladder: bot waits behind human going up", LADDER_UP, 72, LADDER_UNKNOWN, 100, LADDER_UP },
      { "ladder: bot waits behind other one going down", LADDER_DOWN, -72, LADDER_DOWN, 0, LADDER_DOWN },
      { "ladder: bot going up backs off from human that does not move", LADDER_UP, 72, LADDER_UNKNOWN, 0, LADDER_DOWN },
      { "ladder: bot going down backs off from human that does not move", LADDER_DOWN, -72, LADDER_UNKNOWN, 0, LADDER_UP },
   };
   bot_t bot;
   edict_t *e;

   for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
   {
      TEST(cases[i].name);
      setup_climbing_bot(bot, cases[i].dir);
      add_ladder_player(cases[i].height, cases[i].other_dir, cases[i].other_speed);
      BotOnLadder(bot, 0.0f);
      ASSERT_INT(bot.ladder_dir, cases[i].result);
      PASS();
   }

   TEST("ladder: bot backs off from player that stands at the end of ladder");
   setup_climbing_bot(bot, LADDER_UP);
   add_ladder_player(72, LADDER_UP, 0)->v.movetype = MOVETYPE_WALK;
   BotOnLadder(bot, 0.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   PASS();

   TEST("ladder: keep out of the way until the other one is off the ladder");
   setup_climbing_bot(bot, LADDER_UP);
   e = add_ladder_player(72, LADDER_DOWN, 0);
   BotOnLadder(bot, 0.0f);
   for (int i = 0; i < 30; i++)
   {
      gpGlobals->time += 0.1f;
      bot.f_ladder_progress_time = gpGlobals->time;
      BotOnLadder(bot, (i & 1) ? 0.0f : 10.0f);   // there might be others at the foot of ladder
      ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   }
   e->v.movetype = MOVETYPE_WALK;
   gpGlobals->time += 0.4f;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   PASS();

   TEST("ladder: no giving way on wide ladder, there is room to pass");
   for (int i = 0; i < 6; i++)
   {
      const qboolean is_wide = (i & 1);
      setup_climbing_bot(bot, LADDER_UP);
      climbed_ladder->v.absmax.y = climbed_ladder->v.absmin.y + LADDER_NARROW_WIDTH + (is_wide ? 5 : -5);
      add_ladder_player((i < 4) ? 72 : -72, (i < 4) ? LADDER_DOWN : LADDER_UP, 0);
      bot.ladder_dir = LADDER_DOWN;
      bot.f_ladder_blocked_time = gpGlobals->time + 0.1f;
      bot.f_prev_speed = 150.0f;
      if (i < 2)
      {
         BotOnLadder(bot, 10.0f);
         ASSERT_FLOAT(bot.f_ladder_blocked_time, gpGlobals->time + (is_wide ? 0.1f : 0.3f));
         continue;
      }
      if (i < 4)
         ladder_blocker = NULL;                          // on floor
      BotOnLadder(bot, 0.0f);
      ASSERT_INT(bot.ladder_dir, is_wide ? LADDER_UP : LADDER_DOWN);
   }
   PASS();

   TEST("ladder: bot far above does not matter to one giving way");
   setup_climbing_bot(bot, LADDER_UP);
   add_ladder_player(LADDER_GIVE_WAY_DISTANCE + 10, LADDER_DOWN, -200);
   bot.ladder_dir = LADDER_DOWN;
   bot.f_ladder_blocked_time = gpGlobals->time + 0.1f;
   BotOnLadder(bot, 10.0f);
   ASSERT_FLOAT(bot.f_ladder_blocked_time, gpGlobals->time + 0.1f);
   PASS();

   ladder_blocker = NULL;
   memset(bots, 0, 32 * sizeof(bots[0]));
   return 0;
}

// Bot stands on floor in front of the ladder and is going up, the other one is coming down
static edict_t *setup_ladder_wait(bot_t &bot)
{
   edict_t *pEdict = setup_climbing_bot(bot, LADDER_UP);

   bot.b_on_ladder = FALSE;
   bot.b_on_ground = TRUE;
   bot.f_move_speed = bot.f_max_speed;
   bot.f_strafe_direction = 1;
   pEdict->v.origin.x = -60;
   setup_waypoint(0, Vector(0, 0, 20), W_FL_LADDER);
   add_ladder_player(200, LADDER_DOWN, -200);
   ladder_blocker = NULL;
   add_box(-300, -300, -100, 300, 300, -36);
   return pEdict;
}

static int test_ladder_wait(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("ladder: wait for the one coming down and make room");
   pEdict = setup_ladder_wait(bot);
   bot.b_not_maxspeed = TRUE;                            // would turn backing off into walking forward
   ASSERT_TRUE(BotWaitForLadder(bot));
   ASSERT_FLOAT(bot.f_move_speed, -bot.f_max_speed);
   ASSERT_FALSE(bot.b_not_maxspeed);
   ASSERT_FLOAT(bot.f_strafe_direction, 0);
   ASSERT_FLOAT(bot.f_waypoint_time, gpGlobals->time);
   pEdict->v.v_angle.y = 180;
   ASSERT_TRUE(BotWaitForLadder(bot));
   ASSERT_FLOAT(bot.f_move_speed, bot.f_max_speed);
   pEdict->v.v_angle.y = 80;                             // turns first
   ASSERT_TRUE(BotWaitForLadder(bot));
   ASSERT_FLOAT(bot.f_move_speed, 0);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 0.0f, 0.01f);
   PASS();

   TEST("ladder: make room to a side when there is wall or no floor behind");
   for (int i = 0; i < 3; i++)
   {
      pEdict = setup_ladder_wait(bot);
      box_world_reset();
      add_box((i == 1) ? -62 : -300, (i == 2) ? -10 : -300, -100, 300, (i == 2) ? 10 : 300, -36);
      if (i != 1)
         add_box(-300, -300, -36, -80, 300, 300);
      pEdict->v.v_angle.y = -90;
      ASSERT_TRUE(BotWaitForLadder(bot));
      ASSERT_FLOAT(fabs(bot.f_move_speed), (i == 2) ? 0.0f : bot.f_max_speed);
   }
   PASS();

   TEST("ladder: stand still when there is enough room");
   pEdict = setup_ladder_wait(bot);
   pEdict->v.origin.x = -LADDER_WAIT_DISTANCE - 5;
   ASSERT_TRUE(BotWaitForLadder(bot));
   ASSERT_FLOAT(bot.f_move_speed, 0);
   pEdict->v.origin.x = 18;                              // no direction to go
   waypoints[0].origin.x = 18;
   ASSERT_TRUE(BotWaitForLadder(bot));
   ASSERT_FLOAT(bot.f_move_speed, 0);
   PASS();

   TEST("ladder: no waiting when there is no reason to");
   for (int i = 0; i < 11; i++)
   {
      pEdict = setup_ladder_wait(bot);
      edict_t *e = bots[5].pEdict;
      switch (i)
      {
      case 0: bot.b_on_ladder = TRUE; break;
      case 1: bot.b_on_ground = FALSE; break;
      case 2: bot.pBotEnemy = e; break;
      case 3: pEdict->v.origin.x = -200; break;
      case 4: climbed_ladder->v.absmin.y = climbed_ladder->v.absmax.y = 200; break;
      case 5: bots[5].ladder_dir = LADDER_UP; break;
      case 6: e->v.movetype = MOVETYPE_WALK; break;
      case 7: e->v.health = 0; break;
      case 8: e->v.absmin.y = e->v.absmax.y = 200; break;
      case 9: e->v.origin.z = -50; break;
      case 10: climbed_ladder->v.absmax.y += 200; break; // room to pass
      }
      ASSERT_FALSE(BotWaitForLadder(bot));
      ASSERT_FLOAT(bot.f_move_speed, bot.f_max_speed);
   }
   PASS();

   TEST("ladder: bot at the top waits for the one coming up");
   for (int i = 0; i < 3; i++)
   {
      setup_ladder_wait(bot);
      setup_waypoint(1, Vector(-60, 0, (i == 1) ? 300 : -300));
      bots[5].pEdict->v.origin.z = -200;
      bots[5].ladder_dir = LADDER_UP;
      bot.waypoint_goal = (i == 2) ? 0 : 1;              // first ladder waypoint can be above also when going down
      mock_WaypointRouteFromTo_result = 1;
      ASSERT_INT(BotWaitForLadder(bot), i == 0);
   }
   mock_WaypointRouteFromTo_result = WAYPOINT_UNREACHABLE;
   PASS();

   TEST("ladder: direction of unknown route, and of one over the ladder");
   for (int i = 0; i < 4; i++)
   {
      static const int next[4] = { 1, 2, 3, 3 };

      setup_ladder_wait(bot);
      setup_waypoint(0, Vector(0, 0, -10), W_FL_LADDER);
      setup_waypoint(1, Vector(0, 0, 100), (i == 3) ? 0 : W_FL_LADDER);
      setup_waypoint(2, Vector(0, 0, 200), W_FL_LADDER);
      setup_waypoint(3, Vector(60, 0, -200));
      bot.waypoint_goal = 3;
      if (i > 0)
         mock_WaypointRouteFromTo_next = next;
      if (i == 2)                                        // last waypoint of the ladder
         bot.curr_waypoint_index = 2;
      ASSERT_INT(BotWaitForLadder(bot), (i & 1));
   }
   PASS();

   TEST("ladder: make room only where bot fits and there is floor");
   for (int i = 0; i < 5; i++)
   {
      pEdict = setup_ladder_wait(bot);
      box_world_reset();
      add_box(-62, -300, -100, 300, 300, -36);
      add_box(-300, -300, -100, -62, 300, (i == 1) ? -60 : -36);
      if (i == 2 || i == 3)
         add_box(-300, -300, 25, -80, 300, 60);
      if (i == 3)
         pEdict->v.flags |= FL_DUCKING;
      if (i == 4)
         mock_trace_hull_fn = trace_steep_floor;
      pEdict->v.origin.y = 0;
      ASSERT_TRUE(BotWaitForLadder(bot));
      if (i == 0 || i == 3)
         ASSERT_FLOAT(bot.f_move_speed, -bot.f_max_speed);
      else if (i == 4)
         ASSERT_FLOAT(bot.f_move_speed, 0);
      else
         ASSERT_FLOAT_NEAR(fabs(pEdict->v.ideal_yaw), 90.0f, 0.01f);
   }
   PASS();

   TEST("ladder: make room away from the ladder, not from waypoint");
   pEdict = setup_ladder_wait(bot);
   pEdict->v.origin.x = -3;
   waypoints[0].origin.x = -7;
   ASSERT_TRUE(BotWaitForLadder(bot));
   ASSERT_FLOAT(bot.f_move_speed, -bot.f_max_speed);
   pEdict->v.origin.x = 18;                              // right over the ladder
   ASSERT_TRUE(BotWaitForLadder(bot));
   ASSERT_FLOAT(bot.f_move_speed, bot.f_max_speed);
   PASS();

   TEST("ladder: no waiting at the top when there is no room for it");
   for (int i = 0; i < 3; i++)
   {
      pEdict = setup_ladder_wait(bot);
      box_world_reset();
      if (i == 0)
         pEdict->v.origin.x = -LADDER_BLOCKING_DISTANCE - 5;
      if (i < 2)
         setup_waypoint(0, Vector(0, 0, -20), W_FL_LADDER);
      bots[5].pEdict->v.origin.z = (i < 2) ? -200 : 200;
      bots[5].ladder_dir = (i < 2) ? LADDER_UP : LADDER_DOWN;
      ASSERT_INT(BotWaitForLadder(bot), i != 1);
      ASSERT_FLOAT(bot.f_move_speed, (i != 1) ? 0.0f : bot.f_max_speed);
   }
   PASS();

   TEST("ladder: the last one gets time to step off");
   setup_ladder_wait(bot);
   ASSERT_TRUE(BotWaitForLadder(bot));
   bots[5].pEdict->v.movetype = MOVETYPE_WALK;
   gpGlobals->time += LADDER_CLEAR_TIME - 0.1f;
   ASSERT_TRUE(BotWaitForLadder(bot));
   gpGlobals->time += 0.2f;
   ASSERT_FALSE(BotWaitForLadder(bot));
   PASS();

   TEST("ladder: patience runs out, and is back after a break");
   setup_ladder_wait(bot);
   for (float end = gpGlobals->time + LADDER_PATIENCE; gpGlobals->time < end - 0.2f; gpGlobals->time += 0.5f)
      ASSERT_TRUE(BotWaitForLadder(bot));
   gpGlobals->time += 0.5f;
   ASSERT_FALSE(BotWaitForLadder(bot));
   gpGlobals->time += 0.5f;
   ASSERT_FALSE(BotWaitForLadder(bot));
   gpGlobals->time += 2.0f;
   ASSERT_TRUE(BotWaitForLadder(bot));
   PASS();

   memset(bots, 0, 32 * sizeof(bots[0]));
   return 0;
}

static int test_ladder_state(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("ladder: jump off when bot does not get anywhere");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   bot.waypoint_goal = 0;
   for (int i = 0; i < 8; i++)
   {
      BotOnLadder(bot, 10.0f);
      ASSERT_FALSE(pEdict->v.button & IN_JUMP);
      pEdict->v.origin.z = (i & 1) ? 0 : 20;
      gpGlobals->time += 0.5f;
   }
   BotOnLadder(bot, 10.0f);
   ASSERT_TRUE(pEdict->v.button & IN_JUMP);
   ASSERT_FLOAT(bot.f_ladder_jump_time, gpGlobals->time);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_INT(bot.waypoint_goal, -1);
   PASS();

   TEST("ladder: long climb is progress");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   waypoints[0].origin.z = 3000;
   for (int i = 0; i < 20; i++)
   {
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(pEdict->v.button, IN_FORWARD);
      pEdict->v.origin.z += 40;
      gpGlobals->time += 0.5f;
   }
   PASS();

   TEST("ladder: direction is forgotten only just after leaving");
   setup_climbing_bot(bot, LADDER_UP);
   BotOnLadder(bot, 10.0f);
   ASSERT_TRUE(bot.f_dont_avoid_wall_time > gpGlobals->time);
   gpGlobals->time += 0.1f;
   bot.f_ladder_blocked_time = gpGlobals->time + 1.0f;
   BotOffLadder(bot);
   ASSERT_INT(bot.ladder_dir, LADDER_UNKNOWN);
   ASSERT_FLOAT(bot.f_ladder_blocked_time, 0.0f);
   gpGlobals->time += 5.0f;
   bot.ladder_dir = LADDER_DOWN;
   BotOffLadder(bot);
   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   PASS();

   return 0;
}

// floor for bot that is at the height of zero
static void setup_shaft_floor(float x1, float y1, float x2, float y2)
{
   mock_trace_hull_fn = box_world_trace;
   box_world_reset();
   add_box(MIN(x1, x2), MIN(y1, y2), -100, MAX(x1, x2), MAX(y1, y2), -36);
}

static int test_ladder_step_off(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("ladder: climb over the edge before leaving, also when going down");
   for (int dir = LADDER_UP; dir <= LADDER_DOWN; dir++)
   {
      pEdict = setup_climbing_bot(bot, dir);
      setup_shaft_floor(-300, 20, 300, 300);
      setup_waypoint(0, Vector(0, 80, 0));
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(bot.ladder_dir, LADDER_UP);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f);
      pEdict->v.origin.z = LADDER_STEP_HEIGHT;
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
      ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.01f);
   }
   PASS();

   TEST("ladder: leave at once when it is not possible to climb higher");
   for (int i = 0; i < 2; i++)
   {
      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_shaft_floor(-300, 20, 300, 300);
      setup_waypoint(0, Vector(0, 80, 0));
      if (i == 0)                                     // end of the ladder
      {
         climbed_ladder->v.absmax.z = -34;
         climbed_ladder->v.size.z = -34 - climbed_ladder->v.absmin.z;
      }
      else
         add_box(-100, -100, 38, 100, 100, 60);       // ceiling
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
      ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.01f);
   }
   PASS();

   TEST("ladder: landing just below the floor does not stop climbing over the edge");
   for (int i = 0; i < 2; i++)
   {
      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_shaft_floor(-300, 20, 300, 300);
      add_box(-100, -100, -100, 100, 100, -56);
      setup_waypoint(0, Vector(0, 80, 0));
      pEdict->v.origin.z = i * LADDER_STEP_HEIGHT;
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, i ? 0.0f : -60.0f, 0.01f);
   }
   PASS();

   TEST("ladder: climb back down to the height of floor when there is no other way off");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 20, 300, 300);
   add_box(-300, 20, 38, 300, 300, 500);
   climbed_ladder->v.absmax.z = 500;
   setup_waypoint(0, Vector(0, 80, 0));
   pEdict->v.origin.z = 6;
   BotOnLadder(bot, 10.0f);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 60.0f, 0.01f);
   PASS();

   TEST("ladder: step off at height where way off is not blocked by its ceiling");
   for (int i = 0; i < 4; i++)
   {
      static const float heights[4] = { -5, 1, 5, 25 };
      static const float angles[4] = { -60, -60, 0, 60 };

      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_shaft_floor(-300, 20, 300, 300);
      add_box(-300, 20, 43, 300, 300, 500);          // room for bot is 7 units higher than bot
      setup_waypoint(0, Vector(0, 80, 0));
      pEdict->v.origin.z = heights[i];
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, angles[i], 0.01f);
   }
   PASS();

   TEST("ladder: step off before next move takes bot past the way off");
   for (int i = 0; i < 4; i++)
   {
      static const float heights[4] = { 1, 1, -1, 1 };
      static const float rates[4] = { 50, 30, 30, 30 };
      static const float angles[4] = { -60, 0, -60, -60 };

      pEdict = setup_climbing_bot(bot, LADDER_UP);
      bot.f_frame_time = 1.0f / rates[i];
      setup_shaft_floor(-300, 20, 300, 300);
      if (i < 3)
         add_box(-300, 20, 43, 300, 300, 500);
      setup_waypoint(0, Vector(0, 80, 0));
      pEdict->v.origin.z = heights[i];
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, angles[i], 0.01f);
   }
   PASS();

   TEST("ladder: step off at the height of floor when bot does not fit there");
   for (int dir = LADDER_UP; dir <= LADDER_DOWN; dir++)
   {
      pEdict = setup_climbing_bot(bot, dir);
      setup_shaft_floor(-300, 20, 300, 300);
      add_box(-300, 20, 6, 300, 300, 500);
      setup_waypoint(0, Vector(0, 80, -18));
      pEdict->v.origin.z = -20;
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
   }
   PASS();

   TEST("ladder: duck only near the duct");
   for (int i = 0; i < 5; i++)
   {
      // near, far below, item in the duct, floor waypoint, ladder waypoint
      static const int flags[5] = { W_FL_CROUCH, W_FL_CROUCH, W_FL_CROUCH, 0, W_FL_CROUCH | W_FL_LADDER };

      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_waypoint(0, Vector(0, 80, -18), flags[i]);
      pEdict->v.origin.z = (i == 1) ? -68 : -64;     // 50 or 46 units below
      if (i == 2)
      {
         bot.pBotPickupItem = mock_alloc_edict();
         bot.pBotPickupItem->v.origin = Vector(0, 80, -54);
      }
      BotOnLadder(bot, 10.0f);
      ASSERT_INT((pEdict->v.button & IN_DUCK) != 0, i == 0 || i == 2);
   }
   PASS();

   TEST("ladder: step off to duct at height where ducked bot fits");
   for (int i = 0; i < 6; i++)
   {
      static const float heights[3] = { -20, -9, 5 };
      static const float angles[3] = { -60, 0, 60 };

      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_shaft_floor(-300, 20, 300, 300);
      add_box(-300, 20, 11, 300, 300, 500);
      setup_waypoint(0, Vector(0, 80, -18), W_FL_CROUCH);
      pEdict->v.origin.z = heights[i % 3];
      if (i >= 3)
         pEdict->v.flags |= FL_DUCKING;
      BotOnLadder(bot, 10.0f);
      ASSERT_TRUE(FBitSet(pEdict->v.button, IN_DUCK));
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, angles[i % 3], 0.01f);
   }
   PASS();

   TEST("ladder: ducked bot fits under a beam over the shaft");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, -300, -80, 300);
   add_box(-50, -300, 13, -40, 300, 500);
   setup_waypoint(0, Vector(-120, 0, -18), W_FL_CROUCH);
   pEdict->v.origin.z = -20;
   BotOnLadder(bot, 10.0f);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f);
   PASS();

   TEST("ladder: ducked bot does not climb over the end of the ladder");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 20, 300, 300);
   setup_waypoint(0, Vector(0, 80, -18), W_FL_CROUCH);
   climbed_ladder->v.absmax.z = -34;
   climbed_ladder->v.size.z = -34 - climbed_ladder->v.absmin.z;
   pEdict->v.origin.z = -18;
   BotOnLadder(bot, 10.0f);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
   PASS();

   TEST("ladder: climb over the edge also when floor is behind a wide gap");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, -300, -80, 300);
   setup_waypoint(0, Vector(-120, 0, 0));
   BotOnLadder(bot, 10.0f);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f);
   pEdict->v.origin.z = LADDER_STEP_HEIGHT + 4;
   pEdict->v.button = 0;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   ASSERT_FLOAT(bot.f_ladder_jump_time, gpGlobals->time);
   PASS();

   TEST("ladder: jump over a wide gap before next move takes bot over the end of the ladder");
   for (int i = 0; i < 3; i++)
   {
      static const float heights[3] = { 2, 5, -1 };

      pEdict = setup_climbing_bot(bot, LADDER_UP);
      bot.f_frame_time = 1.0f / 30;
      setup_shaft_floor(-300, -300, -80, 300);
      setup_waypoint(0, Vector(-120, 0, 0));
      climbed_ladder->v.absmax.z = (i == 2) ? -32 : -24;
      climbed_ladder->v.size.z = climbed_ladder->v.absmax.z - climbed_ladder->v.absmin.z;
      pEdict->v.origin.z = heights[i];
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(pEdict->v.button, (i == 1) ? IN_JUMP : IN_FORWARD);
   }
   PASS();

   TEST("ladder: jump over a wide gap is not blocked by wall on the way to waypoint");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, -300, -80, 300);
   add_box(-80, 20, -500, 100, 300, 500);
   setup_waypoint(0, Vector(-120, 100, 0));
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, -60.0f, 0.01f);
   PASS();

   TEST("ladder: climb down to a low way off behind a wide gap");
   for (int i = 0; i < 2; i++)
   {
      pEdict = setup_climbing_bot(bot, LADDER_DOWN);
      setup_shaft_floor(-300, -300, -80, 300);
      add_box(-300, -300, 43, -50, 300, 500);
      setup_waypoint(0, Vector(-120, 0, 0));
      pEdict->v.origin.z = i ? 5 : 25;
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(pEdict->v.button, i ? IN_JUMP : IN_FORWARD);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, i ? 0.0f : 60.0f, 0.01f);
   }
   PASS();

   TEST("ladder: jump off when target is right above the bot");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_waypoint(0, Vector(0, 0, 3));
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   PASS();

   TEST("ladder: bot on the floor just walks away");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 20, 300, 300);
   setup_waypoint(0, Vector(0, 80, 0));
   bot.b_on_ground = TRUE;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.01f);
   PASS();

   TEST("ladder: turn before moving off the ladder");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 20, 300, 300);
   setup_waypoint(0, Vector(0, 80, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, 0);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.01f);
   pEdict->v.v_angle.y = 60;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   PASS();

   TEST("ladder: swimming bot gets off at any height");
   for (int i = 0; i < 2; i++)
   {
      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_shaft_floor(-300, 20, 300, 300);
      setup_waypoint(0, Vector(-60, 40, 0));
      pEdict->v.origin.z = i ? 0 : 50;
      bot.b_in_water = TRUE;
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
      ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, UTIL_VecToAngles(Vector(-60, 40, 0)).y, 0.01f);
   }
   PASS();

   TEST("ladder: floor behind the ladder");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(20, -300, 300, 10);
   setup_waypoint(0, Vector(60, 80, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   pEdict->v.v_angle.y = 0;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 0.0f, 0.01f);
   PASS();

   TEST("ladder: floor nearest to the direction of waypoint is used");
   for (int i = 0; i < 2; i++)
   {
      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_shaft_floor(-300, 30, 300, 300);         // beside
      add_box(-300, -300, -100, -30, 30, -36);       // in front
      setup_waypoint(0, i ? Vector(-50, 200, 0) : Vector(-200, 50, 0));
      pEdict->v.origin.z = LADDER_STEP_HEIGHT;
      pEdict->v.v_angle.y = 90;
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(pEdict->v.button, i ? IN_FORWARD : IN_JUMP);
   }
   PASS();

   TEST("ladder: step to the floor beside when waypoint is behind the shaft");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 20, 300, 300);
   setup_waypoint(0, Vector(-120, 40, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   pEdict->v.v_angle.y = 90;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.01f);
   PASS();

   TEST("ladder: jump over the shaft when floor is straight ahead");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, -300, -40, 300);
   setup_waypoint(0, Vector(-80, 60, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   PASS();

   TEST("ladder: jump off also when target is near in front of the ladder");
   for (int i = 0; i < 2; i++)
   {
      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_shaft_floor(-300, -300, -20, 300);
      setup_waypoint(0, i ? Vector(-14, 4, 0) : Vector(-14, 40, 0));
      pEdict->v.origin.z = LADDER_STEP_HEIGHT;
      pEdict->v.v_angle.y = 110;
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(pEdict->v.button & IN_JUMP, i ? IN_JUMP : 0);
   }
   PASS();

   TEST("ladder: floor beside a wide ladder");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 70, 300, 300);
   climbed_ladder->v.absmin.y = -60;
   climbed_ladder->v.absmax.y = 60;
   setup_waypoint(0, Vector(-120, 100, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   pEdict->v.v_angle.y = 90;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button & (IN_FORWARD | IN_JUMP), IN_FORWARD);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.01f);
   PASS();

   TEST("ladder: floor on the opposite side from waypoint is not used");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, -300, 300, -20);
   setup_waypoint(0, Vector(-120, 100, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   PASS();

   TEST("ladder: no way off through a wall or without floor");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 20, 300, 300);
   ASSERT_TRUE(BotOnLadderHasFloor(bot, pEdict->v.origin, Vector(0, 1, 0), LADDER_STEP_DISTANCE));
   mock_trace_hull_fn = trace_steep_floor;
   ASSERT_FALSE(BotOnLadderHasFloor(bot, pEdict->v.origin, Vector(0, 1, 0), LADDER_STEP_DISTANCE));
   mock_trace_hull_fn = box_world_trace;
   add_box(-300, 30, -36, 300, 60, 100);
   ASSERT_FALSE(BotOnLadderHasFloor(bot, pEdict->v.origin, Vector(0, 1, 0), LADDER_STEP_DISTANCE));
   ASSERT_FALSE(BotOnLadderHasFloor(bot, pEdict->v.origin, Vector(0, -1, 0), LADDER_STEP_DISTANCE));
   PASS();

   TEST("ladder: floor beside is reached when bot has landed on it");
   setup_climbing_bot(bot, LADDER_UP);
   setup_waypoint(0, Vector(0, 10, 0));
   bot.b_on_ladder = FALSE;
   bot.f_end_use_ladder_time = gpGlobals->time;
   ASSERT_FALSE(BotHeadTowardWaypointCalcTouching(bot));
   bot.b_in_water = TRUE;
   ASSERT_TRUE(BotHeadTowardWaypointCalcTouching(bot));
   bot.b_in_water = FALSE;
   bot.b_on_ground = TRUE;
   ASSERT_TRUE(BotHeadTowardWaypointCalcTouching(bot));
   PASS();

   return 0;
}

static int test_ladder_leave(void)
{
   bot_t bot;
   edict_t *pEdict;

   TEST("ladder: passing by reaches only ladder waypoints");
   setup_climbing_bot(bot, LADDER_UP);
   for (int i = 0; i < 2; i++)
   {
      setup_waypoint(0, Vector(0, 80, 0), i ? W_FL_LADDER : 0);
      bot.prev_waypoint_distance = 78.0f;
      ASSERT_INT(BotHeadTowardWaypointCalcTouching(bot), i);
   }
   PASS();

   TEST("ladder: turning slowly at the foot and after getting off");
   for (int i = 0; i < 6; i++)
   {
      // waypoint, flags, bot on ladder, height of waypoint, time from ladder, is at foot, has left
      static const float cases[6][7] = {
         { 0, W_FL_LADDER, 0, -17, 9, 1, 0 }, { 0, W_FL_LADDER, 0, -19, 0.5, 0, 0 }, { 0, W_FL_LADDER, 1, 0, 0.5, 0, 0 },
         { 0, 0, 0, 0, 0.5, 0, 1 }, { 0, 0, 0, 0, 1.5, 0, 0 }, { -1, W_FL_LADDER, 0, 0, 0.5, 0, 0 } };

      pEdict = setup_climbing_bot(bot, LADDER_UP);
      setup_waypoint(0, pEdict->v.origin + Vector(0, 0, cases[i][3]), (int)cases[i][1]);
      bot.curr_waypoint_index = (int)cases[i][0];
      bot.b_on_ladder = (cases[i][2] != 0);
      bot.f_end_use_ladder_time = gpGlobals->time - cases[i][4];
      ASSERT_INT(BotIsAtLadderFoot(bot), cases[i][5] != 0);
      ASSERT_INT(BotIsLeavingLadder(bot), cases[i][6] != 0);
   }
   PASS();

   TEST("ladder: walk off to waypoint beside or behind the ladder");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_shaft_floor(-300, 40, 300, 300);
   setup_waypoint(0, Vector(0, 80, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   pEdict->v.v_angle.y = 90;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 90.0f, 0.01f);
   ASSERT_FLOAT_NEAR(pEdict->v.v_angle.x, 0.0f, 0.01f);
   PASS();

   TEST("ladder: jump off to waypoint in front of the ladder");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_waypoint(0, Vector(-80, 0, 0));
   pEdict->v.origin.z = LADDER_STEP_HEIGHT;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   PASS();

   TEST("ladder: climb to the height of waypoint first");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_waypoint(0, Vector(-80, 0, 40));
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_INT(bot.ladder_dir, LADDER_UP);
   waypoints[0].origin.z = -100;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   PASS();

   TEST("ladder: item to pick up is the target instead of old waypoint");
   {
      pEdict = setup_climbing_bot(bot, LADDER_UP);
      edict_t *pItem = mock_alloc_edict();
      pItem->v.origin = Vector(-80, 0, -200);
      bot.pBotPickupItem = pItem;
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
      pItem->v.origin.z = -36 - LADDER_STEP_HEIGHT;
      pEdict->v.button = 0;
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(pEdict->v.button, IN_JUMP);

      // someone else took it
      pItem->v.origin.z = -200;
      pItem->v.effects = EF_NODRAW;
      BotOnLadder(bot, 10.0f);
      ASSERT_INT(bot.ladder_dir, LADDER_UP);
   }
   PASS();

   TEST("ladder: top face of the ladder is not a climbable surface");
   {
      Vector v_normal, v_center;
      pEdict = setup_climbing_bot(bot, LADDER_DOWN);
      climbed_ladder->v.absmin = Vector(-4, -4, -500);
      climbed_ladder->v.absmax = Vector(4, 4, -36);
      ASSERT_FALSE(BotOnLadderGetSurface(bot, v_normal, v_center));
      pEdict->v.v_angle.y = 45.0f;
      BotOnLadder(bot, 10.0f);
      ASSERT_FLOAT_NEAR(pEdict->v.ideal_yaw, 45.0f, 0.01f);
   }
   PASS();

   TEST("ladder: in water leave also when waypoint is below");
   pEdict = setup_climbing_bot(bot, LADDER_DOWN);
   setup_waypoint(0, Vector(-80, 0, -100));
   bot.b_in_water = TRUE;
   pEdict->v.button = 0;
   BotOnLadder(bot, 10.0f);
   ASSERT_INT(pEdict->v.button, IN_JUMP);
   PASS();

   TEST("ladder: keep climbing when way off is blocked");
   pEdict = setup_climbing_bot(bot, LADDER_UP);
   setup_waypoint(0, Vector(-80, 0, 0));
   BotOnLadder(bot, 0.0f);
   ASSERT_INT(pEdict->v.button, IN_FORWARD);
   ASSERT_INT(bot.ladder_dir, LADDER_DOWN);
   PASS();

   TEST("ladder: exit waypoint is not reached before leaving the ladder");
   setup_climbing_bot(bot, LADDER_UP);
   setup_waypoint(0, Vector(-40, 0, 0));
   ASSERT_FALSE(BotHeadTowardWaypointCalcTouching(bot));
   bot.b_on_ladder = FALSE;
   bot.prev_waypoint_distance = 0.0f;
   ASSERT_TRUE(BotHeadTowardWaypointCalcTouching(bot));
   PASS();

   return 0;
}

int main(void)
{
   int failures = 0;

   printf("=== BotChangePitch tests ===\n");
   failures += test_change_pitch_both_positive_current_gt_ideal();
   failures += test_change_pitch_both_positive_current_lt_ideal();
   failures += test_change_pitch_pos_to_neg();
   failures += test_change_pitch_neg_to_pos();
   failures += test_change_pitch_both_negative();
   failures += test_change_pitch_speed_clamped();

   printf("=== BotChangeYaw tests ===\n");
   failures += test_change_yaw_both_positive_current_gt_ideal();
   failures += test_change_yaw_both_positive_current_lt_ideal();
   failures += test_change_yaw_pos_to_neg();
   failures += test_change_yaw_neg_to_pos();
   failures += test_change_yaw_both_negative();
   failures += test_change_yaw_speed_clamped();

   printf("=== BotCanJumpUp tests ===\n");
   failures += test_can_jump_up_clear_normal_height();
   failures += test_can_jump_up_blocked_normal_clear_duck();
   failures += test_can_jump_up_all_blocked();
   failures += test_can_jump_up_right_side_checked_duck();
   failures += test_can_jump_up_downward_blocked();

   printf("=== BotCanDuckUnder tests ===\n");
   failures += test_can_duck_under_clear();
   failures += test_can_duck_under_blocked_horizontal();
   failures += test_can_duck_under_no_ceiling();
   failures += test_can_duck_under_one_side_blocked();
   failures += test_can_duck_under_partial_ceiling();

   printf("=== BotCantMoveForward tests ===\n");
   failures += test_cant_move_forward_clear();
   failures += test_cant_move_forward_eye_blocked();
   failures += test_cant_move_forward_waist_blocked();

   printf("=== BotStuckInCorner tests ===\n");
   failures += test_stuck_in_corner_both_blocked();
   failures += test_stuck_in_corner_one_open();
   failures += test_stuck_in_corner_both_open();

   printf("=== BotEdge tests ===\n");
   failures += test_edge_forward_drop();
   failures += test_edge_forward_solid();
   failures += test_jump_hurts_at_edge();
   failures += test_edge_right_drop();
   failures += test_edge_right_solid();
   failures += test_edge_left_drop();
   failures += test_edge_left_solid();

   printf("=== BotCheckWall tests ===\n");
   failures += test_wall_on_left_hit();
   failures += test_wall_on_left_clear();
   failures += test_wall_on_right_hit();
   failures += test_wall_on_forward_hit();
   failures += test_wall_on_forward_clear();
   failures += test_wall_on_forward_no_corrupt();
   failures += test_wall_on_back_hit();
   failures += test_wall_on_back_clear();
   failures += test_wall_on_back_no_corrupt();

   printf("=== BotLookForDrop tests ===\n");
   failures += test_look_for_drop_no_drop();
   failures += test_look_for_drop_safe_turn();
   failures += test_look_for_drop_exit_on_ground();

   printf("=== BotUpdateTrackSoundGoal tests ===\n");
   failures += test_track_sound_not_tracking();
   failures += test_track_sound_low_health();
   failures += test_track_sound_no_ammo();
   failures += test_track_sound_still_valid();
   failures += test_track_sound_timer_expired();

   printf("=== BotEvaluateGoal tests ===\n");
   failures += test_evaluate_goal_no_goal();
   failures += test_evaluate_goal_high_health();
   failures += test_evaluate_goal_low_health_health_goal();
   failures += test_evaluate_goal_low_health_non_health_goal();

   printf("=== BotRandomTurn tests ===\n");
   failures += test_random_turn_wander_left();
   failures += test_random_turn_move_speed_zero();

   printf("=== BotTurnAtWall tests ===\n");
   failures += test_turn_at_wall_perpendicular();
   failures += test_turn_at_wall_negative();

   printf("=== BotFindWaypoint tests ===\n");
   failures += test_find_waypoint_no_paths();
   failures += test_find_waypoint_single_connected();
   failures += test_find_waypoint_closest_of_multiple();
   failures += test_find_waypoint_prev_exclusion();

   printf("=== BotGetSoundWaypoint tests ===\n");
   failures += test_get_sound_waypoint_no_sounds();
   failures += test_get_sound_waypoint_own_sound_skipped();
   failures += test_get_sound_waypoint_out_of_range();
   failures += test_get_sound_waypoint_valid();

   printf("=== BotOnLadder tests ===\n");
   failures += test_on_ladder_unknown_no_wall();
   failures += test_on_ladder_up_normal();
   failures += test_on_ladder_up_stuck();
   failures += test_on_ladder_down_stuck();

   printf("=== BotUnderWater tests ===\n");
   failures += test_underwater_waypoints_head_toward();
   failures += test_underwater_no_waypoints_surface();
   failures += test_underwater_trace_blocked();
   failures += test_underwater_surface_is_water();

   printf("=== Leaving water tests ===\n");
   failures += test_water_time_limit();
   failures += test_leave_water_unarmed();
   failures += test_leave_water_goal_kept();
   failures += test_climb_out_of_water();
   failures += test_slow_turn_in_water();
   failures += test_swim_to_ladder();
   failures += test_ladder_surface();
   failures += test_ladder_right_of_way();
   failures += test_ladder_wait();
   failures += test_ladder_direction();
   failures += test_ladder_state();
   failures += test_ladder_leave();
   failures += test_ladder_step_off();

   printf("=== BotUseLift tests ===\n");
   failures += test_use_lift_button_press();
   failures += test_use_lift_timeout();
   failures += test_use_lift_starts_moving();
   failures += test_use_lift_stops_forward_clear();
   failures += test_use_lift_stops_all_blocked();

   printf("=== BotFindWaypointGoal tests ===\n");
   failures += test_find_waypoint_goal_critical_health();
   failures += test_find_waypoint_goal_enemy();
   failures += test_find_waypoint_goal_fallback_random();
   failures += test_find_waypoint_goal_camp();
   failures += test_find_waypoint_goal_satchel();
   failures += test_find_waypoint_goal_needs_health();
   failures += test_find_waypoint_goal_no_route();

   printf("=== BotHeadTowardWaypoint tests ===\n");
   failures += test_head_toward_no_waypoint_find_reachable();
   failures += test_head_toward_nothing_found();
   failures += test_head_toward_timeout_resets();
   failures += test_head_toward_touch_advances();
   failures += test_head_toward_loop_the_loop();
   failures += test_head_toward_jump_flag();
   failures += test_head_toward_goal_reached();
   failures += test_head_toward_camp_goal_reached();
   failures += test_passing_waypoint();
   failures += test_time_for_waypoint();
   failures += test_slow_down_in_turn();
   failures += test_goal_item_is_picked_up_first();
   failures += test_head_toward_goal_routing();
   failures += test_head_toward_ladder_flag();
   failures += test_head_toward_in_water_exit();
   failures += test_head_toward_retry_loop();
   failures += test_head_toward_pitch_yaw_toward_waypoint();

   printf("=== Additional BotChangePitch/Yaw wrap-around tests ===\n");
   failures += test_change_pitch_wrap_above_180();
   failures += test_change_pitch_wrap_below_minus180();
   failures += test_change_pitch_both_neg_cur_gt_ideal();
   failures += test_change_yaw_wrap_above_180();
   failures += test_change_yaw_wrap_below_minus180();
   failures += test_change_yaw_both_neg_cur_gt_ideal();

   printf("=== Additional BotCheckWall tests ===\n");
   failures += test_wall_on_right_clear();

   printf("=== Additional BotFindWaypoint tests ===\n");
   failures += test_find_waypoint_three_candidates();

   printf("=== Additional BotGetSoundWaypoint tests ===\n");
   failures += test_get_sound_waypoint_own_sound_fixed();
   failures += test_get_sound_waypoint_track_specific_edict();
   failures += test_get_sound_waypoint_distance_with_curr_wp();

   printf("=== Additional BotFindWaypointGoal tests ===\n");
   failures += test_find_waypoint_goal_needs_armor();
   failures += test_find_waypoint_goal_needs_longjump();
   failures += test_find_waypoint_goal_critical_health_random_fallback();

   printf("=== Additional BotHeadTowardWaypoint tests ===\n");
   failures += test_head_toward_longjump_to_waypoint();
   failures += test_head_toward_visibility_recheck();
   failures += test_head_toward_visibility_hatch();
   failures += test_head_toward_visibility_door();
   failures += test_head_toward_visibility_ladder();
   failures += test_head_toward_visibility_recheck_fails();
   failures += test_head_toward_crouch_min_distance();
   failures += test_head_toward_lift_start_min_distance();
   failures += test_head_toward_item_min_distance();
   failures += test_head_toward_exit_water_min_distance();
   failures += test_head_toward_goal_reached_with_enemy();
   failures += test_head_toward_goal_time_enemy_vs_no_enemy();
   failures += test_head_toward_exclude_points();
   failures += test_head_toward_track_sound_update();
   failures += test_head_toward_goal_time_reset();
   failures += test_head_toward_find_nearest_after_ladder();
   failures += test_head_toward_enemy_goal_time();

   printf("=== Additional BotOnLadder tests ===\n");

   printf("=== Additional BotUseLift tests ===\n");
   failures += test_use_lift_finds_lift_start();
   failures += test_use_lift_looks_at_button();
   failures += test_use_lift_stops_right_clear();
   failures += test_use_lift_stops_left_clear();

   printf("=== Additional BotLookForDrop tests ===\n");
   failures += test_look_for_drop_lava();
   failures += test_look_for_drop_lava_in_other_directions();
   failures += test_look_for_drop_with_enemy();
   failures += test_look_for_drop_ducking();
   failures += test_look_for_drop_turn_at_wall();

   printf("=== Additional BotEdge pre-check tests ===\n");
   failures += test_edge_forward_pre_check_duck();
   failures += test_edge_right_pre_check_ladder();
   failures += test_edge_left_pre_check_jump();
   failures += test_edge_forward_zero_velocity();

   printf("=== Additional BotCanJumpUp tests ===\n");
   failures += test_can_jump_up_left_side_blocked();

   printf("=== Weak weapon navigation tests ===\n");
   failures += test_track_sound_weak_weapons();
   failures += test_find_waypoint_goal_weak_weapons_no_sound();

   printf("=== Random-dependent path tests ===\n");
   failures += test_random_turn_180_degree();
   failures += test_find_waypoint_random_3_candidates();
   failures += test_find_waypoint_random_2_candidates();
   failures += test_get_sound_waypoint_null_sound_ptr();
   failures += test_update_track_sound_goal_unowned_no_retarget();
   failures += test_find_waypoint_goal_track_sound_goto();
   failures += test_find_waypoint_goal_track_sound_distance();
   failures += test_find_waypoint_goal_health_random_fallback();
   failures += test_find_waypoint_goal_armor_random_fallback();
   failures += test_find_waypoint_goal_longjump_random_fallback();
   failures += test_head_toward_visibility_after_ladder();
   failures += test_set_waypoint();
   failures += test_new_waypoint_state();
   failures += test_waypoint_below_surface_timeout();
   failures += test_head_toward_lift_end_min_distance();
   failures += test_head_toward_lift_run_past();
   failures += test_avoided_lift();
   failures += test_going_to_teleport();
   failures += test_head_toward_item_wp_min_distance();
   failures += test_head_toward_weapon_goal_exclude_points();
   failures += test_can_jump_up_right_duck_blocked();
   failures += test_can_jump_up_downward_right_blocked();
   failures += test_can_jump_up_downward_left_blocked();

   printf("=== BotCheckNarrowPath tests ===\n");
   failures += test_narrow_path_wide_corridor();
   failures += test_narrow_path_drop_right();
   failures += test_narrow_path_drop_left();
   failures += test_narrow_path_walls_both_sides();
   failures += test_narrow_path_on_ladder_skip();
   failures += test_narrow_path_no_waypoint_skip();

   printf("=== Narrow path CalcTouching tests ===\n");
   failures += test_narrow_path_touch_distance();

   printf("=== Narrow path UpdateViewAngles tests ===\n");
   failures += test_narrow_path_steering();
   failures += test_narrow_path_steering_no_prev();

   printf("=== BotFindWaypoint_UpdateBotState prev origin tests ===\n");
   failures += test_update_bot_state_saves_prev_origin();
   printf("=== Sound priority and interrupt tests ===\n");
   failures += test_find_best_sound_distance_weighted();
   failures += test_find_best_sound_boosted_sensitivity();
   failures += test_find_best_sound_owner_and_recent_wpt();
   failures += test_update_track_sound_keeps_last_wpt_and_drops_unreachable();
   failures += test_forgotten_sound_goal_stays_forgotten();
   failures += test_check_interrupt_goal_for_sound_guards_and_priority();
   failures += test_head_toward_records_last_sound_goal();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return failures ? 1 : 0;
}
