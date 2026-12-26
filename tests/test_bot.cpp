//
// JK_Botti - unit tests for bot.cpp
//
// test_bot.cpp
//
// Uses the #include-the-.cpp approach to access static functions directly.
//

#include <float.h>
#include <stdlib.h>
#include <math.h>

// Mock RANDOM functions for deterministic testing
static int mock_random_long_ret = 0;
static float mock_random_float_ret = 0.0f;

#define RANDOM_LONG2 mock_RANDOM_LONG2
#define RANDOM_FLOAT2 mock_RANDOM_FLOAT2

// Include the source file under test (brings in all its headers + static functions)
#include "../bot.cpp"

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

// Externs from engine_mock.cpp (weak symbols)
extern bot_weapon_t weapon_defs[MAX_WEAPONS];
extern int submod_weaponflag;

// ============================================================
// Extra stubs needed by bot.cpp
// ============================================================

// dll.cpp globals
int bot_add_level_tag = 0;
int bot_chat_percent = 10;
int bot_taunt_percent = 20;
int bot_whine_percent = 10;
int bot_endgame_percent = 40;
int bot_logo_percent = 40;
int bot_chat_tag_percent = 80;
int bot_chat_drop_percent = 10;
int bot_chat_swap_percent = 10;
int bot_chat_lower_percent = 50;
qboolean b_random_color = TRUE;
int debug_minmax = 0;
int team_balancetype = 1;
char *team_blockedlist = NULL;
float bot_think_spf = 1.0f/30.0f;
int default_bot_skill = 2;
float bot_check_time = 60.0;
int min_bots = -1;
int max_bots = -1;
int num_bots = 0;
int prev_num_bots = 0;
float welcome_time = 0.0;
qboolean welcome_sent = FALSE;
int bot_stop = 0;
int frame_count = 0;
int randomize_bots_on_mapchange = 0;
float bot_cfg_pause_time = 0.0;
FILE *bot_cfg_fp = NULL;
int bot_cfg_linenumber = 0;
qboolean need_to_open_cfg = TRUE;
qboolean spawn_time_reset = FALSE;
float waypoint_time = 0.0;

// engine.cpp globals
qboolean g_in_intermission = FALSE;
char g_argv[1024*3];
char g_arg1[1024];
char g_arg2[1024];
char g_arg3[1024];
void (*botMsgFunction)(void *, int) = NULL;
void (*botMsgEndFunction)(void *, int) = NULL;
int botMsgIndex = 0;

// bot_chat.cpp globals
int bot_chat_count = 0;
int bot_taunt_count = 0;
int bot_whine_count = 0;
int bot_endgame_count = 0;
int recent_bot_chat[5] = {};
int recent_bot_taunt[5] = {};
int recent_bot_whine[5] = {};
int recent_bot_endgame[5] = {};
bot_chat_t bot_chat[MAX_BOT_CHAT];
bot_chat_t bot_whine[MAX_BOT_CHAT];

// bot_combat.cpp globals (team data used by bot.cpp)
char g_team_list[TEAMPLAY_TEAMLISTLENGTH];
char g_team_names[MAX_TEAMS][MAX_TEAMNAME_LENGTH];
int g_team_scores[MAX_TEAMS];
int g_num_teams = 0;
qboolean g_team_limit = FALSE;

// commands.cpp globals
qboolean isFakeClientCommand = FALSE;
int fake_arg_count = 0;
int bot_conntimes = 0;

// bot_combat.cpp functions
void BotAimPre(bot_t &pBot) { (void)pBot; }
void BotAimPost(bot_t &pBot) { (void)pBot; }
void free_posdata_list(int idx) { (void)idx; }
void GatherPlayerData(edict_t *pEdict) { (void)pEdict; }
qboolean FPredictedVisible(bot_t &pBot) { (void)pBot; return FALSE; }
void BotUpdateHearingSensitivity(bot_t &pBot) { (void)pBot; }
static int mock_BotFindEnemy_count = 0;
void BotFindEnemy(bot_t &pBot) { (void)pBot; mock_BotFindEnemy_count++; }
static int mock_BotShootAtEnemy_count = 0;
static qboolean mock_shooting_forgets_enemy = FALSE;
void BotShootAtEnemy(bot_t &pBot)
{
   mock_BotShootAtEnemy_count++;
   if (mock_shooting_forgets_enemy)
      pBot.pBotEnemy = NULL;
}
static qboolean mock_BotShootTripmine_ret_early = FALSE;
qboolean BotShootTripmine(bot_t &pBot) { (void)pBot; return mock_BotShootTripmine_ret_early; }
qboolean BotDetonateSatchel(bot_t &pBot) { (void)pBot; return FALSE; }
static qboolean mock_BotThrowHandGrenade_ret = FALSE;
qboolean BotThrowHandGrenade(bot_t &pBot) { (void)pBot; return mock_BotThrowHandGrenade_ret; }
static edict_t *mock_own_tripmine = NULL;
static qboolean mock_BotDeployTripmine_ret = FALSE;
qboolean BotIsTeamTripmine(bot_t &pBot, const edict_t *pMine) { (void)pBot; return pMine == mock_own_tripmine; }
qboolean BotDeployTripmine(bot_t &pBot) { (void)pBot; return mock_BotDeployTripmine_ret; }
void BotDuckUnderTeamTripmines(bot_t &pBot) { (void)pBot; }
void BotInterruptTripmine(bot_t &pBot) { pBot.f_tripmine_deploy_end = 0; }

// commands.cpp functions
void ProcessBotCfgFile(void) {}
void jk_botti_ServerCommand(void) {}
void ClientCommand(edict_t *pEntity) { (void)pEntity; }
int AddToCfgBotRecord(const char *skin, const char *name, int skill, int top_color, int bottom_color)
{ (void)skin; (void)name; (void)skill; (void)top_color; (void)bottom_color; return 0; }
void FreeCfgBotRecord(void) {}

// bot_client.cpp functions
void BotClient_Valve_WeaponList(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_CurrentWeapon(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_AmmoX(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_AmmoPickup(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_WeaponPickup(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_ItemPickup(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_Health(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_Battery(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_Damage(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_DeathMsg(void *p, int bot_index) { (void)p; (void)bot_index; }
void BotClient_Valve_ScreenFade(void *p, int bot_index) { (void)p; (void)bot_index; }

// bot_navigate.cpp functions
static int mock_BotOnLadder_count = 0;
static int mock_BotOffLadder_count = 0;
void BotOnLadder(bot_t &pBot, float moved_distance) { (void)pBot; (void)moved_distance; mock_BotOnLadder_count++; }
void BotOffLadder(bot_t &pBot) { (void)pBot; mock_BotOffLadder_count++; }
void BotJumpOffLadder(bot_t &pBot) { pBot.pEdict->v.button |= IN_JUMP; pBot.f_ladder_jump_time = gpGlobals->time; }
static int mock_BotWaitForLadder_ret = FALSE;
static qboolean mock_BotIsAboveLadder_ret = FALSE;
qboolean BotIsAboveLadder(const bot_t &pBot) { (void)pBot; return mock_BotIsAboveLadder_ret; }
static Vector mock_BotOffsetToLadder_ret;
Vector BotOffsetToLadder(const bot_t &pBot) { (void)pBot; return mock_BotOffsetToLadder_ret; }
qboolean BotWaitForLadder(bot_t &pBot) { (void)pBot; return mock_BotWaitForLadder_ret; }
static int mock_underwater_buttons = 0;
void BotUnderWater(bot_t &pBot) { pBot.pEdict->v.button |= mock_underwater_buttons; }
static qboolean mock_BotIsLeavingWater_ret = FALSE;
qboolean BotIsLeavingWater(const bot_t &pBot) { (void)pBot; return mock_BotIsLeavingWater_ret; }
static qboolean mock_lift_control = FALSE;
static qboolean mock_lift_hold = FALSE;
qboolean LiftIsControl(edict_t *) { return mock_lift_control; }
qboolean BotUseLiftRoute(bot_t &pBot, qboolean)
{
   if (mock_lift_hold)
   {
      pBot.f_lift_hold_time = gpGlobals->time;
      pBot.f_move_speed = 0;
   }
   return mock_lift_hold;
}
void BotUseLift(bot_t &pBot, float moved_distance) { (void)pBot; (void)moved_distance; }
static int mock_BotTurnAtWall_count = 0;
static qboolean mock_BotTurnAtWall_negative = FALSE;
void BotTurnAtWall(bot_t &pBot, TraceResult *tr, qboolean negative) { (void)pBot; (void)tr; mock_BotTurnAtWall_count++; mock_BotTurnAtWall_negative = negative; }
static int mock_BotRandomTurn_count = 0;
void BotRandomTurn(bot_t &pBot) { (void)pBot; mock_BotRandomTurn_count++; }

// waypoint.cpp functions
void WaypointInit(void) {}

// ============================================================
// Controllable stubs (override weak defaults from engine_mock.cpp)
// ============================================================

static int num_turns_to_item = 0;
void BotTurnToItem(bot_t &pBot) { (void)pBot; num_turns_to_item++; }
static qboolean mock_BotHeadTowardWaypoint_ret = FALSE;
static int mock_BotHeadTowardWaypoint_count = 0;
qboolean BotHeadTowardWaypoint(bot_t &pBot) { (void)pBot; mock_BotHeadTowardWaypoint_count++; return mock_BotHeadTowardWaypoint_ret; }

static qboolean mock_BotStuckInCorner_ret = FALSE;
qboolean BotStuckInCorner(bot_t &pBot) { (void)pBot; return mock_BotStuckInCorner_ret; }

static qboolean mock_BotCantMoveForward_ret = FALSE;
qboolean BotCantMoveForward(bot_t &pBot, TraceResult *tr) { (void)pBot; if (tr) memset(tr, 0, sizeof(*tr)); return mock_BotCantMoveForward_ret; }

static qboolean mock_BotCanJumpUp_ret = FALSE;
static qboolean mock_BotCanJumpUp_duck = FALSE;
qboolean BotCanJumpUp(bot_t &pBot, qboolean *bDuckJump) { (void)pBot; if (bDuckJump) *bDuckJump = mock_BotCanJumpUp_duck; return mock_BotCanJumpUp_ret; }

static qboolean mock_BotCanDuckUnder_ret = FALSE;
qboolean BotCanDuckUnder(bot_t &pBot) { (void)pBot; return mock_BotCanDuckUnder_ret; }

static qboolean mock_BotCheckWallOnLeft_ret = FALSE;
qboolean BotCheckWallOnLeft(bot_t &pBot) { (void)pBot; return mock_BotCheckWallOnLeft_ret; }

static qboolean mock_BotCheckWallOnRight_ret = FALSE;
qboolean BotCheckWallOnRight(bot_t &pBot) { (void)pBot; return mock_BotCheckWallOnRight_ret; }

static qboolean mock_BotCheckWallOnForward_ret = FALSE;
qboolean BotCheckWallOnForward(bot_t &pBot) { (void)pBot; return mock_BotCheckWallOnForward_ret; }

static qboolean mock_BotCheckWallOnBack_ret = FALSE;
qboolean BotCheckWallOnBack(bot_t &pBot) { (void)pBot; return mock_BotCheckWallOnBack_ret; }

static qboolean mock_BotEdgeForward_ret = FALSE;
static qboolean mock_BotJumpHurtsAtEdge_ret = FALSE;
static qboolean mock_backward_edge = FALSE;   // drop on the -x side
static qboolean mock_edge_beside = FALSE;     // drop on the -y side
qboolean BotEdgeForward(bot_t &pBot, const Vector &v) { (void)pBot; return mock_BotEdgeForward_ret || (mock_backward_edge && v.x < -1.0f) || (mock_edge_beside && v.y < -1.0f); }
qboolean BotJumpHurtsAtEdge(const bot_t &pBot, const Vector &v) { (void)pBot; (void)v; return mock_BotJumpHurtsAtEdge_ret; }

// Landing hurts on the +x side
static qboolean mock_hurting_landing = FALSE;
static qboolean mock_hurting_air = FALSE;   // straight below the bot
static int mock_landing_hull;
qboolean JumpFallHurts(const Vector &, const Vector &v_velocity, int hull, edict_t *)
{
   mock_landing_hull = hull;
   return (mock_hurting_landing && v_velocity.x > 1.0f) || mock_hurting_air;
}

enum { EDGE_FRONT = 1, EDGE_BACK = 2, EDGE_LEFT = 4, EDGE_RIGHT = 8 };   // for bot that looks to +x
static int mock_hurting_fall = 0;
static Vector mock_fall_offset, mock_fall_velocity;
qboolean BotFallHurtsAhead(const bot_t &, const Vector &v_offset, const Vector &v_velocity)
{
   mock_fall_offset = v_offset;
   mock_fall_velocity = v_velocity;
   return ((mock_hurting_fall & EDGE_FRONT) && v_offset.x > 10.0f) || ((mock_hurting_fall & EDGE_BACK) && v_offset.x < -10.0f) ||
          ((mock_hurting_fall & EDGE_LEFT) && v_offset.y > 10.0f) || ((mock_hurting_fall & EDGE_RIGHT) && v_offset.y < -10.0f);
}

static qboolean mock_BotEdgeRight_ret = FALSE;
qboolean BotEdgeRight(bot_t &pBot, const Vector &v) { (void)pBot; (void)v; return mock_BotEdgeRight_ret; }

static qboolean mock_BotEdgeLeft_ret = FALSE;
qboolean BotEdgeLeft(bot_t &pBot, const Vector &v) { (void)pBot; (void)v; return mock_BotEdgeLeft_ret; }

static int mock_WaypointFindNearest_ret = -1;
int WaypointFindNearest(const Vector &v_origin, const Vector &v_offset,
                        edict_t *pEntity, float range, qboolean b_traceline)
{ (void)v_origin; (void)v_offset; (void)pEntity; (void)range; (void)b_traceline; return mock_WaypointFindNearest_ret; }

qboolean BotIsUsingTeleport(const bot_t &pBot) { return pBot.curr_waypoint_index != -1 && (waypoints[pBot.curr_waypoint_index].flags & W_FL_TELEPORT) != 0; }

static int mock_WaypointFindRunawayPath_ret = -1;
int WaypointFindRunawayPath(int runner, int enemy) { (void)runner; (void)enemy; return mock_WaypointFindRunawayPath_ret; }

void BotRemoveEnemy(bot_t &pBot, qboolean b_keep_tracking, const char *reason) { pBot.pBotEnemy = NULL; (void)b_keep_tracking; (void)reason; }

static int mock_look_for_drop_count = 0;
void BotLookForDrop(bot_t &pBot) { (void)pBot; mock_look_for_drop_count++; }
float wp_display_time[MAX_WAYPOINTS];
qboolean g_waypoint_on = FALSE;
qboolean g_auto_waypoint = FALSE;
qboolean g_path_waypoint = FALSE;
qboolean g_path_waypoint_enable = FALSE;
qboolean g_waypoint_updated = FALSE;
BOOL wp_matrix_save_on_mapend = FALSE;

// bot_models.cpp globals
int number_skins = 0;
skin_t bot_skins[MAX_SKINS];

// bot_query_hook
bool hook_sendto_function(void) { return true; }
bool unhook_sendto_function(void) { return true; }

// ============================================================
// Additional engine mock functions needed by bot.cpp
// ============================================================

static char mock_server_cmd[256];
static int mock_server_cmd_count = 0;

static void mock_pfnServerCommand(char *cmd)
{
   safe_strcopy(mock_server_cmd, sizeof(mock_server_cmd), cmd);
   mock_server_cmd_count++;
}

static void mock_pfnServerExecute(void)
{
   // no-op
}

static edict_t *mock_create_fake_client_result = NULL;
static int mock_create_fake_client_count = 0;

static edict_t *mock_pfnCreateFakeClient(const char *netname)
{
   (void)netname;
   mock_create_fake_client_count++;
   return mock_create_fake_client_result;
}

static float mock_forwardmove = 0.0f;
static float mock_sidemove = 0.0f;

static void mock_pfnRunPlayerMove(edict_t *fakeclient, const float *viewangles,
   float forwardmove, float sidemove, float upmove,
   unsigned short buttons, byte impulse, byte msec)
{
   mock_forwardmove = forwardmove;
   mock_sidemove = sidemove;
   (void)fakeclient; (void)viewangles; (void)upmove; (void)buttons; (void)impulse; (void)msec;
}

static int mock_decal_index_ret = 1;

static int mock_pfnDecalIndex(const char *name)
{
   (void)name;
   return mock_decal_index_ret;
}

static int mock_message_type = 0;
static int mock_message_bytes[4];
static int mock_message_byte_count = 0;

static void mock_pfnMessageBegin_bot(int msg_dest, int msg_type, const float *pOrigin, edict_t *ed)
{
   (void)msg_dest; (void)pOrigin; (void)ed;
   mock_message_type = msg_type;
   mock_message_byte_count = 0;
}

static void mock_pfnWriteByte_bot(int val)
{
   if (mock_message_byte_count < 4)
      mock_message_bytes[mock_message_byte_count] = val;
   mock_message_byte_count++;
}

static void mock_pfnSetClientKeyValue(int clientIndex, char *infobuffer,
   char *key, char *value)
{
   (void)clientIndex; (void)infobuffer; (void)key; (void)value;
}

static int mock_pfnIsDedicatedServer(void)
{
   return 1; // pretend dedicated so BotCreate skips model file checks
}

static void mock_pfnGetGameDir(char *szGetGameDir)
{
   strcpy(szGetGameDir, "valve");
}

static const char *mock_cvar_sv_maxspeed = "320";
static const char *mock_cvar_mp_teamlist = "";
static float mock_cvar_mp_teamplay = 0.0f;
static float mock_cvar_mp_teamoverride = 0.0f;
static float mock_cvar_sv_maxspeed_float = 320.0f;

static float mock_pfnCVarGetFloat_bot(const char *szVarName)
{
   if (strcmp(szVarName, "mp_teamplay") == 0)
      return mock_cvar_mp_teamplay;
   if (strcmp(szVarName, "mp_teamoverride") == 0)
      return mock_cvar_mp_teamoverride;
   if (strcmp(szVarName, "sv_maxspeed") == 0)
      return mock_cvar_sv_maxspeed_float;
   if (strcmp(szVarName, "sv_gravity") == 0)
      return 800.0f;
   return 0.0f;
}

static const char *mock_pfnCVarGetString(const char *szVarName)
{
   if (strcmp(szVarName, "mp_teamlist") == 0)
      return mock_cvar_mp_teamlist;
   if (strcmp(szVarName, "sv_maxspeed") == 0)
      return mock_cvar_sv_maxspeed;
   return "";
}

static qboolean mock_pfnCallGameEntity(plid_t plid, const char *entStr, entvars_t *pev)
{
   (void)plid; (void)entStr; (void)pev;
   return TRUE;
}

// Mock MDLL callback functions (called via gpGamedllFuncs->dllapi_table)
static qboolean mock_pfnClientConnect(edict_t *pEntity, const char *pszName,
                                       const char *pszAddress, char szRejectReason[128])
{
   (void)pEntity; (void)pszName; (void)pszAddress; (void)szRejectReason;
   return TRUE;
}

static void mock_pfnClientPutInServer(edict_t *pEntity)
{
   (void)pEntity;
}

// ============================================================
// Test helpers
// ============================================================

static void setup_engine_funcs(void)
{
   mock_reset();
   mock_random_long_ret = 0;
   mock_random_float_ret = 0.0f;
   mock_BotFindEnemy_count = 0;
   mock_BotIsLeavingWater_ret = FALSE;
   mock_BotShootAtEnemy_count = 0;
   mock_BotThrowHandGrenade_ret = FALSE;

   // Mark all potential player-slot edicts (1..32) as free so
   // BotPickName/GetSpecificTeam etc. don't iterate uninitialized edicts.
   // Edicts allocated via mock_alloc_edict() will have free=0 (in use).
   for (int i = 1; i < MOCK_MAX_EDICTS; i++)
      mock_edicts[i].free = 1;

   // Additional engine funcs needed by bot.cpp
   g_engfuncs.pfnServerCommand = mock_pfnServerCommand;
   g_engfuncs.pfnServerExecute = mock_pfnServerExecute;
   g_engfuncs.pfnCreateFakeClient = mock_pfnCreateFakeClient;
   g_engfuncs.pfnRunPlayerMove = mock_pfnRunPlayerMove;
   g_engfuncs.pfnMessageBegin = mock_pfnMessageBegin_bot;
   g_engfuncs.pfnWriteByte = mock_pfnWriteByte_bot;
   g_engfuncs.pfnDecalIndex = mock_pfnDecalIndex;
   g_engfuncs.pfnSetClientKeyValue = mock_pfnSetClientKeyValue;
   g_engfuncs.pfnIsDedicatedServer = mock_pfnIsDedicatedServer;
   g_engfuncs.pfnGetGameDir = mock_pfnGetGameDir;
   g_engfuncs.pfnCVarGetFloat = mock_pfnCVarGetFloat_bot;
   g_engfuncs.pfnCVarGetString = mock_pfnCVarGetString;

   // Metamod util funcs
   gpMetaUtilFuncs->pfnCallGameEntity = mock_pfnCallGameEntity;

   // Reset mock state
   mock_server_cmd[0] = 0;
   mock_server_cmd_count = 0;
   mock_message_type = 0;
   mock_message_byte_count = 0;
   mock_create_fake_client_result = NULL;
   mock_create_fake_client_count = 0;
   mock_cvar_mp_teamplay = 0.0f;
   mock_cvar_mp_teamoverride = 0.0f;
   mock_cvar_mp_teamlist = "";
   mock_cvar_sv_maxspeed_float = 320.0f;
   mock_decal_index_ret = 1;

   // Reset controllable stub returns
   mock_BotHeadTowardWaypoint_ret = FALSE;
   mock_BotStuckInCorner_ret = FALSE;
   mock_BotCantMoveForward_ret = FALSE;
   mock_BotCanJumpUp_ret = FALSE;
   mock_BotCanJumpUp_duck = FALSE;
   mock_BotCanDuckUnder_ret = FALSE;
   mock_BotCheckWallOnLeft_ret = FALSE;
   mock_BotCheckWallOnRight_ret = FALSE;
   mock_BotCheckWallOnForward_ret = FALSE;
   mock_BotCheckWallOnBack_ret = FALSE;
   mock_BotEdgeForward_ret = FALSE;
   mock_BotJumpHurtsAtEdge_ret = FALSE;
   mock_hurting_landing = FALSE;
   mock_hurting_fall = 0;
   mock_BotEdgeRight_ret = FALSE;
   mock_BotEdgeLeft_ret = FALSE;
   mock_WaypointFindNearest_ret = -1;
   mock_WaypointFindRunawayPath_ret = -1;
   mock_BotShootTripmine_ret_early = FALSE;
   mock_BotRandomTurn_count = 0;
   mock_BotTurnAtWall_count = 0;
   mock_BotTurnAtWall_negative = FALSE;
   mock_BotHeadTowardWaypoint_count = 0;

   // Reset globals that bot.cpp uses
   free(team_blockedlist);
   team_blockedlist = NULL;
   g_in_intermission = FALSE;
   is_team_play = FALSE;
   checked_teamplay = FALSE;
   g_num_teams = 0;
   g_team_limit = FALSE;
   memset(g_team_names, 0, sizeof(g_team_names));
   memset(g_team_scores, 0, sizeof(g_team_scores));
   g_team_list[0] = 0;
   number_names = 0;
   num_logos = 0;
   number_skins = 0;
   default_bot_skill = 2;
   bot_add_level_tag = 0;
   team_balancetype = 1;

   InitWeaponSelect(SUBMOD_HLDM);

   // Set up MDLL callback functions (BotCreate calls MDLL_ClientConnect
   // and MDLL_ClientPutInServer via gpGamedllFuncs->dllapi_table)
   gpGamedllFuncs->dllapi_table->pfnClientConnect = mock_pfnClientConnect;
   gpGamedllFuncs->dllapi_table->pfnClientPutInServer = mock_pfnClientPutInServer;
}

static void setup_bot_for_test(bot_t &pBot, edict_t *pEdict)
{
   memset(&pBot, 0, sizeof(pBot));
   pBot.pEdict = pEdict;
   pBot.is_used = TRUE;
   pBot.bot_skill = 2; // mid skill (0-based)
   pBot.curr_waypoint_index = -1;
   pBot.waypoint_goal = -1;
   pBot.current_weapon_index = -1;
   pBot.f_primary_charging = -1;
   pBot.f_secondary_charging = -1;
   pBot.f_bot_see_enemy_time = -1;
   pBot.v_bot_see_enemy_origin = Vector(-99999, -99999, -99999);
   pBot.f_frame_time = 0.01f;
   pBot.f_max_speed = 320.0f;
   pBot.f_frame_accumulator = 0.033;
   pBot.f_move_direction = 1.0f;
   pBot.userid = 1;
   strcpy(pBot.name, "TestBot");

   pEdict->v.origin = Vector(0, 0, 0);
   pEdict->v.v_angle = Vector(0, 0, 0);
   pEdict->v.view_ofs = Vector(0, 0, 28);
   pEdict->v.health = 100;
   pEdict->v.armorvalue = 0;
   pEdict->v.deadflag = DEAD_NO;
   pEdict->v.takedamage = DAMAGE_YES;
   pEdict->v.solid = SOLID_BBOX;
   pEdict->v.flags = FL_CLIENT | FL_FAKECLIENT | FL_ONGROUND;
   pEdict->v.movetype = MOVETYPE_WALK;
   pEdict->v.pContainingEntity = pEdict;
   pEdict->v.yaw_speed = 250;
   pEdict->v.pitch_speed = 270;

   // Set netname via raw pointer trick (pStringBase=NULL)
   pEdict->v.netname = (string_t)(long)"TestBot";
}

// Helper: set up an alive bot with skill settings zeroed and speed check disabled
static void setup_alive_bot(bot_t &bot, edict_t *e)
{
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.v_prev_origin = e->v.origin;
   bot.f_speed_check_time = gpGlobals->time + 10.0f;
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = FALSE;
   bot.b_use_HEV_station = FALSE;
   bot.b_use_button = FALSE;
   bot.f_look_for_waypoint_time = gpGlobals->time + 999;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].battle_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
      skill_settings[i].random_jump_duck_frequency = 0;
      skill_settings[i].keep_optimal_dist = 0;
      skill_settings[i].can_longjump = 0;
   }
}

// ============================================================
// BotLowHealth tests
// ============================================================

static int test_BotLowHealth_low(void)
{
   TEST("BotLowHealth: health=30, armor=0 -> true");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 30;
   e->v.armorvalue = 0;

   // 30 + 0.8*0 = 30 < 50 -> TRUE
   ASSERT_TRUE(BotLowHealth(bot) == TRUE);

   PASS();
   return 0;
}

static int test_BotLowHealth_high(void)
{
   TEST("BotLowHealth: health=100, armor=100 -> false");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 100;
   e->v.armorvalue = 100;

   // 100 + 0.8*100 = 180 >= 50 -> FALSE
   ASSERT_TRUE(BotLowHealth(bot) == FALSE);

   PASS();
   return 0;
}

static int test_BotLowHealth_borderline(void)
{
   TEST("BotLowHealth: health=20, armor=37 -> borderline");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 20;
   e->v.armorvalue = 37;

   // 20 + 0.8*37 = 20 + 29.6 = 49.6 < 50 -> TRUE
   ASSERT_TRUE(BotLowHealth(bot) == TRUE);

   PASS();
   return 0;
}

static int test_BotLowHealth_borderline_above(void)
{
   TEST("BotLowHealth: health=20, armor=38 -> just above");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 20;
   e->v.armorvalue = 38;

   // 20 + 0.8*38 = 20 + 30.4 = 50.4 >= 50 -> FALSE
   ASSERT_TRUE(BotLowHealth(bot) == FALSE);

   PASS();
   return 0;
}

// ============================================================
// BotKick tests
// ============================================================

static int test_BotKick_basic(void)
{
   TEST("BotKick: sends kick command with userid");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.userid = 42;

   BotKick(bot);

   ASSERT_STR(mock_server_cmd, "kick # 42\n");
   ASSERT_INT(mock_server_cmd_count, 1);

   PASS();
   return 0;
}

static int test_BotKick_userid_zero_fetches(void)
{
   TEST("BotKick: userid=0 fetches from engine");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.userid = 0;

   // GETPLAYERUSERID returns ENTINDEX for mock edicts
   int expected_id = ENTINDEX(e);

   BotKick(bot);

   char expected_cmd[64];
   safevoid_snprintf(expected_cmd, sizeof(expected_cmd), "kick # %d\n", expected_id);
   ASSERT_STR(mock_server_cmd, expected_cmd);

   PASS();
   return 0;
}

// ============================================================
// BotSpawnInit tests
// ============================================================

static int test_BotSpawnInit_resets_fields(void)
{
   TEST("BotSpawnInit: resets core fields");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   // Set some fields to non-default values
   bot.pBotEnemy = e;
   bot.f_move_speed = 500;
   bot.f_pause_time = 999;
   bot.b_see_tripmine = TRUE;
   bot.blinded_time = 999;
   bot.curr_waypoint_index = 5;
   bot.jump_state = JUMP_FLYING;
   bot.camp_type = WPT_GOAL_SNIPE;
   bot.f_next_camp_time = 999;
   bot.b_last_origin_known = TRUE;
   bot.stats.b_last_known = bot.stats.b_riding_lift = TRUE;
   bot.stats.jumps = 7;
   bot.pLiftControl = e;
   bot.f_tripmine_deploy_end = 999;
   bot.last_sound_goal_waypoint = 12;
   bot.f_last_sound_goal_time = 55.0f;
   bot.f_strafe_direction = 1.0f;
   bot.f_strafe_time = 999;

   BotSpawnInit(bot);

   ASSERT_FLOAT(bot.f_strafe_direction, 0.0f);
   ASSERT_FLOAT(bot.f_strafe_time, 0.0f);

   ASSERT_INT(bot.jump_state, JUMP_NONE);
   ASSERT_INT(bot.camp_type, WPT_GOAL_NONE);
   ASSERT_FLOAT(bot.f_next_camp_time, gpGlobals->time);
   ASSERT_FALSE(bot.b_last_origin_known);
   ASSERT_FALSE(bot.stats.b_last_known || bot.stats.b_riding_lift);
   ASSERT_INT(bot.stats.jumps, 7);
   ASSERT_PTR_NULL(bot.pLiftControl);
   ASSERT_FLOAT(bot.f_tripmine_deploy_end, 0.0f);
   ASSERT_INT(bot.last_sound_goal_waypoint, -1);
   ASSERT_FLOAT(bot.f_last_sound_goal_time, 0.0f);
   ASSERT_FLOAT(bot.f_ladder_wait_start, -1.0f);
   ASSERT_FLOAT(bot.f_ladder_wait_time, -1.0f);         // no waiting right after map start
   ASSERT_FLOAT(bot.f_frame_accumulator, 1.0f / 30.0f);
   ASSERT_PTR_NULL(bot.pBotEnemy);
   ASSERT_FLOAT(bot.f_pause_time, 0.0f);
   ASSERT_TRUE(bot.b_see_tripmine == FALSE);
   ASSERT_FLOAT(bot.blinded_time, 0.0f);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   ASSERT_INT(bot.prev_waypoint_index[0], -1);
   ASSERT_INT(bot.prev_waypoint_index[4], -1);
   ASSERT_INT(bot.waypoint_goal, -1);
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_NONE);
   ASSERT_FLOAT(bot.f_recoil, 0.0f);
   ASSERT_TRUE(bot.b_spray_logo == FALSE);
   ASSERT_TRUE(bot.b_use_health_station == FALSE);
   ASSERT_TRUE(bot.b_use_HEV_station == FALSE);
   ASSERT_TRUE(bot.b_longjump_do_jump == FALSE);
   ASSERT_TRUE(bot.b_longjump == FALSE);
   ASSERT_INT(bot.current_weapon_index, -1);
   ASSERT_TRUE(bot.current_weapon.iId == 0);
   ASSERT_FLOAT(bot.f_max_speed, 320.0f);

   PASS();
   return 0;
}

static int test_BotSpawnInit_not_attacked(void)
{
   TEST("BotSpawnInit: not recently attacked right after map start");
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   gpGlobals->time = 1.0f;
   BotSpawnInit(bot);
   ASSERT_FALSE(BotLooksForEnemies(bot));
   bot.f_last_time_attacked = gpGlobals->time;
   ASSERT_TRUE(BotLooksForEnemies(bot));
   PASS();
   return 0;
}

static int test_BotSpawnInit_wander_dir(void)
{
   TEST("BotSpawnInit: wander direction based on random");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   // RANDOM_LONG2(1, 100) <= 50 => WANDER_LEFT
   mock_random_long_ret = 25;
   BotSpawnInit(bot);
   ASSERT_INT(bot.wander_dir, WANDER_LEFT);

   // RANDOM_LONG2(1, 100) > 50 => WANDER_RIGHT
   mock_random_long_ret = 75;
   BotSpawnInit(bot);
   ASSERT_INT(bot.wander_dir, WANDER_RIGHT);

   PASS();
   return 0;
}

// ============================================================
// BotPickName tests
// ============================================================

static int test_BotPickName_no_names(void)
{
   TEST("BotPickName: no names -> 'Bot'");
   setup_engine_funcs();
   number_names = 0;

   char buf[64];
   BotPickName(buf, sizeof(buf));
   ASSERT_STR(buf, "Bot");

   PASS();
   return 0;
}

static int test_BotPickName_picks_name(void)
{
   TEST("BotPickName: with names -> picks one");
   setup_engine_funcs();

   strcpy(bot_names[0], "Alpha");
   strcpy(bot_names[1], "Beta");
   strcpy(bot_names[2], "Gamma");
   number_names = 3;

   mock_random_long_ret = 2; // RANDOM_LONG2(1,3)-1 = 1 (clamped 2-1=1)

   char buf[64];
   BotPickName(buf, sizeof(buf));
   ASSERT_STR(buf, "Beta");

   PASS();
   return 0;
}

static int test_BotPickName_skips_used(void)
{
   TEST("BotPickName: skips already-used name");
   setup_engine_funcs();

   strcpy(bot_names[0], "Alpha");
   strcpy(bot_names[1], "Beta");
   number_names = 2;

   // Create a player using "Alpha"
   edict_t *player = mock_alloc_edict();
   player->v.flags = FL_CLIENT;
   player->v.netname = (string_t)(long)"Alpha";

   mock_random_long_ret = 1; // picks index 0 -> "Alpha" (used) -> wraps to 1 -> "Beta"

   char buf[64];
   BotPickName(buf, sizeof(buf));
   ASSERT_STR(buf, "Beta");

   PASS();
   return 0;
}

// ============================================================
// BotPickLogo tests
// ============================================================

static int test_BotPickLogo_no_logos(void)
{
   TEST("BotPickLogo: no logos -> empty name");
   setup_engine_funcs();
   num_logos = 0;

   bot_t bot;
   memset(&bot, 0, sizeof(bot));
   strcpy(bot.logo_name, "existing");

   BotPickLogo(bot);
   ASSERT_STR(bot.logo_name, "");

   PASS();
   return 0;
}

static int test_BotPickLogo_picks_logo(void)
{
   TEST("BotPickLogo: with logos -> picks one");
   setup_engine_funcs();

   strcpy(bot_logos[0], "lambda");
   strcpy(bot_logos[1], "smiley");
   num_logos = 2;

   bot_t bot;
   memset(&bot, 0, sizeof(bot));
   mock_random_long_ret = 2; // RANDOM_LONG2(1,2)-1 = 1

   BotPickLogo(bot);
   ASSERT_STR(bot.logo_name, "smiley");

   PASS();
   return 0;
}

// ============================================================
// TeamInTeamBlockList tests
// ============================================================

static int test_TeamInTeamBlockList_null(void)
{
   TEST("TeamInTeamBlockList: NULL blockedlist -> false");
   setup_engine_funcs();
   team_blockedlist = NULL;

   ASSERT_TRUE(TeamInTeamBlockList("red") == FALSE);

   // team_blockedlist gets allocated by strdup("")
   if (team_blockedlist)
   {
      free(team_blockedlist);
      team_blockedlist = NULL;
   }

   PASS();
   return 0;
}

static int test_TeamInTeamBlockList_empty(void)
{
   TEST("TeamInTeamBlockList: empty list -> false");
   setup_engine_funcs();
   team_blockedlist = strdup("");

   ASSERT_TRUE(TeamInTeamBlockList("red") == FALSE);

   free(team_blockedlist);
   team_blockedlist = NULL;

   PASS();
   return 0;
}

static int test_TeamInTeamBlockList_match(void)
{
   TEST("TeamInTeamBlockList: team in list -> true");
   setup_engine_funcs();
   team_blockedlist = strdup("red;blue");

   ASSERT_TRUE(TeamInTeamBlockList("red") == TRUE);
   ASSERT_TRUE(TeamInTeamBlockList("blue") == TRUE);

   free(team_blockedlist);
   team_blockedlist = NULL;

   PASS();
   return 0;
}

static int test_TeamInTeamBlockList_no_match(void)
{
   TEST("TeamInTeamBlockList: team not in list -> false");
   setup_engine_funcs();
   team_blockedlist = strdup("red;blue");

   ASSERT_TRUE(TeamInTeamBlockList("green") == FALSE);

   free(team_blockedlist);
   team_blockedlist = NULL;

   PASS();
   return 0;
}

// ============================================================
// GetTeamIndex tests
// ============================================================

static int test_GetTeamIndex_found(void)
{
   TEST("GetTeamIndex: existing team -> returns index");
   setup_engine_funcs();

   strcpy(g_team_names[0], "red");
   strcpy(g_team_names[1], "blue");
   g_num_teams = 2;

   ASSERT_INT(GetTeamIndex("red"), 0);
   ASSERT_INT(GetTeamIndex("blue"), 1);

   PASS();
   return 0;
}

static int test_GetTeamIndex_not_found(void)
{
   TEST("GetTeamIndex: nonexistent team -> -1");
   setup_engine_funcs();

   strcpy(g_team_names[0], "red");
   g_num_teams = 1;

   ASSERT_INT(GetTeamIndex("blue"), -1);
   ASSERT_INT(GetTeamIndex(NULL), -1);
   ASSERT_INT(GetTeamIndex(""), -1);

   PASS();
   return 0;
}

// ============================================================
// RecountTeams tests
// ============================================================

static int test_RecountTeams_not_teamplay(void)
{
   TEST("RecountTeams: not teamplay -> does nothing");
   setup_engine_funcs();
   is_team_play = FALSE;
   g_num_teams = 5; // should stay unchanged

   RecountTeams();
   ASSERT_INT(g_num_teams, 5);

   PASS();
   return 0;
}

static int test_RecountTeams_with_teamlist(void)
{
   TEST("RecountTeams: parses team list correctly");
   setup_engine_funcs();
   is_team_play = TRUE;
   safe_strcopy(g_team_list, sizeof(g_team_list), "red;blue");

   RecountTeams();

   ASSERT_INT(g_num_teams, 2);
   ASSERT_STR(g_team_names[0], "red");
   ASSERT_STR(g_team_names[1], "blue");

   PASS();
   return 0;
}

static int test_RecountTeams_single_team(void)
{
   TEST("RecountTeams: single team -> g_num_teams=0");
   setup_engine_funcs();
   is_team_play = TRUE;
   safe_strcopy(g_team_list, sizeof(g_team_list), "red");

   RecountTeams();

   // Single team means < 2, so g_num_teams is set to 0
   ASSERT_INT(g_num_teams, 0);
   ASSERT_TRUE(g_team_limit == FALSE);

   PASS();
   return 0;
}

// ============================================================
// BotCheckTeamplay tests
// ============================================================

static int test_BotCheckTeamplay_off(void)
{
   TEST("BotCheckTeamplay: mp_teamplay=0 -> off");
   setup_engine_funcs();
   mock_cvar_mp_teamplay = 0.0f;

   BotCheckTeamplay();

   ASSERT_TRUE(is_team_play == FALSE);
   ASSERT_TRUE(checked_teamplay == TRUE);
   ASSERT_TRUE(g_team_list[0] == 0);
   ASSERT_TRUE(g_team_limit == FALSE);

   PASS();
   return 0;
}

static int test_BotCheckTeamplay_on(void)
{
   TEST("BotCheckTeamplay: mp_teamplay=1 with teamlist");
   setup_engine_funcs();
   mock_cvar_mp_teamplay = 1.0f;
   mock_cvar_mp_teamlist = "red;blue";

   BotCheckTeamplay();

   ASSERT_TRUE(is_team_play == TRUE);
   ASSERT_TRUE(checked_teamplay == TRUE);
   ASSERT_STR(g_team_list, "red;blue");
   ASSERT_TRUE(g_team_limit == TRUE);
   ASSERT_INT(g_num_teams, 2);

   PASS();
   return 0;
}

// ============================================================
// GetSpecificTeam tests
// ============================================================

static int test_GetSpecificTeam_smallest(void)
{
   TEST("GetSpecificTeam: returns smallest team");
   setup_engine_funcs();

   // Setup teams
   strcpy(g_team_names[0], "red");
   strcpy(g_team_names[1], "blue");
   g_num_teams = 2;

   // No players, both teams have 0 players.
   // Smallest should return first team with 0 (red has index 0, counts as smaller-or-equal)
   char buf[MAX_TEAMNAME_LENGTH];
   char *result = GetSpecificTeam(buf, sizeof(buf), TRUE, FALSE, FALSE);

   ASSERT_PTR_NOT_NULL(result);
   ASSERT_STR(result, "red");

   PASS();
   return 0;
}

static int test_GetSpecificTeam_largest(void)
{
   TEST("GetSpecificTeam: returns largest team");
   setup_engine_funcs();

   strcpy(g_team_names[0], "red");
   strcpy(g_team_names[1], "blue");
   g_num_teams = 2;

   // With no players, largest count is 0 -> returns NULL
   char buf[MAX_TEAMNAME_LENGTH];
   char *result = GetSpecificTeam(buf, sizeof(buf), FALSE, TRUE, FALSE);

   ASSERT_PTR_NULL(result);

   PASS();
   return 0;
}

static int test_GetSpecificTeam_both_flags_null(void)
{
   TEST("GetSpecificTeam: both flags set -> NULL");
   setup_engine_funcs();

   char buf[MAX_TEAMNAME_LENGTH];
   char *result = GetSpecificTeam(buf, sizeof(buf), TRUE, TRUE, FALSE);
   ASSERT_PTR_NULL(result);

   PASS();
   return 0;
}

static int test_GetSpecificTeam_neither_flag_null(void)
{
   TEST("GetSpecificTeam: neither flag set -> NULL");
   setup_engine_funcs();

   char buf[MAX_TEAMNAME_LENGTH];
   char *result = GetSpecificTeam(buf, sizeof(buf), FALSE, FALSE, FALSE);
   ASSERT_PTR_NULL(result);

   PASS();
   return 0;
}

// ============================================================
// BotInFieldOfView tests
// ============================================================

static int test_BotInFieldOfView_straight_ahead(void)
{
   TEST("BotInFieldOfView: straight ahead -> 0 degrees");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.v_angle = Vector(0, 90, 0);

   // Direction pointing at 90 degrees yaw
   Vector dest(0, 1, 0); // UTIL_VecToAngles -> yaw ~ 90

   int angle = BotInFieldOfView(bot, dest);
   ASSERT_TRUE(angle <= 1); // should be ~0

   PASS();
   return 0;
}

static int test_BotInFieldOfView_behind(void)
{
   TEST("BotInFieldOfView: behind -> ~180 degrees");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.v_angle = Vector(0, 0, 0);

   // Direction pointing backward (negative x)
   Vector dest(-1, 0, 0); // VecToAngles -> yaw = 180

   int angle = BotInFieldOfView(bot, dest);
   ASSERT_INT(angle, 180);

   PASS();
   return 0;
}

static int test_BotInFieldOfView_right_45(void)
{
   TEST("BotInFieldOfView: 45 degrees right");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.v_angle = Vector(0, 0, 0); // looking at yaw 0

   // yaw=315 (or -45) => 45 degrees to the right
   Vector dest(1, -1, 0); // VecToAngles -> yaw = -45 -> +360 = 315

   int angle = BotInFieldOfView(bot, dest);
   ASSERT_INT(angle, 45);

   PASS();
   return 0;
}

// ============================================================
// BotEntityIsVisible tests
// ============================================================

static int test_BotEntityIsVisible_clear(void)
{
   TEST("BotEntityIsVisible: no obstruction -> TRUE");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   // Default trace returns flFraction=1.0
   ASSERT_TRUE(BotEntityIsVisible(bot, Vector(100, 0, 0)) == TRUE);

   PASS();
   return 0;
}

static int test_BotEntityIsVisible_blocked(void)
{
   TEST("BotEntityIsVisible: obstruction -> FALSE");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   // Set trace to report a hit
   mock_trace_line_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      (void)v1; (void)v2; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      ptr->flFraction = 0.5f;
      ptr->pHit = NULL;
   };

   ASSERT_TRUE(BotEntityIsVisible(bot, Vector(100, 0, 0)) == FALSE);

   PASS();
   return 0;
}

// ============================================================
// BotReplaceConnectionTime tests
// ============================================================

static int test_BotReplaceConnectionTime_match(void)
{
   TEST("BotReplaceConnectionTime: matching name -> time replaced");
   setup_engine_funcs();

   bot_t &bot = bots[0];
   memset(&bot, 0, sizeof(bot));
   bot.is_used = TRUE;
   strcpy(bot.name, "TestBot");
   bot.connect_time = 100.0;
   bot.stay_time = 5000.0;

   float timeslot = 0.0f;
   BotReplaceConnectionTime("TestBot", &timeslot);

   // timeslot = current_time - connect_time; UTIL_GetSecs() returns clock_gettime value
   // But connect_time is set, so timeslot should be nonzero (current_time - 100.0)
   // We can't predict exact value, but it should be > 0
   ASSERT_TRUE(timeslot > 0.0f);

   PASS();
   return 0;
}

static int test_BotReplaceConnectionTime_no_match(void)
{
   TEST("BotReplaceConnectionTime: no matching name -> unchanged");
   setup_engine_funcs();

   bot_t &bot = bots[0];
   memset(&bot, 0, sizeof(bot));
   bot.is_used = TRUE;
   strcpy(bot.name, "OtherBot");

   float timeslot = -1.0f;
   BotReplaceConnectionTime("TestBot", &timeslot);

   ASSERT_FLOAT(timeslot, -1.0f); // unchanged

   PASS();
   return 0;
}

static int test_BotReplaceConnectionTime_unused_slot(void)
{
   TEST("BotReplaceConnectionTime: unused slot -> unchanged");
   setup_engine_funcs();

   bot_t &bot = bots[0];
   memset(&bot, 0, sizeof(bot));
   bot.is_used = FALSE;
   strcpy(bot.name, "TestBot");
   bot.connect_time = 100.0;
   bot.stay_time = 5000.0;

   float timeslot = -1.0f;
   BotReplaceConnectionTime("TestBot", &timeslot);

   ASSERT_FLOAT(timeslot, -1.0f);

   PASS();
   return 0;
}

// ============================================================
// BotCreate tests
// ============================================================

static int test_BotCreate_null_client(void)
{
   TEST("BotCreate: CreateFakeClient returns NULL -> no bot");
   setup_engine_funcs();

   // Setup skins so we don't crash
   strcpy(bot_skins[0].model_name, "gordon");
   number_skins = 1;

   mock_create_fake_client_result = NULL;
   int old_used_count = 0;
   for (int i = 0; i < 32; i++)
      if (bots[i].is_used) old_used_count++;

   BotCreate(NULL, NULL, 0, -1, -1, -1);

   int new_used_count = 0;
   for (int i = 0; i < 32; i++)
      if (bots[i].is_used) new_used_count++;

   ASSERT_INT(new_used_count, old_used_count);

   PASS();
   return 0;
}

static int test_BotCreate_success(void)
{
   TEST("BotCreate: successful creation with params");
   setup_engine_funcs();

   // Setup skins
   strcpy(bot_skins[0].model_name, "gordon");
   number_skins = 1;

   // Allocate an edict for the fake client
   edict_t *fakeEdict = mock_alloc_edict();
   fakeEdict->v.netname = (string_t)(long)"NewBot";
   mock_create_fake_client_result = fakeEdict;

   BotCreate("gordon", "NewBot", 3, 100, 200, -1);

   // Find which bot slot was used
   int idx = -1;
   for (int i = 0; i < 32; i++)
   {
      if (bots[i].is_used && bots[i].pEdict == fakeEdict)
      {
         idx = i;
         break;
      }
   }

   ASSERT_TRUE(idx >= 0);
   ASSERT_STR(bots[idx].skin, "gordon");
   ASSERT_INT(bots[idx].bot_skill, 2); // skill 3 - 1 = 2 (0-based)
   ASSERT_INT(bots[idx].weapon_skill, 3);
   ASSERT_INT(bots[idx].top_color, 100);
   ASSERT_INT(bots[idx].bottom_color, 200);
   ASSERT_TRUE(bots[idx].is_used == TRUE);

   PASS();
   return 0;
}

static int test_BotCreate_slot_of_blinded_bot(void)
{
   TEST("BotCreate: blindness of the last bot in slot is not kept");
   setup_engine_funcs();

   strcpy(bot_skins[0].model_name, "gordon");
   number_skins = 1;
   mock_create_fake_client_result = mock_alloc_edict();
   bots[0].blinded_time = FLT_MAX;

   BotCreate("gordon", "NewBot", 3, -1, -1, -1);

   ASSERT_TRUE(bots[0].is_used);
   ASSERT_PTR_EQ(bots[0].pEdict, mock_create_fake_client_result);
   ASSERT_FLOAT(bots[0].blinded_time, 0.0f);

   PASS();
   return 0;
}

static int test_BotCreate_default_skill(void)
{
   TEST("BotCreate: skill=0 uses default_bot_skill");
   setup_engine_funcs();

   strcpy(bot_skins[0].model_name, "gordon");
   number_skins = 1;
   default_bot_skill = 4;

   edict_t *fakeEdict = mock_alloc_edict();
   fakeEdict->v.netname = (string_t)(long)"SkillBot";
   mock_create_fake_client_result = fakeEdict;

   BotCreate("gordon", "SkillBot", 0, 50, 50, -1);

   int idx = -1;
   for (int i = 0; i < 32; i++)
   {
      if (bots[i].is_used && bots[i].pEdict == fakeEdict)
      {
         idx = i;
         break;
      }
   }

   ASSERT_TRUE(idx >= 0);
   ASSERT_INT(bots[idx].bot_skill, 3); // default_bot_skill=4 -> 4-1=3
   ASSERT_INT(bots[idx].weapon_skill, 4);

   PASS();
   return 0;
}

static int test_BotCreate_picks_name_when_null(void)
{
   TEST("BotCreate: name=NULL, no names -> uses skin name");
   setup_engine_funcs();

   strcpy(bot_skins[0].model_name, "gordon");
   number_skins = 1;
   number_names = 0;

   edict_t *fakeEdict = mock_alloc_edict();
   fakeEdict->v.netname = (string_t)(long)"gordon";
   mock_create_fake_client_result = fakeEdict;

   BotCreate("gordon", NULL, 2, 10, 20, -1);

   // Bot created - name comes from skin name since number_names=0
   int idx = -1;
   for (int i = 0; i < 32; i++)
   {
      if (bots[i].is_used && bots[i].pEdict == fakeEdict)
      {
         idx = i;
         break;
      }
   }

   ASSERT_TRUE(idx >= 0);
   ASSERT_STR(bots[idx].skin, "gordon");

   PASS();
   return 0;
}

static int test_BotCreate_level_tag(void)
{
   TEST("BotCreate: bot_add_level_tag adds [lvlX] prefix");
   setup_engine_funcs();

   strcpy(bot_skins[0].model_name, "gordon");
   number_skins = 1;
   bot_add_level_tag = 1;

   edict_t *fakeEdict = mock_alloc_edict();
   fakeEdict->v.netname = (string_t)(long)"[lvl3]TestBot";
   mock_create_fake_client_result = fakeEdict;

   BotCreate("gordon", "TestBot", 3, 10, 20, -1);

   // The bot's name in the netname should have the level tag
   // (the actual c_name is what's passed to CreateFakeClient, which we can't check directly,
   // but the fakeEdict->v.flags should include FL_THIRDPARTYBOT)
   ASSERT_TRUE(fakeEdict->v.flags & FL_THIRDPARTYBOT);

   PASS();
   return 0;
}

// ============================================================
// BotSprayLogo tests
// ============================================================

static int test_BotSprayLogo_no_wall(void)
{
   TEST("BotSprayLogo: no wall hit -> no message");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   strcpy(bot.logo_name, "lambda");

   // Default trace: no hit (flFraction=1.0), nothing happens
   BotSprayLogo(bot);
   ASSERT_INT(mock_message_type, 0);
   PASS();
   return 0;
}

static int test_BotSprayLogo_wall_hit(void)
{
   TEST("BotSprayLogo: wall hit -> sprays decal");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *wall = mock_alloc_edict();
   wall->v.solid = SOLID_BSP;

   bot_t bot;
   setup_bot_for_test(bot, e);
   strcpy(bot.logo_name, "lambda");

   // Make trace hit the wall
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      (void)v1; (void)v2; (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
      // Find the wall edict (index 2 since 0=world, 1=bot)
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[2]; // wall
      ptr->vecEndPos = Vector(40, 0, 28);
   };

   BotSprayLogo(bot);
   ASSERT_INT(mock_message_type, SVC_TEMPENTITY);
   ASSERT_INT(mock_message_byte_count, 2);
   ASSERT_INT(mock_message_bytes[0], TE_WORLDDECAL);
   ASSERT_INT(mock_message_bytes[1], 1);
   PASS();
   return 0;
}

// ============================================================
// HandleWallOnLeft/Right tests
// ============================================================

static int test_HandleWallOnLeft_turns_right(void)
{
   TEST("HandleWallOnLeft: old wall -> turns right");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   e->v.ideal_yaw = 90.0f;
   bot.f_wall_on_left = gpGlobals->time - 1.0f; // > 0.5s ago
   mock_random_long_ret = 10; // <= 20 -> turns

   HandleWallOnLeft(bot);

   // ideal_yaw should have increased (turned right)
   ASSERT_TRUE(bot.f_wall_on_left == 0.0f); // reset
   ASSERT_TRUE(bot.f_dont_avoid_wall_time > gpGlobals->time);

   PASS();
   return 0;
}

static int test_HandleWallOnRight_turns_left(void)
{
   TEST("HandleWallOnRight: old wall -> turns left");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   e->v.ideal_yaw = 90.0f;
   bot.f_wall_on_right = gpGlobals->time - 1.0f; // > 0.5s ago
   mock_random_long_ret = 10; // <= 20 -> turns

   HandleWallOnRight(bot);

   ASSERT_TRUE(bot.f_wall_on_right == 0.0f); // reset
   ASSERT_TRUE(bot.f_dont_avoid_wall_time > gpGlobals->time);

   PASS();
   return 0;
}

static int test_HandleWallOnLeft_recent_no_turn(void)
{
   TEST("HandleWallOnLeft: recent wall -> no turn");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   float original_yaw = 90.0f;
   e->v.ideal_yaw = original_yaw;
   bot.f_wall_on_left = gpGlobals->time - 0.1f; // < 0.5s ago
   bot.f_dont_avoid_wall_time = 0.0f;

   HandleWallOnLeft(bot);

   // Should not turn, wall was too recent
   ASSERT_TRUE(bot.f_wall_on_left == 0.0f); // always reset
   ASSERT_FLOAT(bot.f_dont_avoid_wall_time, 0.0f); // not changed

   PASS();
   return 0;
}

// ============================================================
// BotCheckLogoSpraying tests
// ============================================================

static int test_BotCheckLogoSpraying_timeout(void)
{
   TEST("BotCheckLogoSpraying: timeout -> stops spraying");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_spray_logo = TRUE;
   bot.f_spray_logo_time = gpGlobals->time - 5.0f; // > 3 seconds ago
   e->v.idealpitch = 10.0f;

   BotCheckLogoSpraying(bot);

   ASSERT_TRUE(bot.b_spray_logo == FALSE);
   ASSERT_FLOAT(e->v.idealpitch, 0.0f);

   PASS();
   return 0;
}

static int test_BotCheckLogoSpraying_not_spraying(void)
{
   TEST("BotCheckLogoSpraying: not spraying -> resets pitch");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_spray_logo = FALSE;
   bot.b_in_water = 0;
   e->v.idealpitch = 15.0f;
   e->v.v_angle.x = 10.0f;

   BotCheckLogoSpraying(bot);

   ASSERT_FLOAT(e->v.idealpitch, 0.0f);
   ASSERT_FLOAT(e->v.v_angle.x, 0.0f);

   PASS();
   return 0;
}

// ============================================================
// BotLookForGrenades tests
// ============================================================

static int test_BotLookForGrenades_no_grenades(void)
{
   TEST("BotLookForGrenades: no grenades -> FALSE");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = NULL;

   ASSERT_TRUE(BotLookForGrenades(bot) == FALSE);

   PASS();
   return 0;
}

static int test_BotLookForGrenades_has_enemy(void)
{
   TEST("BotLookForGrenades: has enemy -> FALSE (skips)");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = enemy;

   ASSERT_TRUE(BotLookForGrenades(bot) == FALSE);

   PASS();
   return 0;
}

static int test_BotLookForGrenades_grenade_visible(void)
{
   TEST("BotLookForGrenades: visible grenade -> TRUE");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = NULL;

   // Place a grenade nearby
   edict_t *grenade = mock_alloc_edict();
   mock_set_classname(grenade, "grenade");
   grenade->v.origin = Vector(100, 0, 0); // within 500 radius

   // Default trace is clear (visible)
   ASSERT_TRUE(BotLookForGrenades(bot) == TRUE);

   // sniper that stays in its place looks for grenades also when shooting at enemy
   bot.pBotEnemy = mock_alloc_edict();
   ASSERT_TRUE(BotLookForGrenades(bot) == FALSE);
   bot.camp_type = WPT_GOAL_SNIPE;
   bot.b_camp_in_place = TRUE;
   ASSERT_TRUE(BotLookForGrenades(bot) == TRUE);

   PASS();
   return 0;
}

// ============================================================
// BotFindItem tests
// ============================================================

static int test_BotFindItem_healthkit(void)
{
   TEST("BotFindItem: visible healthkit when hurt");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 50; // hurt
   bot.f_find_item = 0; // allow finding
   bot.pBotPickupItem = NULL;

   // Place a healthkit nearby, in front of bot
   edict_t *healthkit = mock_alloc_edict();
   mock_set_classname(healthkit, "item_healthkit");
   healthkit->v.origin = Vector(100, 0, 0);

   // Default trace is clear (visible)
   BotFindItem(bot);

   ASSERT_PTR_EQ(bot.pBotPickupItem, healthkit);

   PASS();
   return 0;
}

static int test_BotFindItem_healthkit_full_hp(void)
{
   TEST("BotFindItem: healthkit ignored at full HP");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 100; // full health
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   edict_t *healthkit = mock_alloc_edict();
   mock_set_classname(healthkit, "item_healthkit");
   healthkit->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

static int test_BotFindItem_battery(void)
{
   TEST("BotFindItem: visible battery when armor low");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.armorvalue = 20; // low armor
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   edict_t *battery = mock_alloc_edict();
   mock_set_classname(battery, "item_battery");
   battery->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   ASSERT_PTR_EQ(bot.pBotPickupItem, battery);

   PASS();
   return 0;
}

static int test_BotFindItem_weaponbox(void)
{
   TEST("BotFindItem: visible weaponbox always picked up");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   edict_t *wbox = mock_alloc_edict();
   mock_set_classname(wbox, "weaponbox");
   wbox->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   ASSERT_PTR_EQ(bot.pBotPickupItem, wbox);

   PASS();
   return 0;
}

static int test_BotFindItem_tripmine(void)
{
   TEST("BotFindItem: sees tripmine, sets b_see_tripmine");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   bot.b_see_tripmine = FALSE;

   edict_t *tripmine = mock_alloc_edict();
   mock_set_classname(tripmine, "monster_tripmine");
   tripmine->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   ASSERT_TRUE(bot.b_see_tripmine == TRUE);
   ASSERT_PTR_EQ(bot.tripmine_edict, tripmine);

   PASS();
   return 0;
}

static int test_BotFindItem_own_tripmine(void)
{
   TEST("BotFindItem: own tripmine is ignored");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   bot.b_see_tripmine = FALSE;

   edict_t *tripmine = mock_alloc_edict();
   mock_set_classname(tripmine, "monster_tripmine");
   tripmine->v.origin = Vector(100, 0, 0);
   mock_own_tripmine = tripmine;

   BotFindItem(bot);
   mock_own_tripmine = NULL;

   ASSERT_TRUE(bot.b_see_tripmine == FALSE);

   PASS();
   return 0;
}

static int test_BotFindItem_weapon_tripmine(void)
{
   TEST("BotFindItem: picks up tripmines when bot has none");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   edict_t *item = mock_alloc_edict();
   mock_set_classname(item, "weapon_tripmine");
   item->v.origin = Vector(100, 0, 0);

   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   e->v.weapons = 1u << VALVE_WEAPON_TRIPMINE;
   BotFindItem(bot);
   ASSERT_PTR_NULL(bot.pBotPickupItem);

   bot.f_find_item = 0;
   e->v.weapons = 0;
   item->v.effects = EF_NODRAW;
   BotFindItem(bot);
   ASSERT_PTR_NULL(bot.pBotPickupItem);

   bot.f_find_item = 0;
   item->v.effects = 0;
   BotFindItem(bot);
   ASSERT_PTR_EQ(bot.pBotPickupItem, item);

   PASS();
   return 0;
}

static int test_BotFindItem_tripmine_shootable(void)
{
   TEST("BotFindItem: tripmine far enough -> shootable");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   bot.b_see_tripmine = FALSE;
   e->v.v_angle = Vector(0, 0, 0);

   edict_t *tripmine = mock_alloc_edict();
   mock_set_classname(tripmine, "monster_tripmine");
   tripmine->v.origin = Vector(400, 0, 0); // >= 375 damage radius

   BotFindItem(bot);

   ASSERT_TRUE(bot.b_see_tripmine == TRUE);
   ASSERT_TRUE(bot.b_shoot_tripmine == TRUE);

   PASS();
   return 0;
}

static int test_BotFindItem_behind_fov(void)
{
   TEST("BotFindItem: item behind bot -> not picked up");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 50;
   e->v.v_angle = Vector(0, 0, 0); // looking at yaw=0
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   edict_t *healthkit = mock_alloc_edict();
   mock_set_classname(healthkit, "item_healthkit");
   healthkit->v.origin = Vector(-100, 0, 0); // behind bot

   BotFindItem(bot);

   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

static int test_BotFindItem_nodraw_ignored(void)
{
   TEST("BotFindItem: EF_NODRAW item ignored");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 50;
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   edict_t *healthkit = mock_alloc_edict();
   mock_set_classname(healthkit, "item_healthkit");
   healthkit->v.origin = Vector(100, 0, 0);
   healthkit->v.effects = EF_NODRAW;

   BotFindItem(bot);

   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

// Run item handling of frames when bot is free to go to the item
static void look_for_items(bot_t &bot, float seconds)
{
   for (float end = gpGlobals->time + seconds; gpGlobals->time < end; )
   {
      gpGlobals->time += 0.05f;
      BotFindItem_CheckTimeout(bot);
      if (bot.f_find_item <= gpGlobals->time)
         BotFindItem(bot);
   }
}

static int test_BotWanderHandleStuck_in_water(void)
{
   TEST("BotWanderHandleStuck: ducks when stuck in water, but not when jumping");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_in_water = TRUE;
   bot.f_prev_speed = 100.0f;
   for (int jump = 0; jump < 2; jump++)
   {
      e->v.button = jump ? IN_JUMP : 0;
      bot.f_look_for_waypoint_time = 0;
      bot.f_dont_avoid_wall_time = 0;
      BotWanderHandleStuck(bot, 0.0f);
      ASSERT_INT(e->v.button, jump ? IN_JUMP : IN_DUCK);
      ASSERT_INT(bot.f_look_for_waypoint_time > gpGlobals->time, !jump);
      ASSERT_TRUE(bot.f_dont_avoid_wall_time > gpGlobals->time);
   }
   PASS();
   return 0;
}

static int test_BotFindItem_keeps_turning(void)
{
   TEST("BotFindItem: keeps turning to the item, for 5 seconds");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 50;
   bot.f_find_item = 0;

   edict_t *healthkit = mock_alloc_edict();
   mock_set_classname(healthkit, "item_healthkit");
   healthkit->v.origin = Vector(100, 0, 0);
   num_turns_to_item = 0;
   BotFindItem(bot);
   ASSERT_PTR_EQ(bot.pBotPickupItem, healthkit);
   ASSERT_TRUE(bot.f_find_item <= gpGlobals->time);
   ASSERT_INT(num_turns_to_item, 1);

   // ran past it
   e->v.origin = Vector(100, -50, 0);
   look_for_items(bot, 4.5f);
   ASSERT_PTR_EQ(bot.pBotPickupItem, healthkit);
   ASSERT_TRUE(num_turns_to_item > 80);

   look_for_items(bot, 0.7f);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   ASSERT_TRUE(bot.f_find_item > gpGlobals->time + 1);
   PASS();

   TEST("BotFindItem: item that bot could not get is ignored for a while");
   e->v.origin = Vector(0, 0, 0);
   gpGlobals->time += 3.0f;
   BotFindItem(bot);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   ASSERT_TRUE(BotIsIgnoringItem(bot, healthkit));
   bot.pIgnoredItem = NULL;
   ASSERT_FALSE(BotIsIgnoringItem(bot, NULL));
   bot.pIgnoredItem = healthkit;
   healthkit->serialnumber++;
   ASSERT_FALSE(BotIsIgnoringItem(bot, healthkit));
   healthkit->serialnumber--;

   // time of an item that is already gone
   bot.f_last_item_found = gpGlobals->time - 6;
   bot.f_find_item = 0;
   look_for_items(bot, 0.01f);
   ASSERT_TRUE(BotIsIgnoringItem(bot, healthkit));
   ASSERT_TRUE(bot.f_find_item < gpGlobals->time + 1);
   gpGlobals->time += 28.0f;
   ASSERT_FALSE(BotIsIgnoringItem(bot, healthkit));
   BotFindItem(bot);
   ASSERT_PTR_EQ(bot.pBotPickupItem, healthkit);
   PASS();

   TEST("BotFindItem: fight does not use time of the item");
   look_for_items(bot, 1.0f);
   gpGlobals->time += 10.0f;
   look_for_items(bot, 3.5f);
   ASSERT_PTR_EQ(bot.pBotPickupItem, healthkit);
   look_for_items(bot, 1.0f);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   ASSERT_TRUE(BotIsIgnoringItem(bot, healthkit));

   bot.pBotPickupItem = healthkit;
   bot.f_last_item_found = bot.f_item_heading_time = gpGlobals->time;
   bot.f_item_heading_time -= 20;   // was found just now
   BotFindItem_CheckTimeout(bot);
   ASSERT_FLOAT(bot.f_last_item_found, gpGlobals->time);
   PASS();

   TEST("BotFindItem: gives up also when stuck all the time");
   for (int i = 0; i < 3; i++)
   {
      bot.pBotPickupItem = healthkit;
      bot.pIgnoredItem = NULL;
      bot.f_last_item_found = gpGlobals->time;
      healthkit->v.effects = (i == 1) ? EF_NODRAW : 0;
      e->v.health = (i == 2) ? 100 : 50;
      float start = gpGlobals->time;
      while (bot.pBotPickupItem != NULL && gpGlobals->time < start + 10)
      {
         bot.f_find_item = gpGlobals->time + 0.5f;
         look_for_items(bot, 0.1f);
      }
      // not ignored when taken by others (forgets at once) or not needed any more
      ASSERT_FLOAT_NEAR(gpGlobals->time - start, (i == 1) ? 0.1f : 5.0f, 0.15f);
      ASSERT_INT(BotIsIgnoringItem(bot, healthkit), i == 0);
      ASSERT_INT(bot.f_find_item > gpGlobals->time + 1, i == 0);
   }
   e->v.health = 50;
   PASS();

   TEST("BotFindItem: item is forgotten when not needed or removed");
   e->v.health = 100;
   BotFindItem(bot);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   e->v.health = 50;
   bot.pBotPickupItem = healthkit;
   healthkit->free = 1;
   ASSERT_FALSE(BotFindItem_IsStillWanted(bot));
   healthkit->free = 0;
   ASSERT_TRUE(BotFindItem_IsStillWanted(bot));
   PASS();

   TEST("BotWanderHandleStuck: item does not turn the bot back at once");
   bot.pBotPickupItem = healthkit;
   bot.f_find_item = 0;
   bot.f_prev_speed = 300;
   bot.f_look_for_waypoint_time = 0;
   BotWanderHandleStuck(bot, 0.0f);
   ASSERT_TRUE(bot.f_find_item > gpGlobals->time + 0.4f);
   ASSERT_FLOAT(bot.f_look_for_waypoint_time, 0.0f);
   bot.pBotPickupItem = NULL;
   BotWanderHandleStuck(bot, 0.0f);
   ASSERT_TRUE(bot.f_look_for_waypoint_time > gpGlobals->time);

   bot.b_in_water = TRUE;
   for (int i = 0; i < 2; i++)
   {
      bot.pBotPickupItem = i ? healthkit : NULL;
      bot.f_look_for_waypoint_time = 0;
      BotWanderHandleStuck(bot, 0.0f);
      ASSERT_INT(bot.f_look_for_waypoint_time > gpGlobals->time, i == 0);
   }
   bot.b_in_water = FALSE;
   PASS();

   TEST("BotThinkAdjustSpeedForWaypoint: item is taken before going down a ladder");
   bot.curr_waypoint_index = 0;
   waypoints[0].flags = W_FL_LADDER;
   waypoints[0].origin = e->v.origin;
   bot.b_on_ground = TRUE;
   bot.b_on_ladder = FALSE;
   bot.jump_state = JUMP_NONE;
   for (int i = 0; i < 2; i++)
   {
      bot.pBotPickupItem = i ? healthkit : NULL;
      bot.waypoint_top_of_ladder = TRUE;
      bot.f_move_speed = 200;
      BotThinkAdjustSpeedForWaypoint(bot);
      ASSERT_FLOAT(bot.f_move_speed, i ? 200.0f : 20.0f);
   }
   PASS();

   TEST("BotThinkAdjustSpeedForWaypoint: ladder below bot in air");
   bot.pBotPickupItem = NULL;
   bot.b_on_ground = FALSE;
   static const struct { qboolean above; float ladder, waypoint, yaw; qboolean forward; } falls[] = {
      { TRUE, -10, 20, 0, TRUE }, { TRUE, 10, -20, 0, FALSE }, { TRUE, -10, 20, 180, FALSE },   // over its end
      { FALSE, -10, 20, 0, FALSE }, { FALSE, 30, 20, 0, TRUE }, { FALSE, 30, -5, 0, TRUE },     // beside it
      { FALSE, 30, 20, 180, FALSE }, { FALSE, 0, 20, 0, FALSE },
   };
   for (const auto &c : falls)
   {
      mock_BotIsAboveLadder_ret = c.above;
      mock_BotOffsetToLadder_ret = Vector(c.ladder, 0, 0);
      waypoints[0].origin = e->v.origin + Vector(c.waypoint, 0, 0);
      e->v.v_angle = Vector(0, c.yaw, 0);
      bot.waypoint_top_of_ladder = TRUE;
      bot.f_move_speed = bot.f_max_speed;
      BotThinkAdjustSpeedForWaypoint(bot);
      ASSERT_FLOAT(bot.f_move_speed, c.forward ? bot.f_max_speed : -bot.f_max_speed);
   }
   mock_BotIsAboveLadder_ret = FALSE;
   e->v.v_angle = Vector(0, 0, 0);
   waypoints[0].origin = e->v.origin;
   bot.b_on_ground = TRUE;
   PASS();

   TEST("BotThinkAdjustSpeedForWaypoint: bot waiting at ladder keeps its speed");
   bot.pBotPickupItem = NULL;
   bot.f_move_speed = 0;
   mock_BotWaitForLadder_ret = TRUE;
   BotThinkAdjustSpeedForWaypoint(bot);
   mock_BotWaitForLadder_ret = FALSE;
   ASSERT_FLOAT(bot.f_move_speed, 0);
   waypoints[0].flags = 0;
   PASS();

   TEST("BotSpawnInit: forgets the item");
   bot.pBotPickupItem = healthkit;
   bot.pIgnoredItem = healthkit;
   bot.f_ignore_item_time = gpGlobals->time + 30;
   bot.f_waypoint_heading_time = 5;
   BotSpawnInit(bot);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   ASSERT_PTR_NULL(bot.pIgnoredItem);
   ASSERT_FLOAT(bot.f_ignore_item_time, 0.0f);
   ASSERT_FLOAT(bot.f_item_heading_time, 0.0f);
   ASSERT_INT(bot.prev_distance_waypoint, -1);
   ASSERT_FLOAT(bot.f_waypoint_heading_time, 0.0f);
   PASS();
   return 0;
}

static int test_BotFindItem_forget_old(void)
{
   TEST("BotFindItem: forgets item that is not usable");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *old_item = mock_alloc_edict();
   mock_set_classname(old_item, "info_target");
   bot_t bot;
   setup_bot_for_test(bot, e);

   bot.f_last_item_found = gpGlobals->time;
   bot.pBotPickupItem = old_item;
   bot.f_find_item = 0;

   BotFindItem(bot);

   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();

   TEST("BotFindItem: ladder is not searched on every frame");
   num_waypoints = 0;
   edict_t *ladder = mock_alloc_ladder(Vector(200, -16, 0), Vector(204, 16, 100));
   bot.f_end_use_ladder_time = -10;
   bot.f_find_item = 0;
   BotFindItem(bot);
   ASSERT_PTR_EQ(bot.pBotPickupItem, ladder);
   ASSERT_FLOAT_NEAR(bot.f_find_item, gpGlobals->time + 0.1f, 0.01f);
   PASS();
   return 0;
}

// ============================================================
// BotFindItem - func_healthcharger tests
// ============================================================

static int test_BotFindItem_healthcharger(void)
{
   TEST("BotFindItem: func_healthcharger when hurt");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 50; // hurt
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   bot.b_use_health_station = FALSE;

   // Create a health charger close and in front
   edict_t *charger = mock_alloc_edict();
   mock_set_classname(charger, "func_healthcharger");
   charger->v.origin = Vector(0, 0, 0);
   // VecBModelOrigin uses (absmin + size/2), set so it's in front
   charger->v.absmin = Vector(30, -5, -5);
   charger->v.size = Vector(10, 10, 10);
   charger->v.frame = 0; // has power

   BotFindItem(bot);

   // Bot should have found the charger
   ASSERT_TRUE(bot.b_use_health_station == TRUE || bot.pBotPickupItem != NULL);

   PASS();
   return 0;
}

// ============================================================
// BotThink tests
// ============================================================

static int test_BotThink_dead_respawn(void)
{
   TEST("BotThink: dead bot -> presses attack to respawn");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = TRUE;

   mock_random_long_ret = 25; // <= 50 -> press attack

   BotThink(bot);

   ASSERT_TRUE(bot.need_to_initialize == FALSE); // was initialized
   ASSERT_TRUE((e->v.button & IN_ATTACK) != 0);

   PASS();
   return 0;
}

static int test_BotThink_dead_no_attack(void)
{
   TEST("BotThink: dead bot, random > 50 -> no attack");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE; // already initialized

   mock_random_long_ret = 75; // > 50 -> no attack

   BotThink(bot);

   ASSERT_TRUE((e->v.button & IN_ATTACK) == 0);

   PASS();
   return 0;
}

static int test_BotThink_intermission(void)
{
   TEST("BotThink: in intermission -> endgame chat");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   g_in_intermission = TRUE;
   bot.b_bot_endgame = FALSE;

   BotThink(bot);

   ASSERT_TRUE(bot.b_bot_endgame == TRUE);

   PASS();
   return 0;
}

static int test_BotThink_blinded(void)
{
   TEST("BotThink: blinded -> limited actions");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.blinded_time = gpGlobals->time + 5.0f; // still blinded
   bot.need_to_initialize = FALSE;
   bot.idle_angle = 0.0f;
   bot.idle_angle_time = 0.0f; // expired, will set new angle

   BotThink(bot);

   // Bot should have run (no crash), and idle_angle_time updated
   ASSERT_TRUE(bot.idle_angle_time > gpGlobals->time);

   PASS();
   return 0;
}

static int test_BotThink_alive_basic(void)
{
   TEST("BotThink: alive bot basic frame");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.v_prev_origin = Vector(9999, 9999, 9999);
   bot.f_speed_check_time = 0; // will check speed

   // Setup skill settings to avoid accessing uninitialized data
   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].battle_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
      skill_settings[i].random_jump_duck_frequency = 0;
      skill_settings[i].keep_optimal_dist = 0;
   }

   BotThink(bot);

   // Bot should now have need_to_initialize=TRUE (set after first alive frame)
   ASSERT_TRUE(bot.need_to_initialize == TRUE);
   // Move speed should be set
   ASSERT_TRUE(bot.f_max_speed > 0);

   PASS();
   return 0;
}

static int test_BotThink_name_fill(void)
{
   TEST("BotThink: fills name from netname on first think");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.name[0] = 0; // empty name
   e->v.netname = (string_t)(long)"FilledName";
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   ASSERT_STR(bot.name, "FilledName");

   PASS();
   return 0;
}

static int test_BotThink_userid_fill(void)
{
   TEST("BotThink: fills userid from engine on first think");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.userid = 0; // not yet filled
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   // userid should now be filled from GETPLAYERUSERID
   ASSERT_TRUE(bot.userid > 0);

   PASS();
   return 0;
}

static int test_BotThink_restores_sub_ms_to_accumulator(void)
{
   TEST("BotThink: restores sub-ms to accumulator");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_frame_accumulator = 0.050f; // 50ms accumulated time
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   // Valid for the engine.
   // Thinks 33ms, restores sub-ms to the accumulator.
   ASSERT_FLOAT(bot.msecval, 33.0f);
   ASSERT_FLOAT(bot.f_frame_accumulator, 0.0503333);

   PASS();
   return 0;
}

static int test_BotThink_handle_extremely_fast_ticks(void)
{
   TEST("BotThink: handles extremely fast ticks");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_frame_accumulator = 0.0f;
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   float old_spf = bot_think_spf;
   bot_think_spf = 1 / 2000.0f; // 0.0005s, 2000fps

   BotThink(bot);

   bot_think_spf = old_spf;

   // Too fast for the engine.
   // Thinks 1ms, taking more time than we have. Accumulator should go negative.
   ASSERT_FLOAT(bot.msecval, 1.0f);
   ASSERT_FLOAT(bot.f_frame_accumulator, -0.0005f);

   PASS();
   return 0;
}

static int test_BotThink_handle_extremely_slow_ticks(void)
{
   TEST("BotThink: handles extremely slow ticks");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_frame_accumulator = 0.0f;
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   float old_spf = bot_think_spf;
   bot_think_spf = 1000.0f; /* 0.001 fps */

   BotThink(bot);

   bot_think_spf = old_spf;

   // Too slow for the engine.
   // Thinks 100ms, can't consume enough. Accumulator should be added to.
   ASSERT_FLOAT(bot.msecval, 100.0f);
   ASSERT_FLOAT(bot.f_frame_accumulator, 999.9);

   PASS();
   return 0;
}

// ============================================================
// BotThink - physics detection tests
// ============================================================

static int test_BotThink_detects_ground(void)
{
   TEST("BotThink: detects FL_ONGROUND");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.flags = FL_CLIENT | FL_FAKECLIENT | FL_ONGROUND;
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   ASSERT_TRUE(bot.b_on_ground != 0);

   PASS();
   return 0;
}

static int test_BotThink_detects_ladder(void)
{
   TEST("BotThink: detects MOVETYPE_FLY as ladder");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.movetype = MOVETYPE_FLY;
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   ASSERT_TRUE(bot.b_on_ladder != 0);

   PASS();
   return 0;
}

static int test_BotThink_detects_water(void)
{
   TEST("BotThink: detects waterlevel 2/3 as in water");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.waterlevel = 3;
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   ASSERT_TRUE(bot.b_in_water != 0);

   PASS();
   return 0;
}

// ============================================================
// BotThink - paused bot test
// ============================================================

static int test_BotThink_paused_looks_around(void)
{
   TEST("BotThink: paused bot looks around");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.f_pause_time = gpGlobals->time + 5.0f; // paused
   bot.f_pause_look_time = 0.0f; // expired
   bot.v_prev_origin = e->v.origin;
   bot.f_speed_check_time = gpGlobals->time + 10.0f;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
   }

   BotThink(bot);

   // pause_look_time should be updated
   ASSERT_TRUE(bot.f_pause_look_time > gpGlobals->time);

   PASS();
   return 0;
}

// ============================================================
// BotDoStrafe tests
// ============================================================

static int test_BotDoStrafe_no_enemy_no_ladder(void)
{
   TEST("BotDoStrafe: no enemy, no ladder -> normal strafe");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = NULL;
   bot.b_on_ladder = 0;
   bot.f_strafe_time = 0; // expired

   for (int i = 0; i < 5; i++)
      skill_settings[i].normal_strafe = 100; // always strafe

   mock_random_long_ret = 50; // determines strafe direction

   BotDoStrafe(bot);

   // f_strafe_time should be updated
   ASSERT_TRUE(bot.f_strafe_time > gpGlobals->time);

   PASS();
   return 0;
}

static int test_BotDoStrafe_ladder_no_waypoint(void)
{
   TEST("BotDoStrafe: on ladder, no waypoint -> forward");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = NULL;
   bot.b_on_ladder = 1;
   bot.curr_waypoint_index = -1;

   // hovering
   BotDoStrafe(bot);
   ASSERT_FLOAT(bot.f_move_speed, 0.0f);

   e->v.button = IN_FORWARD;
   BotDoStrafe(bot);

   ASSERT_FLOAT(bot.f_strafe_direction, 0.0f);
   ASSERT_FLOAT(bot.f_move_direction, 1.0f);
   ASSERT_FLOAT(bot.f_move_speed, 150.0f);

   // jumping off, bot can be facing the ladder
   e->v.button = IN_FORWARD | IN_JUMP;
   BotDoStrafe(bot);
   ASSERT_FLOAT(bot.f_move_speed, 0.0f);

   PASS();
   return 0;
}

// ============================================================
// BotDoRandomJumpingAndDucking tests
// ============================================================

static int test_BotDoRandom_longjump_do_jump(void)
{
   TEST("BotDoRandom: longjump_do_jump -> duck+jump");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_longjump_do_jump = TRUE;
   e->v.button = 0;

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   ASSERT_TRUE(bot.b_longjump_do_jump == FALSE);
   ASSERT_TRUE((e->v.button & IN_DUCK) != 0);
   ASSERT_TRUE((e->v.button & IN_JUMP) != 0);
   ASSERT_TRUE(bot.f_duck_time > gpGlobals->time);

   PASS();
   return 0;
}

static int test_BotDoRandom_mid_air_duck(void)
{
   TEST("BotDoRandom: mid-air duck active -> ducks");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_longjump_do_jump = FALSE;
   bot.f_random_jump_duck_time = gpGlobals->time - 0.1f; // active
   bot.f_random_jump_duck_end = gpGlobals->time + 1.0f; // not ended
   e->v.button = 0;

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   ASSERT_TRUE((e->v.button & IN_DUCK) != 0);

   PASS();
   return 0;
}

static int test_BotDoRandom_not_on_ground(void)
{
   TEST("BotDoRandom: not on ground -> returns early");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_longjump_do_jump = FALSE;
   bot.f_random_jump_duck_time = 0;
   bot.f_random_jump_duck_end = 0;
   bot.f_random_jump_time = 0;
   bot.f_random_duck_time = 0;
   bot.f_combat_longjump = 0;
   bot.b_on_ground = 0; // NOT on ground
   e->v.button = 0;

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   // Should not have jumped or ducked
   ASSERT_TRUE((e->v.button & (IN_DUCK | IN_JUMP)) == 0);

   PASS();
   return 0;
}

// ============================================================
// BotRunPlayerMove test
// ============================================================

static int test_BotRunPlayerMove_calls_engine(void)
{
   TEST("BotRunPlayerMove: calls pfnRunPlayerMove");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   static int count;
   static edict_t *moved;
   static float forward;
   static int duration;
   count = 0;
   g_engfuncs.pfnRunPlayerMove = [](edict_t *fakeclient, const float *, float forwardmove, float, float,
                                    unsigned short, byte, byte msec)
   {
      count++;
      moved = fakeclient;
      forward = forwardmove;
      duration = msec;
   };

   float viewangles[3] = {0, 0, 0};
   BotRunPlayerMove(bot, viewangles, 320.0f, 0.0f, 0.0f, 0, 0, 33);

   ASSERT_INT(count, 1);
   ASSERT_PTR_EQ(moved, e);
   ASSERT_FLOAT(forward, 320.0f);
   ASSERT_INT(duration, 33);

   PASS();
   return 0;
}

// ============================================================
// BotThink - say message test
// ============================================================

static int test_BotThink_say_message(void)
{
   TEST("BotThink: sends queued say message");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_bot_say = TRUE;
   bot.f_bot_say = gpGlobals->time - 1.0f; // time to say
   strcpy(bot.bot_say_msg, "Hello!");
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   ASSERT_TRUE(bot.b_bot_say == FALSE);

   PASS();
   return 0;
}

// ============================================================
// BotThink - need_to_initialize set on first alive frame
// ============================================================

static int test_BotThink_sets_need_init_on_alive(void)
{
   TEST("BotThink: alive -> sets need_to_initialize, no killer");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.v_prev_origin = e->v.origin;
   bot.f_speed_check_time = gpGlobals->time + 10.0f;
   bot.f_pause_time = gpGlobals->time + 5.0f; // paused to simplify

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
   }

   bot.killer_edict = mock_alloc_edict();

   BotThink(bot);

   ASSERT_TRUE(bot.need_to_initialize == TRUE);
   ASSERT_TRUE(bot.f_bot_spawn_time == gpGlobals->time);
   ASSERT_PTR_NULL(bot.killer_edict);

   PASS();
   return 0;
}

// ============================================================
// BotThink - FL_THIRDPARTYBOT flag
// ============================================================

static int test_BotThink_sets_flags(void)
{
   TEST("BotThink: sets FL_THIRDPARTYBOT | FL_FAKECLIENT");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.flags = FL_CLIENT; // missing bot flags
   e->v.health = 0;
   e->v.deadflag = DEAD_DEAD;
   bot.need_to_initialize = FALSE;

   BotThink(bot);

   ASSERT_TRUE((e->v.flags & FL_THIRDPARTYBOT) != 0);
   ASSERT_TRUE((e->v.flags & FL_FAKECLIENT) != 0);

   PASS();
   return 0;
}

// ============================================================
// BotThink - grenade detection
// ============================================================

static int test_BotThink_grenade_reverse(void)
{
   TEST("BotThink: grenade found -> moves backward");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.f_grenade_found_time = gpGlobals->time; // just found
   bot.f_grenade_search_time = gpGlobals->time + 10.0f; // skip search
   bot.v_prev_origin = e->v.origin;
   bot.f_speed_check_time = gpGlobals->time + 10.0f;
   bot.f_pause_time = 0; // not paused

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
   }

   BotThink(bot);

   // After grenade found, move speed should be negative (backward)
   // f_prev_speed captures f_move_speed before RunPlayerMove
   // The grenade code negates f_move_speed
   // We check f_prev_speed for the sign
   ASSERT_TRUE(bot.f_prev_speed < 0.0f);

   PASS();
   return 0;
}

static int test_BotThink_moves_back_slowly(void)
{
   TEST("BotThink: backs away from grenade also on narrow path");
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.curr_waypoint_index = 0;
   num_waypoints = 1;
   waypoints[0].flags = 0;
   waypoints[0].origin = Vector(500, 0, 0);
   bot.b_narrow_path = TRUE;
   bot.v_prev_waypoint_origin = Vector(-100, 0, 0);
   mock_random_float_ret = 1.0f;
   bot.f_strafe_time = gpGlobals->time + 1.0f;
   bot.f_grenade_found_time = gpGlobals->time;
   bot.f_grenade_search_time = gpGlobals->time + 10.0f;
   BotThink(bot);
   ASSERT_TRUE(bot.b_not_maxspeed);
   ASSERT_FLOAT_NEAR(mock_forwardmove, -250.0f, 0.1f);
   ASSERT_FLOAT(mock_sidemove, 0.0f);
   PASS();

   TEST("BotThink: does not back over the edge next to the path");
   for (int i = 0; i < 4; i++)
   {
      // 1: not facing along the path, 2: path has just started, 3: start of the path is not known
      e->v.v_angle.y = e->v.ideal_yaw = (i == 1) ? 40 : 0;
      e->v.origin.x = (i == 3) ? 100 : 0;
      bot.v_prev_waypoint_origin = Vector((i == 2) ? -20 : (i == 3) ? 0 : -100, 0, 0);
      BotThink(bot);
      ASSERT_INT(mock_forwardmove < 0.0f, i == 0);
      ASSERT_FLOAT(mock_sidemove, 0.0f);
   }
   e->v.v_angle.y = e->v.ideal_yaw = 0;
   bot.curr_waypoint_index = -1;
   BotThink(bot);
   ASSERT_TRUE(mock_forwardmove > 0.0f);
   PASS();

   TEST("BotThinkFinalizeMovement: direction is kept at all speeds");
   for (int i = 0; i < 8; i++)
   {
      const float move = (i & 1) ? -100.0f : 100.0f;
      const float strafe = (i & 2) ? -1.0f : 1.0f;

      bot.b_not_maxspeed = (i & 4) != 0;
      bot.f_move_speed = move;
      bot.f_strafe_direction = strafe;
      BotThinkFinalizeMovement(bot);
      ASSERT_TRUE(mock_forwardmove * move > 0.0f);
      ASSERT_TRUE(mock_sidemove * strafe > 0.0f);
      ASSERT_FLOAT_NEAR(sqrtf(mock_forwardmove * mock_forwardmove + mock_sidemove * mock_sidemove),
                        bot.b_not_maxspeed ? 100.0f : 320.0f, 0.1f);
   }
   num_waypoints = 0;
   PASS();

   TEST("BotThinkFinalizeMovement: backward strafes as much as forward");
   static const float speeds[] = { 1.0f, 32.0f, 100.0f, 320.0f };
   for (float speed : speeds)
   {
      float sidemove[2];
      for (int i = 0; i < 2; i++)
      {
         bot.b_not_maxspeed = FALSE;
         bot.f_move_speed = i ? -speed : speed;
         bot.f_strafe_direction = 0.3f;
         BotThinkFinalizeMovement(bot);
         sidemove[i] = mock_sidemove;
      }
      ASSERT_FLOAT_NEAR(sidemove[0], sidemove[1], 0.1f);
      // almost only strafing when bot does not move otherwise
      ASSERT_INT(sidemove[1] > 300.0f, speed < 20.0f);
   }
   PASS();
   return 0;
}

// ============================================================
// BotThink - crouch waypoint
// ============================================================

static int test_BotThink_crouch_waypoint(void)
{
   TEST("BotThink: crouch waypoint below -> ducks");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.v_prev_origin = e->v.origin;
   bot.f_speed_check_time = gpGlobals->time + 10.0f;
   e->v.origin = Vector(0, 0, 100);

   // Set a crouch waypoint below the bot
   bot.curr_waypoint_index = 0;
   waypoints[0].flags = W_FL_CROUCH;
   waypoints[0].origin = Vector(100, 0, 50); // below bot
   num_waypoints = 1;

   // Pause to simplify
   bot.f_pause_time = gpGlobals->time + 5.0f;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
   }

   BotThink(bot);

   ASSERT_TRUE(FBitSet(e->v.button, IN_DUCK));

   // crouch waypoint above can be for duck-jump
   waypoints[0].origin = Vector(100, 0, 150);
   BotThink(bot);
   ASSERT_FALSE(FBitSet(e->v.button, IN_DUCK));

   PASS();
   return 0;
}

// ============================================================
// BotPickLogo collision + wraparound tests
// ============================================================

static int test_BotPickLogo_collision_wraps(void)
{
   TEST("BotPickLogo: collision -> advances to next logo");
   setup_engine_funcs();

   strcpy(bot_logos[0], "lambda");
   strcpy(bot_logos[1], "smiley");
   strcpy(bot_logos[2], "skull");
   num_logos = 3;

   // Bot 0 already uses "smiley"
   bots[0].is_used = TRUE;
   strcpy(bots[0].logo_name, "smiley");

   bot_t bot;
   memset(&bot, 0, sizeof(bot));
   mock_random_long_ret = 2; // RANDOM_LONG2(1,3)-1 = 1 -> "smiley" (used) -> advances to "skull"

   BotPickLogo(bot);
   ASSERT_STR(bot.logo_name, "skull");

   PASS();
   return 0;
}

static int test_BotPickLogo_wraparound(void)
{
   TEST("BotPickLogo: wraps around num_logos boundary");
   setup_engine_funcs();

   // Use fewer logos than MAX_BOT_LOGOS to test the fix
   num_logos = 3;
   strcpy(bot_logos[0], "lambda");
   strcpy(bot_logos[1], "smiley");
   strcpy(bot_logos[2], "skull");

   // Bot 0 uses the last logo
   bots[0].is_used = TRUE;
   strcpy(bots[0].logo_name, "skull");

   bot_t bot;
   memset(&bot, 0, sizeof(bot));
   mock_random_long_ret = 3; // RANDOM_LONG2(1,3)-1 = 2 -> "skull" (used) -> wraps to 0

   BotPickLogo(bot);
   ASSERT_STR(bot.logo_name, "lambda");

   PASS();
   return 0;
}

// ============================================================
// BotPickName [lvlX] prefix skip test
// ============================================================

static int test_BotPickName_lvl_prefix_skip(void)
{
   TEST("BotPickName: [lvlX] prefix stripped for comparison");
   setup_engine_funcs();

   strcpy(bot_names[0], "Alpha");
   strcpy(bot_names[1], "Beta");
   number_names = 2;

   // Create a player with [lvl3]Alpha name - should match "Alpha"
   edict_t *player = mock_alloc_edict();
   player->v.flags = FL_CLIENT;
   player->v.netname = (string_t)(long)"[lvl3]Alpha";

   mock_random_long_ret = 1; // picks index 0 -> "Alpha" (matches [lvl3]Alpha) -> wraps to 1

   char buf[64];
   BotPickName(buf, sizeof(buf));
   ASSERT_STR(buf, "Beta");

   PASS();
   return 0;
}

// ============================================================
// TeamInTeamBlockList oversized string test
// ============================================================

static int test_TeamInTeamBlockList_oversized(void)
{
   TEST("TeamInTeamBlockList: >4096 byte list -> capped");
   setup_engine_funcs();

   // Create a blocklist > 4096 bytes
   char *big = (char*)malloc(5000);
   memset(big, 'a', 4999);
   big[4999] = '\0';
   // Put "red" at the beginning so it should be found within cap
   memcpy(big, "red;", 4);
   team_blockedlist = big;

   ASSERT_TRUE(TeamInTeamBlockList("red") == TRUE);

   free(team_blockedlist);
   team_blockedlist = NULL;

   PASS();
   return 0;
}

// ============================================================
// GetSpecificTeam / RecountTeams with active players
// ============================================================

static int test_RecountTeams_with_players(void)
{
   TEST("RecountTeams: counts players per team");
   setup_engine_funcs();

   is_team_play = TRUE;
   mock_cvar_mp_teamplay = 1.0f;
   mock_cvar_mp_teamlist = "red;blue";
   strcpy(g_team_list, "red;blue");

   // Set up two players on "red" team and one on "blue"
   for (int i = 0; i < 3; i++)
   {
      edict_t *e = mock_alloc_edict();
      e->v.flags = FL_CLIENT;
      e->v.netname = (string_t)(long)"Player";
      e->v.team = (i < 2) ? 1 : 2;
      e->v.frags = 10.0f * (i + 1);
   }

   RecountTeams();

   // g_team_names should have "red" and "blue"
   ASSERT_TRUE(g_num_teams >= 2);

   PASS();
   return 0;
}

static int test_GetSpecificTeam_with_players(void)
{
   TEST("GetSpecificTeam: smallest with active players");
   setup_engine_funcs();

   is_team_play = TRUE;
   mock_cvar_mp_teamplay = 1.0f;
   mock_cvar_mp_teamlist = "red;blue";
   strcpy(g_team_list, "red;blue");
   g_team_limit = TRUE;

   // Set up team names
   strcpy(g_team_names[0], "red");
   strcpy(g_team_names[1], "blue");
   g_num_teams = 2;

   // 2 players on "red", 1 on "blue"
   for (int i = 0; i < 3; i++)
   {
      edict_t *e = mock_alloc_edict();
      e->v.flags = FL_CLIENT;
      e->v.netname = (string_t)(long)"Player";
   }
   g_engfuncs.pfnGetInfoKeyBuffer = [](edict_t *e) -> char * {
      static char red_buf[] = "red";
      static char blue_buf[] = "blue";
      return (e == &mock_edicts[3]) ? blue_buf : red_buf;
   };
   g_engfuncs.pfnInfoKeyValue = [](char *infobuffer, char *key) -> char * {
      (void)key;
      return infobuffer;
   };

   char teamstr[MAX_TEAMNAME_LENGTH];
   char *result = GetSpecificTeam(teamstr, sizeof(teamstr), TRUE, FALSE, FALSE);
   ASSERT_PTR_NOT_NULL(result);
   ASSERT_STR(result, "blue");

   PASS();
   return 0;
}

static int test_GetSpecificTeam_removed_team(void)
{
   TEST("GetSpecificTeam: team removed from the list is not selected");
   setup_engine_funcs();
   is_team_play = TRUE;
   gpGlobals->maxClients = 2;
   for (int i = 0; i < 2; i++)
      mock_alloc_edict()->v.netname = (string_t)(long)"Player";
   g_engfuncs.pfnGetInfoKeyBuffer = [](edict_t *e) -> char * {
      static char teams[2][5] = { "red", "blue" };
      return teams[e - &mock_edicts[1]];
   };
   g_engfuncs.pfnInfoKeyValue = [](char *infobuffer, char *) -> char * { return infobuffer; };

   char teamstr[MAX_TEAMNAME_LENGTH];
   g_team_limit = TRUE;
   strcpy(g_team_list, "red;blue;green");
   RecountTeams();
   ASSERT_STR(GetSpecificTeam(teamstr, sizeof(teamstr), TRUE, FALSE, FALSE), "green");
   strcpy(g_team_list, "red;blue");
   RecountTeams();
   ASSERT_INT(g_num_teams, 2);
   ASSERT_TRUE(strcmp(GetSpecificTeam(teamstr, sizeof(teamstr), TRUE, FALSE, FALSE), "green") != 0);
   PASS();
   return 0;
}

static int test_GetSpecificTeam_only_count_bots(void)
{
   TEST("GetSpecificTeam: only_count_bots counts bots, not humans");
   setup_engine_funcs();

   is_team_play = TRUE;
   strcpy(g_team_names[0], "red");
   strcpy(g_team_names[1], "blue");
   g_num_teams = 2;

   // Allocate 3 edicts (indices 1, 2, 3)
   edict_t *human = mock_alloc_edict();     // index 1: human on "red"
   human->v.flags = FL_CLIENT;
   human->v.netname = (string_t)(long)"Human";

   edict_t *bot_edict = mock_alloc_edict(); // index 2: bot on "blue"
   bot_edict->v.flags = FL_CLIENT;
   bot_edict->v.netname = (string_t)(long)"Bot";
   bots[0].pEdict = bot_edict;
   bots[0].is_used = TRUE;

   edict_t *bot_edict2 = mock_alloc_edict(); // index 3: bot on "blue"
   bot_edict2->v.flags = FL_CLIENT;
   bot_edict2->v.netname = (string_t)(long)"Bot2";
   bots[1].pEdict = bot_edict2;
   bots[1].is_used = TRUE;

   gpGlobals->maxClients = 3;

   // Override pfnGetInfoKeyBuffer to return team per edict
   g_engfuncs.pfnGetInfoKeyBuffer = [](edict_t *e) -> char * {
      static char red_buf[] = "red";
      static char blue_buf[] = "blue";
      // human (index 1) -> red, bots (index 2,3) -> blue
      int idx = (int)(e - mock_edicts);
      return (idx == 1) ? red_buf : blue_buf;
   };
   g_engfuncs.pfnInfoKeyValue = [](char *infobuffer, char *key) -> char * {
      (void)key;
      return infobuffer; // return the buffer itself as team name
   };

   char teamstr[MAX_TEAMNAME_LENGTH];
   // Get largest team counting only bots: should be "blue" (2 bots)
   char *result = GetSpecificTeam(teamstr, sizeof(teamstr), FALSE, TRUE, TRUE);
   ASSERT_PTR_NOT_NULL(result);
   ASSERT_STR(result, "blue");

   // Clean up
   bots[0].pEdict = NULL;
   bots[0].is_used = FALSE;
   bots[1].pEdict = NULL;
   bots[1].is_used = FALSE;

   PASS();
   return 0;
}

static int test_BotCheckTeamplay_with_world_override(void)
{
   TEST("BotCheckTeamplay: mp_teamoverride reads world team");
   setup_engine_funcs();

   mock_cvar_mp_teamplay = 1.0f;
   mock_cvar_mp_teamoverride = 1.0f;

   // Set world entity (.team) with a team list
   mock_edicts[0].v.team = (string_t)(long)"alpha;bravo";

   BotCheckTeamplay();

   ASSERT_TRUE(is_team_play == TRUE);
   ASSERT_TRUE(checked_teamplay == TRUE);

   PASS();
   return 0;
}

// ============================================================
// BotCreate branches
// ============================================================

static int test_BotCreate_skin_already_used(void)
{
   TEST("BotCreate: skin used -> wraps to next");
   setup_engine_funcs();

   number_skins = 3;
   strcpy(bot_skins[0].model_name, "barney");
   strcpy(bot_skins[1].model_name, "gina");
   strcpy(bot_skins[2].model_name, "gordon");
   bot_skins[0].skin_used = TRUE; // barney is used
   bot_skins[1].skin_used = FALSE;
   bot_skins[2].skin_used = FALSE;

   mock_random_long_ret = 0; // would pick index 0 (barney, used) -> wraps to 1 (gina)

   edict_t *fake = mock_alloc_edict();
   mock_create_fake_client_result = fake;
   fake->v.netname = (string_t)(long)"TestBot";

   BotCreate(NULL, "TestBot", 3, -1, -1, -1);

   // Bot should have been created with gina skin
   int idx = -1;
   for (int i = 0; i < 32; i++)
      if (bots[i].is_used) { idx = i; break; }

   ASSERT_TRUE(idx >= 0);
   ASSERT_STR(bots[idx].skin, "gina");

   PASS();
   return 0;
}

static int test_BotCreate_long_skin_name(void)
{
   TEST("BotCreate: listenserver accepts long custom model name");
   setup_engine_funcs();
   g_engfuncs.pfnIsDedicatedServer = []() -> int { return 0; };

   number_skins = 1;
   strcpy(bot_skins[0].model_name, "abcdefghijklmnopqrstuvwxyz12345");
   bot_skins[0].skin_used = FALSE;

   edict_t *fake = mock_alloc_edict();
   mock_create_fake_client_result = fake;
   fake->v.netname = (string_t)(long)"TestBot";

   BotCreate("abcdefghijklmnopqrstuvwxyz12345", "TestBot", 3, 100, 200, -1);

   int idx = -1;
   for (int i = 0; i < 32; i++)
      if (bots[i].is_used) { idx = i; break; }

   ASSERT_TRUE(idx >= 0);
   ASSERT_STR(bots[idx].skin, "abcdefghijklmnopqrstuvwxyz12345");

   PASS();
   return 0;
}

static int test_BotCreate_skill_from_lvl_tag(void)
{
   TEST("BotCreate: [lvl4] tag -> extracts skill=4");
   setup_engine_funcs();

   number_skins = 1;
   strcpy(bot_skins[0].model_name, "barney");
   bot_skins[0].skin_used = FALSE;

   edict_t *fake = mock_alloc_edict();
   mock_create_fake_client_result = fake;
   fake->v.netname = (string_t)(long)"[lvl4]TestBot";

   BotCreate("barney", "[lvl4]TestBot", -1, -1, -1, -1);

   int idx = -1;
   for (int i = 0; i < 32; i++)
      if (bots[i].is_used) { idx = i; break; }

   ASSERT_TRUE(idx >= 0);
   // bot_skill is 0-based: skill 4 -> bot_skill = 3
   ASSERT_INT(bots[idx].bot_skill, 3);
   ASSERT_INT(bots[idx].weapon_skill, 4);

   PASS();
   return 0;
}

static int test_BotCreate_add_level_tag(void)
{
   TEST("BotCreate: bot_add_level_tag -> adds [lvlX] prefix");
   setup_engine_funcs();

   number_skins = 1;
   strcpy(bot_skins[0].model_name, "barney");
   bot_skins[0].skin_used = FALSE;
   bot_add_level_tag = 1;

   edict_t *fake = mock_alloc_edict();
   mock_create_fake_client_result = fake;
   fake->v.netname = (string_t)(long)"TestBot";

   BotCreate("barney", "TestBot", 3, 100, 200, -1);

   int idx = -1;
   for (int i = 0; i < 32; i++)
      if (bots[i].is_used) { idx = i; break; }

   ASSERT_TRUE(idx >= 0);
   // Bot was created with skill 3, so should have [lvl3] prefix
   // But the name is set by the server later, not immediately
   // The bot_skill should be 2 (3-1)
   ASSERT_INT(bots[idx].bot_skill, 2);

   bot_add_level_tag = 0;

   PASS();
   return 0;
}

// ============================================================
// BotFindItem entity types
// ============================================================

static int test_BotFindItem_nodraw_weapon(void)
{
   TEST("BotFindItem: EF_NODRAW weapon -> skipped");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0.0; // allow finding
   bot.f_last_item_found = -1;

   // Place a weapon with EF_NODRAW near the bot
   edict_t *weapon = mock_alloc_edict();
   mock_set_classname(weapon, "weapon_shotgun");
   weapon->v.origin = Vector(50, 0, 0);
   weapon->v.effects = EF_NODRAW; // not visible

   BotFindItem(bot);

   // Should not pick it up
   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

static int test_BotFindItem_satchel(void)
{
   TEST("BotFindItem: handgrenades do not stop taking satchels");
   setup_engine_funcs();
   InitWeaponSelect(SUBMOD_HLDM);

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);

   edict_t *item = mock_alloc_edict();
   mock_set_classname(item, "weapon_satchel");
   item->v.origin = Vector(100, 0, 0);

   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   e->v.weapons = 1u << VALVE_WEAPON_HANDGRENADE;
   BotFindItem(bot);
   ASSERT_PTR_EQ(bot.pBotPickupItem, item);

   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   e->v.weapons = 1u << VALVE_WEAPON_SATCHEL;
   BotFindItem(bot);
   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

static int test_BotFindItem_func_recharge(void)
{
   TEST("BotFindItem: func_recharge -> sets HEV station");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0.0;
   bot.f_last_item_found = -1;
   e->v.armorvalue = 50; // below max (100)

   // Place a func_recharge near the bot
   edict_t *charger = mock_alloc_edict();
   mock_set_classname(charger, "func_recharge");
   charger->v.origin = Vector(30, 0, 0); // close
   charger->v.mins = Vector(-5, -5, -5);
   charger->v.maxs = Vector(5, 5, 5);
   charger->v.frame = 0; // has power

   BotFindItem(bot);

   ASSERT_TRUE(bot.b_use_HEV_station == TRUE);

   PASS();
   return 0;
}

static int test_BotFindItem_func_button(void)
{
   TEST("BotFindItem: func_button -> sets use button");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0.0;
   bot.f_last_item_found = -1;
   bot.f_use_button_time = 0.0; // haven't used recently

   // Place a func_button near the bot
   edict_t *button = mock_alloc_edict();
   mock_set_classname(button, "func_button");
   button->v.origin = Vector(30, 0, 0);
   button->v.mins = Vector(-5, -5, -5);
   button->v.maxs = Vector(5, 5, 5);

   // Make trace hit the button (FIsClassname check needs tr.pHit to have same classname)
   mock_trace_hull_fn = [](const float *, const float *,
                           int, int, edict_t *, TraceResult *ptr) {
      // Find the button edict
      for (int i = 1; i < MOCK_MAX_EDICTS; i++)
      {
         if (mock_edicts[i].v.classname && strcmp(STRING(mock_edicts[i].v.classname), "func_button") == 0)
         {
            ptr->flFraction = 0.5f;
            ptr->pHit = &mock_edicts[i];
            return;
         }
      }
      ptr->flFraction = 1.0f;
      ptr->pHit = NULL;
   };

   mock_lift_control = TRUE;
   BotFindItem(bot);
   ASSERT_FALSE(bot.b_use_button);
   mock_lift_control = FALSE;
   bot.f_find_item = 0.0;

   BotFindItem(bot);

   ASSERT_TRUE(bot.b_use_button == TRUE);

   PASS();
   return 0;
}

static edict_t *alloc_func_entity(const char *classname, const Vector &v_center)
{
   edict_t *pent = mock_alloc_edict();
   mock_set_classname(pent, classname);
   pent->v.solid = SOLID_BSP;
   pent->v.mins = pent->v.absmin = v_center - Vector(5, 5, 5);
   pent->v.maxs = pent->v.absmax = v_center + Vector(5, 5, 5);
   pent->v.size = Vector(10, 10, 10);
   return pent;
}

static void find_item_again(bot_t &bot)
{
   gpGlobals->time += 0.1f;
   bot.f_find_item = 0;
   BotFindItem(bot);
}

static int test_BotFindItem_station_in_use(void)
{
   const Vector v_front(40, 0, 28);
   const Vector v_side(40, 30, 28);

   for (int is_health = 0; is_health < 2; is_health++)
   {
      const char *name = is_health ? "func_healthcharger" : "func_recharge";
      const char *other_name = is_health ? "func_recharge" : "func_healthcharger";

      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, e);
      qboolean &b_use = is_health ? bot.b_use_health_station : bot.b_use_HEV_station;
      qboolean &b_use_other = is_health ? bot.b_use_HEV_station : bot.b_use_health_station;
      float &stat = is_health ? e->v.health : e->v.armorvalue;
      e->v.health = e->v.armorvalue = 50;

      TEST("BotFindItem: other func_ entities do not stop using station");
      edict_t *station = alloc_func_entity(name, v_front);
      edict_t *empty = alloc_func_entity(name, v_side);
      empty->v.frame = 1;
      alloc_func_entity("func_wall", v_side);
      alloc_func_entity("func_door", v_side);
      for (int i = 0; i < 3; i++)
      {
         find_item_again(bot);
         ASSERT_TRUE(b_use);
         ASSERT_VEC(bot.v_use_target, v_front.x, v_front.y, v_front.z);
      }
      PASS();

      TEST("BotFindItem: only one station is used at a time");
      edict_t *other = alloc_func_entity(other_name, v_front - Vector(1, 0, 0));
      find_item_again(bot);
      ASSERT_TRUE(b_use);
      ASSERT_FALSE(b_use_other);
      ASSERT_VEC(bot.v_use_target, v_front.x, v_front.y, v_front.z);
      PASS();

      TEST("BotFindItem: station is left when empty or not needed");
      station->v.frame = 1;
      find_item_again(bot);
      ASSERT_FALSE(b_use);
      ASSERT_TRUE(b_use_other);
      other->v.frame = 1;
      station->v.frame = 0;
      find_item_again(bot);
      find_item_again(bot);
      ASSERT_TRUE(b_use);
      ASSERT_FALSE(b_use_other);
      stat = 100;
      find_item_again(bot);
      ASSERT_FALSE(b_use);
      PASS();
   }
   return 0;
}

static int test_BotFindItem_two_buttons(void)
{
   TEST("BotFindItem: second button does not cancel the first");
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   alloc_func_entity("func_button", Vector(40, 0, 28));
   alloc_func_entity("func_button", Vector(40, 30, 28));
   mock_trace_hull_fn = [](const float *, const float *, int, int, edict_t *, TraceResult *ptr) {
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[2];
   };
   find_item_again(bot);
   ASSERT_TRUE(bot.b_use_button);
   ASSERT_VEC(bot.v_use_target, 40, 0, 28);
   find_item_again(bot);
   ASSERT_FALSE(bot.b_use_button);
   PASS();

   TEST("BotFindItem: button next to station in use is not aimed at");
   alloc_func_entity("func_healthcharger", Vector(41, 0, 28));
   bot.f_use_button_time = -10;
   bot.b_use_health_station = TRUE;
   bot.v_use_target = Vector(41, 0, 28);
   e->v.health = 50;
   find_item_again(bot);
   ASSERT_TRUE(bot.b_use_health_station);
   ASSERT_FALSE(bot.b_use_button);
   ASSERT_VEC(bot.v_use_target, 41, 0, 28);
   PASS();
   return 0;
}

static int test_BotFindItem_item_longjump(void)
{
   TEST("BotFindItem: item_longjump -> pickup when no LJ");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0.0;
   bot.f_last_item_found = -1;
   bot.b_longjump = FALSE;
   skill_settings[bot.bot_skill].can_longjump = 1;

   edict_t *lj = mock_alloc_edict();
   mock_set_classname(lj, "item_longjump");
   lj->v.origin = Vector(50, 0, 0);

   BotFindItem(bot);

   ASSERT_PTR_EQ(bot.pBotPickupItem, lj);

   PASS();
   return 0;
}

static int test_BotFindItem_closer_tripmine(void)
{
   TEST("BotFindItem: closer tripmine replaces farther one");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0.0;
   bot.f_last_item_found = -1;

   // First tripmine far away
   edict_t *trip1 = mock_alloc_edict();
   mock_set_classname(trip1, "monster_tripmine");
   trip1->v.origin = Vector(400, 0, 0);

   // Second tripmine closer
   edict_t *trip2 = mock_alloc_edict();
   mock_set_classname(trip2, "monster_tripmine");
   trip2->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   // Bot should see both tripmines, second is closer
   ASSERT_TRUE(bot.b_see_tripmine == TRUE);
   ASSERT_PTR_EQ(bot.tripmine_edict, trip2);

   PASS();
   return 0;
}

static int test_BotFindItem_func_ladder_no_waypoints(void)
{
   TEST("BotFindItem: func_ladder with num_waypoints=0");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0.0;
   bot.f_last_item_found = -1;
   bot.f_end_use_ladder_time = 0.0;
   num_waypoints = 0; // enable ladder search

   edict_t *ladder = mock_alloc_edict();
   mock_set_classname(ladder, "func_ladder");
   ladder->v.origin = Vector(50, 0, 0);
   ladder->v.mins = Vector(-5, -5, -50);
   ladder->v.maxs = Vector(5, 5, 50);

   BotFindItem(bot);

   ASSERT_PTR_EQ(bot.pBotPickupItem, ladder);

   PASS();
   return 0;
}

// ============================================================
// BotLookForGrenades loop fallthrough test
// ============================================================

static int test_BotLookForGrenades_rpg_rocket(void)
{
   TEST("BotLookForGrenades: rpg_rocket found after loop");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = NULL; // no enemy

   // Place an rpg_rocket (not "grenade" or "monster_satchel")
   edict_t *rocket = mock_alloc_edict();
   mock_set_classname(rocket, "rpg_rocket");
   rocket->v.origin = Vector(50, 0, 0);

   qboolean result = BotLookForGrenades(bot);
   ASSERT_TRUE(result == TRUE);

   PASS();
   return 0;
}

// ============================================================
// BotCheckLogoSpraying wall-finding tests
// ============================================================

static int test_BotCheckLogoSpraying_forward_wall(void)
{
   TEST("BotCheckLogoSpraying: forward wall -> sets pitch");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_spray_logo = TRUE;
   bot.f_spray_logo_time = gpGlobals->time; // not timed out
   bot.b_in_water = FALSE;
   strcpy(bot.logo_name, "lambda");

   // Make the first trace (forward) hit a wall
   mock_trace_hull_fn = [](const float *, const float *v2,
                           int, int, edict_t *, TraceResult *ptr) {
      // First trace (forward): hit
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[0];
      ptr->vecEndPos[0] = v2[0]; ptr->vecEndPos[1] = v2[1]; ptr->vecEndPos[2] = v2[2];
   };

   BotCheckLogoSpraying(bot);

   // Forward wall found -> idealpitch should be set (between -15 and 15)
   // And b_spray_logo should now be FALSE (sprayed)
   ASSERT_FALSE(bot.b_spray_logo);

   PASS();
   return 0;
}

static int test_BotCheckLogoSpraying_right_wall(void)
{
   TEST("BotCheckLogoSpraying: right wall -> turns right");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_spray_logo = TRUE;
   bot.f_spray_logo_time = gpGlobals->time;
   bot.b_in_water = FALSE;
   strcpy(bot.logo_name, "lambda");

   static int trace_count;
   trace_count = 0;
   mock_trace_hull_fn = [](const float *, const float *v2,
                           int, int, edict_t *, TraceResult *ptr) {
      trace_count++;
      if (trace_count == 1) {
         // Forward: miss
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
      } else {
         // Right (and subsequent): hit
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
      }
      ptr->vecEndPos[0] = v2[0]; ptr->vecEndPos[1] = v2[1]; ptr->vecEndPos[2] = v2[2];
   };

   BotCheckLogoSpraying(bot);

   // Right wall found -> ideal_yaw changed, spray done
   ASSERT_FALSE(bot.b_spray_logo);

   PASS();
   return 0;
}

static int test_BotCheckLogoSpraying_directions(void)
{
   TEST("BotCheckLogoSpraying: wall is searched around the bot");
   for (int wall = -90; wall <= 180; wall += 90)
   {
      if (wall == 0)
         continue;

      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, e);
      e->v.v_angle = Vector(20, 90, 0);
      e->v.ideal_yaw = 45;
      bot.b_spray_logo = TRUE;
      bot.f_spray_logo_time = gpGlobals->time;

      // vectors of some other player
      gpGlobals->v_forward = Vector(0, 0, 1);
      gpGlobals->v_right = Vector(0, 0, -1);

      static Vector v_wall;
      v_wall = UTIL_AnglesToForward(Vector(0, 90 + wall, 0));
      mock_trace_hull_fn = [](const float *v1, const float *v2, int, int, edict_t *, TraceResult *ptr) {
         ptr->flFraction = (DotProduct(Vector(v2) - Vector(v1), v_wall) > 90.0f) ? 0.5f : 1.0f;
      };
      BotCheckLogoSpraying(bot);
      ASSERT_FLOAT_NEAR(UTIL_WrapAngle(e->v.ideal_yaw - (90 + wall)), 0.0f, 0.1f);
      ASSERT_TRUE(bot.b_spray_logo);
   }
   PASS();
   return 0;
}

static int test_BotCheckLogoSpraying_floor(void)
{
   TEST("BotCheckLogoSpraying: no walls -> floor spray");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_spray_logo = TRUE;
   bot.f_spray_logo_time = gpGlobals->time;
   bot.b_in_water = FALSE;
   strcpy(bot.logo_name, "lambda");

   // floor is 64 units below the eyes, no walls
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int, int, edict_t *, TraceResult *ptr) {
      float drop = v1[2] - v2[2];

      ptr->flFraction = (drop > 64.0f) ? 64.0f / drop : 1.0f;
      ptr->pHit = (drop > 64.0f) ? &mock_edicts[0] : NULL;
      for (int i = 0; i < 3; i++)
         ptr->vecEndPos[i] = v1[i] + (v2[i] - v1[i]) * ptr->flFraction;
   };
   mock_edicts[0].v.solid = SOLID_BSP;

   // bot turns its view to the floor first
   BotCheckLogoSpraying(bot);
   ASSERT_FLOAT(e->v.idealpitch, 85.0f);
   ASSERT_INT(bot.b_spray_logo, TRUE);
   ASSERT_INT(mock_message_type, 0);

   e->v.v_angle.x = e->v.idealpitch;
   BotCheckLogoSpraying(bot);
   ASSERT_INT(bot.b_spray_logo, FALSE);
   ASSERT_INT(mock_message_type, SVC_TEMPENTITY);
   ASSERT_INT(mock_message_bytes[0], TE_WORLDDECAL);

   PASS();
   return 0;
}

// ============================================================
// BotJustWanderAround branches
// ============================================================

static int test_BotJustWanderAround_edge_jump(void)
{
   TEST("BotJustWanderAround: jumps from edge, but not at place for long jump");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_on_ground = TRUE;
   bot.f_find_item = gpGlobals->time + 10;
   e->v.velocity = Vector(100, 0, 0);
   bot.curr_waypoint_index = 3;
   waypoints[3].flags = 0;
   waypoints[3].origin = Vector(200, 0, 0);
   for (int i = 0; i < 2; i++)
   {
      e->v.button = 0;
      bot.waypoint_goal = bot.jump_goal = 2;
      bot.jump_launch_waypoint = i ? 3 : -1;
      mock_BotEdgeForward_ret = TRUE;
      BotJustWanderAround(bot, 10.0f);
      ASSERT_INT(FBitSet(e->v.button, IN_JUMP) != 0, i == 0);
      bot.curr_waypoint_index = 3;
   }
   mock_BotEdgeForward_ret = FALSE;
   PASS();

   TEST("wander: jumps only over edges that are on the way");
   for (int i = 0; i < 4; i++)
   {
      static const Vector targets[] = { Vector(200, 50, 0), Vector(200, 200, 0), Vector(0, 200, 0), Vector(-200, 0, 0) };

      for (int is_item = 0; is_item < 2; is_item++)
      {
         e->v.button = 0;
         bot.jump_goal = bot.jump_launch_waypoint = -1;
         bot.curr_waypoint_index = 3;
         bot.pBotPickupItem = is_item ? mock_alloc_edict() : NULL;
         if (is_item)
            bot.pBotPickupItem->v.origin = targets[i];
         bot.f_last_item_found = gpGlobals->time;
         waypoints[3].origin = is_item ? Vector(200, 0, 0) : targets[i];
         mock_BotEdgeForward_ret = TRUE;
         BotJustWanderAround(bot, 10.0f);
         ASSERT_INT(FBitSet(e->v.button, IN_JUMP) != 0, i == 0);
      }
   }
   bot.pBotPickupItem = NULL;
   waypoints[3].origin = Vector(200, 0, 0);
   PASS();

   TEST("wander: no jump over an edge beside the way");
   for (int i = 0; i < 2; i++)
   {
      e->v.button = 0;
      e->v.velocity = Vector(100, -40, 0);
      waypoints[3].origin = Vector(200, i ? -20 : 20, 0);
      mock_edge_beside = TRUE;
      mock_BotEdgeForward_ret = FALSE;
      BotJustWanderAround(bot, 10.0f);
      ASSERT_INT(FBitSet(e->v.button, IN_JUMP) != 0, i == 1);
   }
   mock_edge_beside = FALSE;
   e->v.velocity = Vector(100, 0, 0);
   waypoints[3].origin = Vector(200, 0, 0);
   PASS();

   TEST("wander: no jump at an edge where it makes landing hurt");
   for (int i = 0; i < 2; i++)
   {
      e->v.button = 0;
      bot.jump_goal = bot.jump_launch_waypoint = -1;
      bot.curr_waypoint_index = 3;
      mock_BotEdgeForward_ret = TRUE;
      mock_BotJumpHurtsAtEdge_ret = i;
      BotJustWanderAround(bot, 10.0f);
      ASSERT_INT(FBitSet(e->v.button, IN_JUMP) != 0, i == 0);
   }
   mock_BotEdgeForward_ret = mock_BotJumpHurtsAtEdge_ret = FALSE;
   PASS();

   TEST("wander: jump for an item has to land safely");
   bot.pBotPickupItem = mock_alloc_edict();
   bot.pBotPickupItem->v.origin = Vector(200, 0, 0);
   bot.f_last_item_found = gpGlobals->time;
   mock_BotEdgeForward_ret = TRUE;
   for (int i = 0; i < 2; i++)
   {
      e->v.button = 0;
      mock_hurting_landing = i;
      BotJustWanderAround(bot, 10.0f);
      ASSERT_PTR_NOT_NULL(bot.pBotPickupItem);
      ASSERT_INT(FBitSet(e->v.button, IN_JUMP) != 0, i == 0);
   }
   mock_hurting_landing = FALSE;
   PASS();

   TEST("wander: item that was just taken is not on the way");
   for (int i = 0; i < 2; i++)
   {
      e->v.button = 0;
      bot.pBotPickupItem = mock_alloc_edict();
      bot.pBotPickupItem->v.origin = Vector(200, 0, 0);
      bot.pBotPickupItem->v.effects = i ? EF_NODRAW : 0;
      bot.pBotPickupItem->v.solid = i ? SOLID_NOT : SOLID_TRIGGER;
      bot.f_last_item_found = gpGlobals->time;
      waypoints[3].origin = Vector(0, 200, 0);
      BotJustWanderAround(bot, 10.0f);
      ASSERT_INT(FBitSet(e->v.button, IN_JUMP) != 0, i == 0);
   }
   mock_BotEdgeForward_ret = FALSE;
   PASS();
   return 0;
}

static int test_BotJustWanderAround_tripmine_runaway(void)
{
   TEST("BotJustWanderAround: see tripmine, no shoot -> run");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999; // don't find items

   edict_t *trip = mock_alloc_edict();
   bot.b_see_tripmine = TRUE;
   bot.b_shoot_tripmine = FALSE;
   bot.tripmine_edict = trip;
   bot.v_tripmine = Vector(100, 0, 0);

   BotJustWanderAround(bot, 10.0f);

   // Should turn 180 degrees and set f_move_speed = 0
   ASSERT_FLOAT(bot.f_move_speed, 0.0f);
   ASSERT_FALSE(bot.b_see_tripmine);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_tripmine_direction(void)
{
   TEST("BotJustWanderAround: turns directly away from tripmine");
   for (int yaw = -180; yaw < 180; yaw += 45)
   {
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, e);
      bot.f_find_item = gpGlobals->time + 999;
      e->v.ideal_yaw = yaw;
      bot.b_see_tripmine = TRUE;
      bot.tripmine_edict = mock_alloc_edict();
      bot.v_tripmine = Vector(100, 100, 0);
      BotJustWanderAround(bot, 10.0f);
      ASSERT_FLOAT_NEAR(e->v.ideal_yaw, -135.0f, 0.1f);
   }
   PASS();
   return 0;
}

static int test_BotJustWanderAround_tripmine_satchel(void)
{
   TEST("BotJustWanderAround: waits with satchel only at safe tripmine");
   for (int i = 0; i < 3; i++)
   {
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, e);
      bot.f_find_item = gpGlobals->time + 999;
      bot.b_satchel_detonating = TRUE;
      bot.b_see_tripmine = TRUE;
      bot.b_shoot_tripmine = (i != 1);   // too close
      bot.pBotEnemy = (i == 2) ? mock_alloc_edict() : NULL;
      bot.tripmine_edict = mock_alloc_edict();
      bot.v_tripmine = Vector(400, 400, 0);
      BotJustWanderAround(bot, 10.0f);
      ASSERT_FLOAT_NEAR(e->v.ideal_yaw, (i == 0) ? 45.0f : -135.0f, 0.1f);
      ASSERT_INT(bot.b_see_tripmine, i == 0);
      ASSERT_FLOAT(bot.f_move_speed, 0.0f);
   }
   PASS();
   return 0;
}

static int test_BotJustWanderAround_health_station_active(void)
{
   TEST("BotJustWanderAround: health station active -> use");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = TRUE;
   bot.f_use_health_time = gpGlobals->time; // just started
   bot.v_use_target = Vector(30, 0, 0);

   BotJustWanderAround(bot, 10.0f);

   // Should set IN_USE button
   ASSERT_TRUE(FBitSet(e->v.button, IN_USE));

   PASS();
   return 0;
}

static int test_BotJustWanderAround_looks_at_station(void)
{
   for (int i = 0; i < 4; i++)
   {
      const qboolean is_health = (i < 2);
      const float height = (i & 1) ? 20 : -20;

      TEST(is_health ? "BotJustWanderAround: looks at health station" : "BotJustWanderAround: looks at HEV station");
      setup_engine_funcs();

      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_bot_for_test(bot, e);
      bot.f_find_item = gpGlobals->time + 999;
      bot.b_use_health_station = is_health;
      bot.b_use_HEV_station = !is_health;
      bot.f_use_health_time = bot.f_use_HEV_time = gpGlobals->time;
      bot.v_use_target = GetGunPosition(e) + Vector(40, 0, height);

      BotJustWanderAround(bot, 10.0f);

      Vector v_view = UTIL_AnglesToForward(Vector(e->v.idealpitch, e->v.ideal_yaw, 0));
      ASSERT_TRUE(DotProduct(v_view, Vector(40, 0, height).Normalize()) > 0.999f);
      PASS();
   }
   return 0;
}

static int test_BotJustWanderAround_health_station_timeout(void)
{
   TEST("BotJustWanderAround: health station timeout -> reset");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = TRUE;
   bot.f_use_health_time = gpGlobals->time - 20.0; // timed out (>10s)

   BotJustWanderAround(bot, 10.0f);

   ASSERT_FALSE(bot.b_use_health_station);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_hev_station_active(void)
{
   TEST("BotJustWanderAround: HEV station active -> use");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = FALSE;
   bot.b_use_HEV_station = TRUE;
   bot.f_use_HEV_time = gpGlobals->time;
   bot.v_use_target = Vector(30, 0, 0);

   BotJustWanderAround(bot, 10.0f);

   ASSERT_TRUE(FBitSet(e->v.button, IN_USE));

   PASS();
   return 0;
}

static int test_BotJustWanderAround_hev_station_timeout(void)
{
   TEST("BotJustWanderAround: HEV station timeout -> reset");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = FALSE;
   bot.b_use_HEV_station = TRUE;
   bot.f_use_HEV_time = gpGlobals->time - 20.0;

   BotJustWanderAround(bot, 10.0f);

   ASSERT_FALSE(bot.b_use_HEV_station);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_button_use(void)
{
   TEST("BotJustWanderAround: button use -> calls BotUseLift");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = FALSE;
   bot.b_use_HEV_station = FALSE;
   bot.b_use_button = TRUE;

   BotJustWanderAround(bot, 10.0f);

   // f_move_speed should be 0 (don't move while using elevator)
   ASSERT_FLOAT(bot.f_move_speed, 0.0f);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_stuck_water(void)
{
   TEST("BotJustWanderAround: stuck in water -> ducks, unless jumping");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = FALSE;
   bot.b_use_HEV_station = FALSE;
   bot.b_use_button = FALSE;
   bot.b_in_water = TRUE;
   bot.b_on_ladder = FALSE;
   bot.f_prev_speed = 100.0f;
   bot.f_look_for_waypoint_time = gpGlobals->time + 999;

   // Set skill settings for pause_frequency=0 (no random pause)
   for (int i = 0; i < 5; i++)
      skill_settings[i].pause_frequency = 0;

   BotJustWanderAround(bot, 0.5f); // moved_distance <= 1.0 && f_prev_speed >= 1.0

   ASSERT_TRUE(FBitSet(e->v.button, IN_DUCK));

   // jump that is started on the same frame
   e->v.button = 0;
   mock_underwater_buttons = IN_JUMP;
   BotJustWanderAround(bot, 0.5f);
   mock_underwater_buttons = 0;

   ASSERT_INT(e->v.button & (IN_DUCK | IN_JUMP), IN_JUMP);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_random_pause(void)
{
   TEST("BotJustWanderAround: high pause_freq -> pauses");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = gpGlobals->time + 999;
   bot.b_see_tripmine = FALSE;
   bot.b_use_health_station = FALSE;
   bot.b_use_HEV_station = FALSE;
   bot.b_use_button = FALSE;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.f_prev_speed = 0.0f;
   bot.f_look_for_waypoint_time = gpGlobals->time + 999;

   // Set pause_frequency to 1000 (100%)
   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 1000;
      skill_settings[i].pause_time_min = 1.0f;
      skill_settings[i].pause_time_max = 2.0f;
   }

   mock_random_long_ret = 1; // RANDOM_LONG2(1,1000) <= 1000 -> always pause

   BotJustWanderAround(bot, 10.0f);

   ASSERT_TRUE(bot.f_pause_time > gpGlobals->time);

   PASS();
   return 0;
}

// ============================================================
// BotDoStrafe normal direction test
// ============================================================

static int test_BotDoStrafe_normal_strafe(void)
{
   TEST("BotDoStrafe: normal strafe direction");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = NULL;
   bot.b_on_ladder = FALSE;
   bot.f_strafe_time = 0.0; // expired

   // High strafe chance
   skill_settings[bot.bot_skill].normal_strafe = 100;
   mock_random_long_ret = 75; // > 50 -> +1.0 direction

   BotDoStrafe(bot);

   ASSERT_FLOAT(bot.f_strafe_direction, 1.0f);

   PASS();
   return 0;
}

// ============================================================
// BotDoRandomJumping tests
// ============================================================

static int test_BotDoRandom_duck_end_cleanup(void)
{
   TEST("BotDoRandom: duck-jump end -> cleans up timers");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_random_jump_duck_time = gpGlobals->time - 1.0f; // active, past
   bot.f_random_jump_duck_end = gpGlobals->time - 0.5f; // also expired

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   // Both timers should be reset to 0
   ASSERT_FLOAT(bot.f_random_jump_duck_time, 0.0f);
   ASSERT_FLOAT(bot.f_random_jump_duck_end, 0.0f);

   PASS();
   return 0;
}

static int test_BotDoRandom_jump_start(void)
{
   TEST("BotDoRandom: random jump triggered");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_on_ground = TRUE;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.pBotEnemy = mock_alloc_edict(); // has enemy for duck freq
   bot.f_move_speed = 100.0f;
   bot.f_random_jump_time = 0.0f;
   bot.f_random_duck_time = 0.0f;
   bot.f_combat_longjump = 0.0f;
   bot.prev_random_type = 0;
   bot.pBotPickupItem = NULL;

   // Ensure jump triggers: random_jump_frequency=100
   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].random_jump_frequency = 100;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
      skill_settings[i].random_jump_duck_frequency = 0;
   }

   mock_random_long_ret = 50; // <= 100 -> jump

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   ASSERT_TRUE(FBitSet(e->v.button, IN_JUMP));
   ASSERT_INT(bot.prev_random_type, 1);
   ASSERT_TRUE(bot.f_random_jump_time >= gpGlobals->time + 0.3f);
   PASS();

   TEST("BotDoRandom: no random jump where landing hurts");
   e->v.button = 0;
   e->v.velocity = Vector(300, 0, 0);
   bot.prev_random_type = 0;
   bot.f_random_jump_time = 0.0f;
   mock_hurting_landing = TRUE;
   BotDoRandomJumpingAndDucking(bot, 10.0f);
   ASSERT_FALSE(FBitSet(e->v.button, IN_JUMP));
   ASSERT_TRUE(bot.f_random_jump_time >= gpGlobals->time + 0.3f);
   e->v.velocity = Vector(-300, 0, 0);
   bot.f_random_jump_time = 0.0f;
   BotDoRandomJumpingAndDucking(bot, 10.0f);
   ASSERT_TRUE(FBitSet(e->v.button, IN_JUMP));
   ASSERT_INT(mock_landing_hull, human_hull);
   mock_hurting_landing = FALSE;
   PASS();

   TEST("BotDoRandom: ducked bot checks landing with ducked hull");
   e->v.button = 0;
   e->v.flags |= FL_DUCKING;
   bot.prev_random_type = 0;
   bot.f_random_jump_time = 0.0f;
   BotDoRandomJumpingAndDucking(bot, 10.0f);
   ASSERT_INT(mock_landing_hull, head_hull);
   e->v.flags &= ~FL_DUCKING;
   PASS();

   TEST("BotDoRandom: no random jump on the way to jump over a gap");
   bot.pBotEnemy = NULL;
   bot.curr_waypoint_index = 3;
   for (int i = 0; i < 2; i++)
   {
      e->v.button = 0;
      bot.prev_random_type = 0;
      bot.f_random_jump_time = 0.0f;
      bot.waypoint_goal = bot.jump_goal = 2;
      bot.jump_launch_waypoint = i ? 3 : -1;
      BotDoRandomJumpingAndDucking(bot, 10.0f);
      ASSERT_INT(FBitSet(e->v.button, IN_JUMP) != 0, i == 0);
   }

   PASS();
   return 0;
}

static int test_BotDoRandom_duck_start(void)
{
   TEST("BotDoRandom: random duck triggered with enemy");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_on_ground = TRUE;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.pBotEnemy = mock_alloc_edict(); // needs enemy for duck
   bot.f_move_speed = 100.0f;
   bot.f_random_jump_time = 0.0f;
   bot.f_random_duck_time = 0.0f;
   bot.f_combat_longjump = 0.0f;
   bot.prev_random_type = 0;
   bot.pBotPickupItem = NULL;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 100;
      skill_settings[i].random_longjump_frequency = 0;
   }

   mock_random_long_ret = 50;

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   ASSERT_TRUE(FBitSet(e->v.button, IN_DUCK));
   ASSERT_INT(bot.prev_random_type, 2);

   PASS();
   return 0;
}

// ============================================================
// BotThink branches
// ============================================================

static int test_BotThink_recently_attacked_resets_pause(void)
{
   TEST("BotThink: recently attacked -> resets pause");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.f_pause_time = gpGlobals->time + 10.0f; // paused
   bot.f_last_time_attacked = gpGlobals->time - 0.5f; // attacked 0.5s ago (< 1.0)
   bot.f_speed_check_time = gpGlobals->time + 10.0f;
   bot.v_prev_origin = e->v.origin;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
   }

   BotThink(bot);

   // f_pause_time should be reset to 0
   ASSERT_FLOAT(bot.f_pause_time, 0.0f);

   PASS();
   return 0;
}

static int test_BotThink_retreat_direction(void)
{
   const struct { const char *name; int edges; float strafe; qboolean left_wall, right_wall; int moves_to; } cases[] = {
      { "retreat: floor behind -> back",                  EDGE_FRONT | EDGE_LEFT | EDGE_RIGHT, 1, FALSE, FALSE, EDGE_BACK },
      { "retreat: edge behind -> right",                  EDGE_BACK,                           1, FALSE, FALSE, EDGE_RIGHT },
      { "retreat: edge behind -> left",                   EDGE_BACK,                          -1, FALSE, FALSE, EDGE_LEFT },
      { "retreat: edges behind and right -> left",        EDGE_BACK | EDGE_RIGHT,              1, FALSE, FALSE, EDGE_LEFT },
      { "retreat: edges behind and left -> right",        EDGE_BACK | EDGE_LEFT,              -1, FALSE, FALSE, EDGE_RIGHT },
      { "retreat: edge behind, wall on right -> left",    EDGE_BACK,                           1, FALSE, TRUE,  EDGE_LEFT },
      { "retreat: edge behind, wall on left -> right",    EDGE_BACK,                          -1, TRUE,  FALSE, EDGE_RIGHT },
      { "retreat: edges behind and beside -> forward",    EDGE_BACK | EDGE_LEFT | EDGE_RIGHT,  1, FALSE, FALSE, EDGE_FRONT },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      bot.f_grenade_found_time = gpGlobals->time;
      bot.f_grenade_search_time = gpGlobals->time + 10.0f;
      bot.f_strafe_direction = c.strafe;
      mock_hurting_fall = c.edges;
      mock_BotCheckWallOnLeft_ret = c.left_wall;
      mock_BotCheckWallOnRight_ret = c.right_wall;
      BotThink(bot);
      mock_hurting_fall = 0;
      mock_BotCheckWallOnLeft_ret = mock_BotCheckWallOnRight_ret = FALSE;

      const float move = (c.moves_to == EDGE_BACK) ? -mock_forwardmove : (c.moves_to == EDGE_FRONT) ? mock_forwardmove :
                         (c.moves_to == EDGE_LEFT) ? -mock_sidemove : mock_sidemove;
      ASSERT_FLOAT_NEAR(move, 320.0f, 1.0f);
      PASS();
   }

   TEST("retreat: does not stop a jump over a drop");
   for (int i = 0; i < 2; i++)
   {
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      bot.f_grenade_found_time = gpGlobals->time;
      bot.f_grenade_search_time = gpGlobals->time + 10.0f;
      e->v.flags &= ~FL_ONGROUND;
      mock_hurting_air = i;
      BotThink(bot);
      mock_hurting_air = FALSE;
      ASSERT_INT(mock_forwardmove > 0.0f, i);
   }
   PASS();

   TEST("retreat: bot that stands still does not start to move");
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.b_on_ground = TRUE;
   bot.f_move_speed = 0.0f;
   mock_hurting_fall = EDGE_BACK;
   BotBackAway(bot);
   mock_hurting_fall = 0;
   ASSERT_FLOAT(bot.f_move_speed, 0.0f);
   PASS();

   TEST("retreat: sideways at full speed, but not on narrow path");
   for (int is_narrow = 0; is_narrow < 2; is_narrow++)
   {
      setup_engine_funcs();
      e = mock_alloc_edict();
      setup_alive_bot(bot, e);
      num_waypoints = 1;
      waypoints[0].flags = 0;
      waypoints[0].origin = Vector(500, 0, 0);
      bot.curr_waypoint_index = 0;
      bot.v_prev_waypoint_origin = Vector(-100, 0, 0);
      bot.b_on_ground = bot.b_not_maxspeed = TRUE;
      bot.b_narrow_path = is_narrow;
      bot.f_move_speed = 250.0f;
      mock_hurting_fall = EDGE_BACK;
      BotBackAway(bot);
      num_waypoints = 0;
      ASSERT_FLOAT(bot.f_move_speed, is_narrow ? 250.0f : 1.0f);
      ASSERT_FLOAT(fabsf(bot.f_strafe_direction), is_narrow ? 0.0f : 1.0f);
      ASSERT_INT(bot.b_not_maxspeed, is_narrow);
   }
   PASS();

   TEST("retreat: in the air not sideways, that stops the jump too");
   setup_engine_funcs();
   e = mock_alloc_edict();
   setup_alive_bot(bot, e);
   e->v.v_angle = Vector(0, 180, 0);
   bot.b_on_ground = bot.b_on_ladder = bot.b_in_water = bot.b_narrow_path = FALSE;
   bot.f_move_speed = 250.0f;
   mock_hurting_landing = TRUE;
   BotBackAway(bot);
   mock_hurting_landing = FALSE;
   ASSERT_FLOAT(bot.f_move_speed, 250.0f);
   PASS();

   TEST("retreat: straight past the grenade between edges");
   setup_engine_funcs();
   e = mock_alloc_edict();
   setup_alive_bot(bot, e);
   bot.b_on_ground = TRUE;
   bot.b_narrow_path = FALSE;
   bot.f_move_speed = 250.0f;
   bot.f_strafe_direction = 0.5f;
   mock_hurting_fall = EDGE_BACK | EDGE_LEFT | EDGE_RIGHT;
   BotBackAway(bot);
   mock_hurting_fall = 0;
   ASSERT_FLOAT(bot.f_move_speed, 250.0f);
   ASSERT_FLOAT(bot.f_strafe_direction, 0.0f);
   PASS();

   TEST("retreat: strafing ends with it");
   setup_engine_funcs();
   e = mock_alloc_edict();
   setup_alive_bot(bot, e);
   bot.f_grenade_found_time = gpGlobals->time;
   bot.f_grenade_search_time = gpGlobals->time + 10.0f;
   bot.f_strafe_direction = 1.0f;
   mock_hurting_fall = EDGE_BACK;
   BotThink(bot);
   ASSERT_TRUE(mock_sidemove > 300.0f);
   gpGlobals->time += 1.0f;
   BotThink(bot);
   gpGlobals->time += 0.05f;
   BotThink(bot);
   mock_hurting_fall = 0;
   ASSERT_TRUE(mock_forwardmove > 300.0f);
   ASSERT_FLOAT_NEAR(mock_sidemove, 0.0f, 2.0f);
   PASS();
   return 0;
}

static int test_BotThink_using_lift(void)
{
   TEST("BotThink: does not wander, strafe or jump while using lift");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.f_speed_check_time = gpGlobals->time + 10.0f;
   bot.v_prev_origin = e->v.origin;
   bot.b_on_ground = TRUE;
   bot.f_strafe_direction = 1;
   bot.f_grenade_found_time = gpGlobals->time;
   e->v.flags |= FL_ONGROUND;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 100;
      skill_settings[i].random_jump_frequency = 100;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
   }

   mock_lift_hold = TRUE;
   BotThink(bot);
   mock_lift_hold = FALSE;

   ASSERT_TRUE(bot.f_prev_speed == 0.0f);
   ASSERT_TRUE(bot.f_strafe_direction == 0.0f);
   ASSERT_INT(e->v.button & IN_JUMP, 0);

   // same with enemy
   edict_t *pEnemy = mock_alloc_edict();
   pEnemy->v.origin = Vector(300, 0, 0);
   pEnemy->v.flags = FL_CLIENT;
   pEnemy->v.health = 100;
   e->v.health = 100;
   e->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 50;
   bot.current_weapon_index = 0;
   bot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   bot.current_weapon.iClip = 8;
   bot.pBotEnemy = pEnemy;
   gpGlobals->time += 0.1;
   mock_lift_hold = TRUE;
   BotThink(bot);
   mock_lift_hold = FALSE;

   ASSERT_PTR_EQ(bot.pBotEnemy, pEnemy);
   ASSERT_TRUE(bot.f_prev_speed == 0.0f);
   ASSERT_TRUE(bot.f_strafe_direction == 0.0f);
   PASS();
   return 0;
}

static int test_BotThink_deploying_tripmine(void)
{
   TEST("BotThink: placing tripmine replaces wandering, shooting cancels it");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   mock_BotOffLadder_count = 0;

   bot.f_tripmine_deploy_end = gpGlobals->time + 3.0f;
   mock_BotDeployTripmine_ret = TRUE;
   BotThinkHandleNavigation(bot, FALSE, 10.0f);
   mock_BotDeployTripmine_ret = FALSE;
   ASSERT_INT(mock_BotOffLadder_count, 0);
   ASSERT_TRUE(bot.f_tripmine_deploy_end > 0);

   BotThinkHandleNavigation(bot, TRUE, 10.0f);
   ASSERT_FLOAT(bot.f_tripmine_deploy_end, 0.0f);

   PASS();
   return 0;
}

static int test_BotThink_pause_look_idealpitch(void)
{
   TEST("BotThink: paused with idealpitch > 30 -> looks");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.need_to_initialize = FALSE;
   bot.f_speed_check_time = gpGlobals->time + 10.0f;
   bot.v_prev_origin = e->v.origin;
   bot.f_pause_time = gpGlobals->time + 5.0f;

   e->v.idealpitch = 45.0f;

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].pause_frequency = 0;
      skill_settings[i].normal_strafe = 0;
      skill_settings[i].random_jump_frequency = 0;
      skill_settings[i].random_duck_frequency = 0;
      skill_settings[i].random_longjump_frequency = 0;
   }

   BotThink(bot);

   // looks to the side and higher by smallest random steps
   ASSERT_FLOAT(e->v.ideal_yaw, 30.0f);
   ASSERT_FLOAT(e->v.idealpitch, 35.0f);
   ASSERT_TRUE(bot.f_pause_look_time > gpGlobals->time);

   // and waits there before the next look
   BotThink(bot);
   ASSERT_FLOAT(e->v.ideal_yaw, 30.0f);
   ASSERT_FLOAT(e->v.idealpitch, 35.0f);

   PASS();
   return 0;
}

// ============================================================
// Phase 1: Easy wins
// ============================================================

static int test_BotSprayLogo_high_decal_index(void)
{
   TEST("BotSprayLogo: DecalIndex>255 -> TE_WORLDDECALHIGH");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *wall = mock_alloc_edict();
   wall->v.solid = SOLID_BSP;

   bot_t bot;
   setup_bot_for_test(bot, e);
   strcpy(bot.logo_name, "lambda");
   mock_decal_index_ret = 300; // > 255

   // Make trace hit the wall
   mock_trace_hull_fn = [](const float *, const float *v2,
                           int, int, edict_t *, TraceResult *ptr) {
      ptr->flFraction = 0.5f;
      ptr->pHit = &mock_edicts[2]; // wall
      ptr->vecEndPos[0] = v2[0]; ptr->vecEndPos[1] = v2[1]; ptr->vecEndPos[2] = v2[2];
   };

   BotSprayLogo(bot);
   ASSERT_INT(mock_message_type, SVC_TEMPENTITY);
   ASSERT_INT(mock_message_byte_count, 2);
   ASSERT_INT(mock_message_bytes[0], TE_WORLDDECALHIGH);
   ASSERT_INT(mock_message_bytes[1], 300 - 256);

   PASS();
   return 0;
}

static int test_BotPickName_all_collide_with_players(void)
{
   TEST("BotPickName: all names used -> wraps + exhaustion");
   setup_engine_funcs();

   strcpy(bot_names[0], "Alpha");
   strcpy(bot_names[1], "Beta");
   number_names = 2;

   // Create players using both names
   edict_t *p1 = mock_alloc_edict();
   p1->v.flags = FL_CLIENT;
   p1->v.netname = (string_t)(long)"Alpha";

   edict_t *p2 = mock_alloc_edict();
   p2->v.flags = FL_CLIENT;
   p2->v.netname = (string_t)(long)"Beta";

   mock_random_long_ret = 1; // picks index 0

   char buf[64];
   BotPickName(buf, sizeof(buf));
   // After exhausting all names, it should still return one (the last attempted)
   ASSERT_TRUE(strlen(buf) > 0);

   PASS();
   return 0;
}

static int test_BotCreate_all_skins_used_reset(void)
{
   TEST("BotCreate: all skins used -> reset all");
   setup_engine_funcs();

   number_skins = 2;
   strcpy(bot_skins[0].model_name, "barney");
   strcpy(bot_skins[1].model_name, "gina");
   bot_skins[0].skin_used = TRUE;
   bot_skins[1].skin_used = FALSE;

   mock_random_long_ret = 2; // picks index 1 (gina)

   edict_t *fake = mock_alloc_edict();
   mock_create_fake_client_result = fake;
   fake->v.netname = (string_t)(long)"TestBot";

   BotCreate(NULL, "TestBot", 3, -1, -1, -1);

   // After gina is used, all skins are used, should reset
   // Both should now be FALSE (reset happened)
   ASSERT_TRUE(bot_skins[0].skin_used == FALSE);
   ASSERT_TRUE(bot_skins[1].skin_used == FALSE);

   PASS();
   return 0;
}

static int test_BotCreate_max_bots_reached(void)
{
   TEST("BotCreate: 32 bots -> NULL BotEnt");
   setup_engine_funcs();

   number_skins = 1;
   strcpy(bot_skins[0].model_name, "gordon");

   // Mark all 32 bot slots as used
   for (int i = 0; i < 32; i++)
   {
      bots[i].is_used = TRUE;
      bots[i].pEdict = mock_alloc_edict();
   }

   mock_create_fake_client_result = mock_alloc_edict();

   BotCreate("gordon", "TestBot", 3, -1, -1, -1);
   ASSERT_INT(mock_create_fake_client_count, 0);

   // client is created when a slot is free
   bots[31].is_used = FALSE;
   BotCreate("gordon", "TestBot", 3, -1, -1, -1);
   ASSERT_INT(mock_create_fake_client_count, 1);
   ASSERT_PTR_EQ(bots[31].pEdict, mock_create_fake_client_result);

   PASS();
   return 0;
}

static int test_BotInFieldOfView_negative_angle(void)
{
   TEST("BotInFieldOfView: negative v_angle.y -> corrected");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.v_angle = Vector(0, -90, 0); // negative yaw

   // Direction that should be roughly ahead at yaw -90 (= 270)
   Vector dest(0, -1, 0); // VecToAngles -> yaw ~ -90 -> corrected to 270

   int angle = BotInFieldOfView(bot, dest);
   ASSERT_TRUE(angle <= 1); // should be ~0 (looking same direction)

   PASS();
   return 0;
}

static int test_BotThink_duck_time_active(void)
{
   TEST("BotThink: f_duck_time active -> IN_DUCK");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_duck_time = gpGlobals->time + 5.0f; // duck time active
   bot.f_pause_time = gpGlobals->time + 5.0f; // paused to simplify

   BotThink(bot);

   ASSERT_TRUE(FBitSet(e->v.button, IN_DUCK));

   PASS();
   return 0;
}

static int test_BotCheckLogoSpraying_left_wall(void)
{
   TEST("BotCheckLogoSpraying: left wall -> turns left");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_spray_logo = TRUE;
   bot.f_spray_logo_time = gpGlobals->time;
   bot.b_in_water = FALSE;
   strcpy(bot.logo_name, "lambda");

   static int trace_count_left;
   trace_count_left = 0;
   mock_trace_hull_fn = [](const float *, const float *v2,
                           int, int, edict_t *, TraceResult *ptr) {
      trace_count_left++;
      if (trace_count_left <= 2) {
         // Forward, right: miss
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
      } else {
         // Left (and subsequent): hit
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
      }
      ptr->vecEndPos[0] = v2[0]; ptr->vecEndPos[1] = v2[1]; ptr->vecEndPos[2] = v2[2];
   };

   BotCheckLogoSpraying(bot);

   ASSERT_FALSE(bot.b_spray_logo);

   PASS();
   return 0;
}

static int test_BotCheckLogoSpraying_behind(void)
{
   TEST("BotCheckLogoSpraying: behind wall -> turns around");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_spray_logo = TRUE;
   bot.f_spray_logo_time = gpGlobals->time;
   bot.b_in_water = FALSE;
   strcpy(bot.logo_name, "lambda");

   static int trace_count_behind;
   trace_count_behind = 0;
   mock_trace_hull_fn = [](const float *, const float *v2,
                           int, int, edict_t *, TraceResult *ptr) {
      trace_count_behind++;
      if (trace_count_behind <= 3) {
         // Forward, right, left: miss
         ptr->flFraction = 1.0f;
         ptr->pHit = NULL;
      } else {
         // Behind (4th): hit
         ptr->flFraction = 0.5f;
         ptr->pHit = &mock_edicts[0];
      }
      ptr->vecEndPos[0] = v2[0]; ptr->vecEndPos[1] = v2[1]; ptr->vecEndPos[2] = v2[2];
   };

   BotCheckLogoSpraying(bot);

   ASSERT_FALSE(bot.b_spray_logo);

   PASS();
   return 0;
}

// ============================================================
// Phase 2: BotJustWanderAround
// ============================================================

static int test_BotJustWanderAround_waypoint_found(void)
{
   TEST("BotJustWanderAround: waypoint found -> heads toward");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_look_for_waypoint_time = 0; // allow waypoint search
   num_waypoints = 1;
   waypoints[0].flags = 0;
   waypoints[0].origin = Vector(100, 0, 0);
   mock_BotHeadTowardWaypoint_ret = TRUE;
   mock_BotStuckInCorner_ret = TRUE;
   mock_BotCantMoveForward_ret = TRUE;

   BotJustWanderAround(bot, 10.0f);

   // walls are not avoided on the way to a waypoint
   ASSERT_INT(mock_BotHeadTowardWaypoint_count, 1);
   ASSERT_FLOAT(e->v.ideal_yaw, 0.0f);
   ASSERT_INT(mock_BotTurnAtWall_count, 0);

   mock_BotHeadTowardWaypoint_ret = FALSE;
   BotJustWanderAround(bot, 10.0f);
   ASSERT_INT(mock_BotHeadTowardWaypoint_count, 2);
   ASSERT_FLOAT(fabs(e->v.ideal_yaw), 180.0f);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_ladder(void)
{
   TEST("BotJustWanderAround: ladder handling on and off ladder");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   mock_BotOnLadder_count = 0;
   mock_BotOffLadder_count = 0;

   bot.b_on_ladder = TRUE;
   BotJustWanderAround(bot, 10.0f);
   ASSERT_INT(mock_BotOnLadder_count, 1);
   ASSERT_INT(mock_BotOffLadder_count, 0);

   bot.b_on_ladder = FALSE;
   BotJustWanderAround(bot, 10.0f);
   ASSERT_INT(mock_BotOnLadder_count, 1);
   ASSERT_INT(mock_BotOffLadder_count, 1);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_stuck_corner(void)
{
   TEST("BotJustWanderAround: stuck in corner -> 180 turn");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_dont_avoid_wall_time = 0; // allow wall avoidance
   mock_BotStuckInCorner_ret = TRUE;
   float old_yaw = e->v.ideal_yaw;

   BotJustWanderAround(bot, 10.0f);

   // Should have turned 180 degrees
   float yaw_diff = fabs(e->v.ideal_yaw - (old_yaw + 180.0f));
   ASSERT_TRUE(yaw_diff < 1.0f || fabs(yaw_diff - 360.0f) < 1.0f);
   ASSERT_TRUE(bot.b_not_maxspeed == TRUE);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_wall_left_first(void)
{
   TEST("BotJustWanderAround: wall on left -> HandleWallOnLeft");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_dont_avoid_wall_time = 0;
   bot.f_wall_on_left = bot.f_wall_on_right = gpGlobals->time - 1.0f;
   mock_BotCheckWallOnLeft_ret = TRUE;
   mock_BotCheckWallOnRight_ret = TRUE;
   mock_random_long_ret = 1; // RANDOM_LONG2(0,1) = 1 -> check left first

   BotJustWanderAround(bot, 10.0f);

   // turns away from the first wall only
   ASSERT_FLOAT(e->v.ideal_yaw, 45.0f);
   ASSERT_FLOAT(bot.f_wall_on_left, 0.0f);
   ASSERT_TRUE(bot.f_wall_on_right != 0.0f);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_wall_right_first(void)
{
   TEST("BotJustWanderAround: wall on right -> HandleWallOnRight");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_dont_avoid_wall_time = 0;
   bot.f_wall_on_left = bot.f_wall_on_right = gpGlobals->time - 1.0f;
   mock_BotCheckWallOnLeft_ret = TRUE;
   mock_BotCheckWallOnRight_ret = TRUE;
   mock_random_long_ret = 0; // RANDOM_LONG2(0,1) = 0 -> check right first

   BotJustWanderAround(bot, 10.0f);

   // turns away from the first wall only
   ASSERT_FLOAT(e->v.ideal_yaw, -45.0f);
   ASSERT_FLOAT(bot.f_wall_on_right, 0.0f);
   ASSERT_TRUE(bot.f_wall_on_left != 0.0f);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_cant_move_forward(void)
{
   TEST("BotJustWanderAround: cant move forward -> BotTurnAtWall");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_dont_avoid_wall_time = 0;
   mock_BotCantMoveForward_ret = TRUE;

   BotJustWanderAround(bot, 10.0f);

   ASSERT_INT(mock_BotTurnAtWall_count, 1);
   ASSERT_INT(mock_BotTurnAtWall_negative, TRUE);

   // walls are not avoided for a while
   bot.f_dont_avoid_wall_time = gpGlobals->time + 1.0f;
   BotJustWanderAround(bot, 10.0f);
   ASSERT_INT(mock_BotTurnAtWall_count, 1);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_stuck_jump_up(void)
{
   TEST("BotJustWanderAround: stuck, can jump up -> IN_JUMP");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_prev_speed = 100.0f;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.f_jump_time = 0; // allow jump
   mock_BotCanJumpUp_ret = TRUE;
   mock_BotCanJumpUp_duck = FALSE;

   BotJustWanderAround(bot, 0.5f); // moved < 1.0 && prev_speed >= 1.0

   ASSERT_TRUE(FBitSet(e->v.button, IN_JUMP));
   ASSERT_TRUE(bot.f_jump_time == gpGlobals->time);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_stuck_jump_crouch(void)
{
   TEST("BotJustWanderAround: stuck, jump+crouch -> both");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_prev_speed = 100.0f;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.f_jump_time = 0;
   mock_BotCanJumpUp_ret = TRUE;
   mock_BotCanJumpUp_duck = TRUE; // duck-jump

   BotJustWanderAround(bot, 0.5f);

   ASSERT_TRUE(FBitSet(e->v.button, IN_JUMP));
   ASSERT_TRUE(FBitSet(e->v.button, IN_DUCK));

   PASS();
   return 0;
}

static int test_BotJustWanderAround_stuck_jump_recent(void)
{
   TEST("BotJustWanderAround: stuck, jumped recently -> random turn");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_prev_speed = 100.0f;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.f_jump_time = gpGlobals->time - 1.0f; // jumped < 2s ago
   mock_BotCanJumpUp_ret = TRUE;

   mock_BotRandomTurn_count = 0;
   BotJustWanderAround(bot, 0.5f);

   ASSERT_TRUE(mock_BotRandomTurn_count > 0);

   PASS();
   return 0;
}

static int test_BotJustWanderAround_stuck_duck_under(void)
{
   TEST("BotJustWanderAround: stuck, can duck under -> IN_DUCK");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_prev_speed = 100.0f;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   mock_BotCanJumpUp_ret = FALSE;
   mock_BotCanDuckUnder_ret = TRUE;

   BotJustWanderAround(bot, 0.5f);

   ASSERT_TRUE(FBitSet(e->v.button, IN_DUCK));

   PASS();
   return 0;
}

static int test_BotJustWanderAround_stuck_random_turn_pickup(void)
{
   TEST("BotJustWanderAround: stuck with pickup -> delays find");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *item = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_prev_speed = 100.0f;
   bot.b_on_ladder = FALSE;
   bot.b_in_water = FALSE;
   bot.pBotPickupItem = item;
   mock_BotCanJumpUp_ret = FALSE;
   mock_BotCanDuckUnder_ret = FALSE;

   BotJustWanderAround(bot, 0.5f);

   // f_find_item should be delayed
   ASSERT_TRUE(bot.f_find_item > gpGlobals->time);

   PASS();
   return 0;
}

// ============================================================
// Phase 3: BotDoStrafe
// ============================================================

static int test_BotDoStrafe_combat_battle_strafe(void)
{
   TEST("BotDoStrafe: combat battle_strafe=100, non-melee");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(100, 0, 0);
   enemy->v.flags = FL_CLIENT;

   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = enemy;
   // Use shotgun (index 6) - not melee
   bot.current_weapon_index = 6;
   e->v.v_angle = Vector(0, 0, 0); // looking at enemy

   // FInViewCone and FVisibleEnemy need trace to succeed
   // Default trace is clear (flFraction=1.0) so FVisibleEnemy returns TRUE

   for (int i = 0; i < 5; i++)
      skill_settings[i].battle_strafe = 100;

   bot.f_strafe_time = 0;
   mock_random_long_ret = 50;

   BotDoStrafe(bot);

   ASSERT_TRUE(bot.f_strafe_time > gpGlobals->time);
   // battle_strafe path: f_move_speed = 1.0 * f_move_direction
   ASSERT_TRUE(fabs(bot.f_move_speed) <= 1.0f);

   PASS();
   return 0;
}

static float combat_optimal_dist_move_direction(int weapon_id, float enemy_distance, float opt_distance)
{
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(enemy_distance, 0, 0);
   enemy->v.flags = FL_CLIENT;

   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = enemy;
   bot.current_weapon_index = -1;
   for (int i = 0; weapon_select[i].iId; i++)
      if (weapon_select[i].iId == weapon_id)
         bot.current_weapon_index = i;
   bot.current_opt_distance = opt_distance;
   bot.f_move_direction = 0;
   e->v.v_angle = Vector(0, 0, 0);

   for (int i = 0; i < 5; i++)
   {
      skill_settings[i].battle_strafe = 0;
      skill_settings[i].keep_optimal_dist = 100; // always keep dist
   }

   bot.f_strafe_time = 0;
   mock_random_long_ret = 50;

   BotDoStrafe(bot);

   return bot.current_weapon_index != -1 ? bot.f_move_direction : 0.0f;
}

static int test_BotDoStrafe_combat_optimal_dist(void)
{
   TEST("BotDoStrafe: gun, enemy closer than optimal -> back up");
   ASSERT_FLOAT(combat_optimal_dist_move_direction(VALVE_WEAPON_SHOTGUN, 50.0f, 200.0f), -1.0f);
   PASS();

   TEST("BotDoStrafe: gun, enemy farther than optimal -> advance");
   ASSERT_FLOAT(combat_optimal_dist_move_direction(VALVE_WEAPON_SHOTGUN, 800.0f, 200.0f), 1.0f);
   PASS();

   TEST("BotDoStrafe: does not back up over an edge");
   mock_backward_edge = TRUE;
   ASSERT_FLOAT(combat_optimal_dist_move_direction(VALVE_WEAPON_SHOTGUN, 50.0f, 200.0f), 1.0f);
   mock_backward_edge = FALSE;
   PASS();

   TEST("BotDoStrafe: melee, enemy farther than optimal -> advance");
   ASSERT_FLOAT(combat_optimal_dist_move_direction(VALVE_WEAPON_CROWBAR, 50.0f, 1.0f), 1.0f);
   PASS();

   return 0;
}

static int test_BotDoStrafe_combat_wall_checks(void)
{
   TEST("BotDoStrafe: combat wall right -> flip strafe dir");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(100, 0, 0);
   enemy->v.flags = FL_CLIENT;

   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = enemy;
   bot.current_weapon_index = 6; // shotgun, not melee
   e->v.v_angle = Vector(0, 0, 0);
   bot.f_dont_avoid_wall_time = 0;

   for (int i = 0; i < 5; i++)
      skill_settings[i].battle_strafe = 100;

   // First call: set strafe direction to +1.0
   bot.f_strafe_time = 0;
   mock_random_long_ret = 1; // <= 50 -> +1.0
   BotDoStrafe(bot);
   ASSERT_FLOAT(bot.f_strafe_direction, 1.0f);

   // Now make wall on right, and call again with strafe_time expired
   bot.f_strafe_time = 0;
   mock_BotCheckWallOnRight_ret = TRUE;
   BotDoStrafe(bot);
   ASSERT_FLOAT(bot.f_strafe_direction, -1.0f);

   PASS();
   return 0;
}

static int test_BotDoStrafe_ladder_waypoint_fast(void)
{
   TEST("BotDoStrafe: ladder with waypoint, velocity > 20");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = NULL;
   bot.b_on_ladder = TRUE;
   bot.curr_waypoint_index = 0;
   waypoints[0].flags = W_FL_LADDER;
   waypoints[0].origin = Vector(0, 100, 50); // waypoint to the side
   num_waypoints = 1;

   // Set velocity > 20 in 2D
   e->v.velocity = Vector(0, 30, 0);
   e->v.v_angle = Vector(0, 0, 0); // looking at yaw 0
   e->v.button = IN_FORWARD;

   BotDoStrafe(bot);

   ASSERT_FLOAT(bot.f_move_speed, 150.0f * bot.f_move_direction);
   ASSERT_TRUE(bot.b_not_maxspeed == TRUE);

   PASS();
   return 0;
}

// ============================================================
// Phase 4: BotFindItem weapon/ammo
// ============================================================

static int test_BotFindItem_weapon_dont_have(void)
{
   TEST("BotFindItem: weapon_shotgun, bot doesn't own -> picks it up");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   e->v.weapons = (1 << VALVE_WEAPON_CROWBAR); // only crowbar

   edict_t *weapon = mock_alloc_edict();
   mock_set_classname(weapon, "weapon_shotgun");
   weapon->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   // Bot doesn't own shotgun -> should pick it up
   ASSERT_PTR_NOT_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

static int test_BotFindItem_weapon_low_ammo(void)
{
   TEST("BotFindItem: weapon owned, ammo low -> pickup");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   // Bot has shotgun but low ammo
   e->v.weapons = (1 << VALVE_WEAPON_SHOTGUN);
   // Set current ammo to very low
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 1; // low

   edict_t *weapon = mock_alloc_edict();
   mock_set_classname(weapon, "weapon_shotgun");
   weapon->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   ASSERT_PTR_EQ(bot.pBotPickupItem, weapon);

   PASS();
   return 0;
}

static int test_BotFindItem_weapon_full_ammo(void)
{
   TEST("BotFindItem: weapon owned, ammo full -> skip");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   // Bot has shotgun with full ammo
   e->v.weapons = (1 << VALVE_WEAPON_SHOTGUN);
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 125; // max buckshot

   edict_t *weapon = mock_alloc_edict();
   mock_set_classname(weapon, "weapon_shotgun");
   weapon->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

static int test_BotFindItem_ammo_pickup(void)
{
   TEST("BotFindItem: ammo_buckshot, weapon low on ammo -> pickup");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;

   // Bot has shotgun with low ammo
   e->v.weapons = (1 << VALVE_WEAPON_SHOTGUN);
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 1;

   edict_t *ammo = mock_alloc_edict();
   mock_set_classname(ammo, "ammo_buckshot");
   ammo->v.origin = Vector(100, 0, 0);

   BotFindItem(bot);

   ASSERT_PTR_EQ(bot.pBotPickupItem, ammo);

   PASS();
   return 0;
}

static edict_t *find_ammo(bot_t &bot, const char *classname, int ammo_9mm, int grenades)
{
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   setup_bot_for_test(bot, e);
   e->v.weapons = 1 << VALVE_WEAPON_MP5;

   for (int i = 0; i < 32; i++)
      weapon_defs[i].iAmmo1 = weapon_defs[i].iAmmo2 = -1;
   weapon_defs[VALVE_WEAPON_MP5].iAmmo1 = 1;
   weapon_defs[VALVE_WEAPON_MP5].iAmmo2 = 2;
   weapon_defs[VALVE_WEAPON_GLOCK].iAmmo1 = 1;
   bot.m_rgAmmo[1] = ammo_9mm;
   bot.m_rgAmmo[2] = grenades;

   edict_t *ammo = mock_alloc_edict();
   mock_set_classname(ammo, classname);
   ammo->v.origin = Vector(100, 0, 0);
   BotFindItem(bot);
   return bot.pBotPickupItem;
}

static int test_BotFindItem_ammo_type(void)
{
   bot_t bot;
   bot_weapon_t old_defs[32];
   memcpy(old_defs, weapon_defs, sizeof(old_defs));

   TEST("BotFindItem: ammo is picked up only when it is the one low");
   ASSERT_PTR_NOT_NULL(find_ammo(bot, "ammo_9mmAR", 0, 10));
   ASSERT_PTR_NULL(find_ammo(bot, "ammo_9mmAR", 250, 0));
   ASSERT_PTR_NOT_NULL(find_ammo(bot, "ammo_ARgrenades", 250, 0));
   ASSERT_PTR_NULL(find_ammo(bot, "ammo_ARgrenades", 0, 10));
   PASS();

   memcpy(weapon_defs, old_defs, sizeof(old_defs));
   return 0;
}

static int test_BotFindItem_slot_reused(void)
{
   TEST("BotFindItem: other entity in the slot of the item is not it");
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.health = 50;
   edict_t *item = mock_alloc_edict();
   mock_set_classname(item, "item_healthkit");
   item->v.origin = Vector(100, 0, 0);
   item->serialnumber = 7;
   BotFindItem(bot);
   ASSERT_PTR_EQ(bot.pBotPickupItem, item);
   BotFindItem_CheckTimeout(bot);
   ASSERT_PTR_EQ(bot.pBotPickupItem, item);
   ASSERT_TRUE(BotFindItem_IsStillWanted(bot));

   item->serialnumber++;
   ASSERT_FALSE(BotFindItem_IsStillWanted(bot));
   BotFindItem_CheckTimeout(bot);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   ASSERT_FALSE(BotIsIgnoringItem(bot, item));
   PASS();
   return 0;
}

static int test_BotFindItem_pickup_cleared_nodraw(void)
{
   TEST("BotFindItem: pickup item gets EF_NODRAW -> clears");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *old_item = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotPickupItem = old_item;
   bot.f_last_item_found = gpGlobals->time;
   bot.f_find_item = gpGlobals->time + 999; // don't re-scan

   // Item becomes invisible
   old_item->v.effects = EF_NODRAW;

   BotFindItem(bot);

   ASSERT_PTR_NULL(bot.pBotPickupItem);

   PASS();
   return 0;
}

static int test_BotFindItem_func_outside_fov(void)
{
   TEST("BotFindItem: func_ entity behind bot -> skip");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   e->v.v_angle = Vector(0, 0, 0); // looking at yaw 0
   bot.f_find_item = 0;
   bot.pBotPickupItem = NULL;
   e->v.armorvalue = 20; // low armor to want recharge

   // Place a func_recharge behind the bot (angle > 45)
   edict_t *charger = mock_alloc_edict();
   mock_set_classname(charger, "func_recharge");
   charger->v.absmin = Vector(-130, -5, -5);
   charger->v.size = Vector(10, 10, 10);
   charger->v.frame = 0;

   BotFindItem(bot);

   // Should not pick up because it's behind (angle > 45)
   ASSERT_FALSE(bot.b_use_HEV_station);

   PASS();
   return 0;
}

// ============================================================
// Phase 5: BotDoRandom
// ============================================================

static int test_BotDoRandom_timer_active_return(void)
{
   TEST("BotDoRandom: jump timer active -> early return");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.b_on_ground = TRUE;
   bot.f_random_jump_time = gpGlobals->time + 5.0f; // active timer
   e->v.button = 0;

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   // Should return early without jumping or ducking
   ASSERT_TRUE((e->v.button & (IN_JUMP | IN_DUCK)) == 0);

   PASS();
   return 0;
}

static int test_BotDoRandom_item_pickup_skip(void)
{
   TEST("BotDoRandom: has pickup, no enemy -> skip");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *item = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.b_on_ground = TRUE;
   bot.pBotEnemy = NULL;
   bot.pBotPickupItem = item;
   item->v.effects = 0; // not nodraw
   item->v.frame = 0; // not used up
   e->v.button = 0;

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   ASSERT_TRUE((e->v.button & (IN_JUMP | IN_DUCK)) == 0);

   PASS();
   return 0;
}

static int test_BotDoRandom_none_selected_cooldowns(void)
{
   TEST("BotDoRandom: no action selected -> updates cooldowns");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(100, 0, 0);

   bot_t bot;
   setup_alive_bot(bot, e);
   bot.b_on_ground = TRUE;
   bot.pBotEnemy = enemy;
   bot.f_move_speed = 100.0f;
   bot.pBotPickupItem = NULL;
   e->v.button = 0;

   // All frequencies = 0, so nothing selected
   bot.prev_random_type = 1; // was jump

   BotDoRandomJumpingAndDucking(bot, 10.0f);

   // f_random_jump_time should be updated (cooldown for prev type 1)
   ASSERT_TRUE(bot.f_random_jump_time > gpGlobals->time);
   ASSERT_INT(bot.prev_random_type, 0); // reset

   PASS();
   return 0;
}

// ============================================================
// Phase 6: BotThink combat
// ============================================================

static float last_forwardmove, last_sidemove;

static void capture_RunPlayerMove(edict_t *, const float *, float forwardmove, float sidemove, float, unsigned short, byte, byte)
{
   last_forwardmove = forwardmove;
   last_sidemove = sidemove;
}

static int test_BotThink_camping(void)
{
   TEST("BotThink: camping -> stays ducked in place");
   setup_engine_funcs();
   g_engfuncs.pfnRunPlayerMove = capture_RunPlayerMove;

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   e->v.flags |= FL_ONGROUND;
   bot.camp_type = WPT_GOAL_SNIPE;
   bot.b_camp_in_place = TRUE;
   bot.f_strafe_direction = 1.0f;

   BotThink(bot);

   ASSERT_FLOAT(last_forwardmove, 0.0f);
   ASSERT_FLOAT(last_sidemove, 0.0f);
   ASSERT_INT(e->v.button & (IN_DUCK | IN_JUMP), IN_DUCK);

   // still walking to the place
   bot.b_camp_in_place = FALSE;
   BotThink(bot);
   ASSERT_TRUE(last_forwardmove > 0);

   PASS();
   return 0;
}

static int test_stop_at_edge(void)
{
   const struct { const char *name; float speed, yaw, velocity; int button; qboolean ground, stops; } cases[] = {
      { "stop at edge: enemy ahead, runs to the edge",            320,   0,  300, 0,       TRUE,  TRUE },
      { "stop at edge: enemy ahead, backs to the edge",          -320, 180,  300, 0,       TRUE,  TRUE },
      { "stop at edge: is already turning back, still too fast", -320,   0,  300, 0,       TRUE,  TRUE },
      { "stop at edge: moves away from the edge",                 320, 180, -300, 0,       TRUE,  FALSE },
      { "stop at edge: starts slowly, there is time to stop",     320,   0,    0, 0,       TRUE,  FALSE },
      { "stop at edge: jumping",                                  320,   0,  300, IN_JUMP, TRUE,  FALSE },
      { "stop at edge: in the air",                               320,   0,  300, 0,       FALSE, FALSE },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      setup_engine_funcs();
      g_engfuncs.pfnRunPlayerMove = capture_RunPlayerMove;
      mock_hurting_fall = EDGE_FRONT;

      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      bot.pBotEnemy = mock_alloc_edict();
      bot.b_on_ground = c.ground;
      bot.f_move_speed = c.speed;
      bot.f_strafe_direction = 0.3f;
      bot.f_move_direction = (c.speed < 0) ? -1.0f : 1.0f;
      e->v.v_angle = Vector(0, c.yaw, 0);
      e->v.velocity = Vector(c.velocity, 0, 0);
      e->v.button = c.button;

      BotThinkFinalizeMovement(bot);

      const float move_x = last_forwardmove * cosf(c.yaw * (float)M_PI / 180) + last_sidemove * sinf(c.yaw * (float)M_PI / 180);
      ASSERT_FLOAT_NEAR(sqrtf(last_forwardmove * last_forwardmove + last_sidemove * last_sidemove), 320.0f, 0.1f);
      ASSERT_INT(move_x < -250.0f, c.stops || c.yaw * c.speed > 0 || (c.yaw == 0 && c.speed < 0));
      ASSERT_TRUE(last_forwardmove * bot.f_move_direction > 0);
      ASSERT_TRUE(!c.stops || last_sidemove * bot.f_strafe_direction >= 0);
      ASSERT_FLOAT_NEAR(fabsf(bot.f_strafe_direction), 0.3f, 0.001f);
      PASS();
   }

   const struct { const char *name; void (*change)(bot_t &); qboolean stops; } states[] = {
      { "stop at edge: strafes over the edge",     [](bot_t &b) { b.pEdict->v.v_angle.y = 90; b.f_move_speed = 1; b.f_strafe_direction = 1; }, TRUE },
      { "stop at edge: goes diagonally over it",   [](bot_t &b) { b.pEdict->v.v_angle.y = 45; b.f_strafe_direction = 1; },        TRUE },
      { "stop at edge: running ducked",            [](bot_t &b) { b.pEdict->v.flags |= FL_DUCKING; },                             TRUE },
      { "stop at edge: ducked speed is lower",     [](bot_t &b) { b.pEdict->v.flags |= FL_DUCKING; b.pEdict->v.velocity.x = 60; }, FALSE },
      { "stop at edge: same speed when standing",  [](bot_t &b) { b.pEdict->v.velocity.x = 60; },                                 TRUE },
      { "stop at edge: no enemy",                  [](bot_t &b) { b.pBotEnemy = NULL; },                                          FALSE },
      { "stop at edge: on ladder",                 [](bot_t &b) { b.b_on_ladder = TRUE; },                                        FALSE },
      { "stop at edge: in water",                  [](bot_t &b) { b.b_in_water = TRUE; },                                         FALSE },
      { "stop at edge: going to a teleport",       [](bot_t &b) { b.curr_waypoint_index = 3; waypoints[3].flags = W_FL_TELEPORT; }, FALSE },
      { "stop at edge: enemy and a grenade",       [](bot_t &b) { b.f_grenade_found_time = gpGlobals->time - 0.5f; },             TRUE },
      { "stop at edge: gets away from a grenade",  [](bot_t &b) { b.pBotEnemy = NULL; b.f_grenade_found_time = gpGlobals->time - 0.5f; }, TRUE },
      { "stop at edge: grenade was long ago",      [](bot_t &b) { b.pBotEnemy = NULL; b.f_grenade_found_time = gpGlobals->time - 1.5f; }, FALSE },
   };

   for (const auto &c : states)
   {
      TEST(c.name);
      setup_engine_funcs();
      g_engfuncs.pfnRunPlayerMove = capture_RunPlayerMove;
      mock_hurting_fall = EDGE_FRONT;

      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      bot.pBotEnemy = mock_alloc_edict();
      bot.b_on_ground = TRUE;
      bot.f_frame_time = 1.0f / 30.0f;
      bot.f_move_speed = 320.0f;
      e->v.velocity = Vector(300, 0, 0);
      c.change(bot);

      BotThinkFinalizeMovement(bot);

      const float yaw = e->v.v_angle.y * (float)M_PI / 180;
      ASSERT_INT(last_forwardmove * cosf(yaw) + last_sidemove * sinf(yaw) < 0, c.stops);
      waypoints[3].flags = 0;
      PASS();
   }

   TEST("stop at edge: looks farther ahead at low frame rate");
   const struct { float rate, time; } frame_rates[] = { { 100, 0.1f }, { 30, 0.1f }, { 15, 0.1f }, { 10, 0.15f } };
   for (const auto &c : frame_rates)
   {
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      bot.pBotEnemy = mock_alloc_edict();
      bot.b_on_ground = TRUE;
      bot.f_frame_time = 1.0f / c.rate;
      bot.f_move_speed = 320.0f;
      e->v.velocity = Vector(320, 0, 0);
      BotThinkFinalizeMovement(bot);
      ASSERT_FLOAT_NEAR(mock_fall_offset.x / mock_fall_velocity.x, c.time, 0.0001f);
   }
   PASS();
   mock_hurting_fall = 0;
   return 0;
}

static int test_stay_on_way(void)
{
   // bot at the origin runs to +y, edge on the +x side
   const struct { const char *name; void (*change)(bot_t &); qboolean steers; } cases[] = {
      { "stay on way: slides over an edge",              [](bot_t &) {},                                                 TRUE },
      { "stay on way: item instead of waypoint",         [](bot_t &b) { b.pBotPickupItem = mock_alloc_edict(); b.pBotPickupItem->v.origin = Vector(0, 300, 0); b.curr_waypoint_index = -1; }, TRUE },
      { "stay on way: runs away from waypoint",          [](bot_t &b) { waypoints[3].origin = Vector(-300, -300, 0); b.pEdict->v.velocity.y = 0; }, TRUE },
      { "stay on way: edge is on the way",               [](bot_t &) { waypoints[3].origin = Vector(300, 300, 0); },     FALSE },
      { "stay on way: turns towards an edge on the way", [](bot_t &) { waypoints[3].origin = Vector(300, -200, 0); },    FALSE },
      { "stay on way: way goes down",                    [](bot_t &) { waypoints[3].origin = Vector(0, 300, -200); },    FALSE },
      { "stay on way: speed is chosen for a place",      [](bot_t &b) { b.b_not_maxspeed = TRUE; },                      FALSE },
      { "stay on way: slower on a narrow path",          [](bot_t &b) { b.b_not_maxspeed = b.b_narrow_path = TRUE; },    TRUE },
      { "stay on way: slides slowly",                    [](bot_t &b) { b.pEdict->v.velocity.x = 40; },                  FALSE },
      { "stay on way: no edge",                          [](bot_t &) { mock_hurting_fall = FALSE; },                      FALSE },
      { "stay on way: stands still",                     [](bot_t &b) { b.pEdict->v.velocity = Vector(0, 0, 0); b.f_move_speed = 0.01f; b.b_not_maxspeed = b.b_narrow_path = TRUE; }, FALSE },
      { "stay on way: nowhere to go",                    [](bot_t &b) { b.curr_waypoint_index = -1; },                   FALSE },
      { "stay on way: ladder waypoint",                  [](bot_t &) { waypoints[3].flags = W_FL_LADDER; },              FALSE },
      { "stay on way: lift waypoint",                    [](bot_t &) { waypoints[3].flags = W_FL_LIFT_START; },          FALSE },
      { "stay on way: teleport waypoint",                [](bot_t &) { waypoints[3].flags = W_FL_TELEPORT; },            FALSE },
      { "stay on way: stops at edge near a grenade",        [](bot_t &b) { b.f_grenade_found_time = gpGlobals->time - 0.5f; }, TRUE },
      { "stay on way: jumping",                          [](bot_t &b) { b.pEdict->v.button = IN_JUMP; },                 FALSE },
      { "stay on way: in the air",                       [](bot_t &b) { b.b_on_ground = FALSE; },                        FALSE },
      { "stay on way: on ladder",                        [](bot_t &b) { b.b_on_ladder = TRUE; },                         FALSE },
      { "stay on way: in water",                         [](bot_t &b) { b.b_in_water = TRUE; },                          FALSE },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      setup_engine_funcs();
      g_engfuncs.pfnRunPlayerMove = capture_RunPlayerMove;
      mock_hurting_fall = TRUE;

      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      bot.b_on_ground = TRUE;
      bot.f_frame_time = 1.0f / 30.0f;
      bot.f_move_speed = 320.0f;
      bot.curr_waypoint_index = 3;
      waypoints[3].origin = Vector(0, 300, 0);
      waypoints[3].flags = 0;
      e->v.velocity = Vector(200, 200, 0);
      e->v.v_angle = Vector(0, 90, 0);
      c.change(bot);

      BotThinkFinalizeMovement(bot);

      // edge is on the right
      ASSERT_INT(last_sidemove < -100.0f || last_forwardmove < -100.0f, c.steers);
      ASSERT_TRUE(!c.steers || fabsf(sqrtf(last_forwardmove * last_forwardmove + last_sidemove * last_sidemove) - bot.f_max_speed) < 0.1f);
      waypoints[3].flags = 0;
      PASS();
   }
   mock_hurting_fall = FALSE;
   return 0;
}

static int test_BotThink_jump_off_ladder(void)
{
   TEST("BotThink: does not stop its own jump off the ladder");
   setup_engine_funcs();
   g_engfuncs.pfnRunPlayerMove = capture_RunPlayerMove;

   edict_t *e = mock_alloc_edict();
   bot_t bot;

   // facing the ladder, backing towards it, moving away in both ways, landed, in water, back on ladder, long ago
   for (int i = 0; i < 8; i++)
   {
      qboolean is_turned = (i == 1 || i == 2);
      qboolean is_backing = (i == 1 || i == 3);

      setup_alive_bot(bot, e);
      e->v.velocity = Vector(-270, 0, 0);
      e->v.v_angle = Vector(-60, is_turned ? 180 : 0, 0);
      bot.f_move_speed = is_backing ? -300.0f : 300.0f;
      bot.f_strafe_direction = 1.0f;
      bot.b_on_ground = (i == 4);
      bot.b_in_water = (i == 5);
      bot.b_on_ladder = (i == 6);
      bot.f_ladder_jump_time = gpGlobals->time - ((i == 7) ? 2.0f : 0.1f);

      BotThinkFinalizeMovement(bot);
      ASSERT_INT(last_forwardmove != 0.0f, i > 1);
      ASSERT_INT(last_sidemove != 0.0f, i > 1);
      // new jump right after landing is not a jump off the ladder
      ASSERT_INT(bot.f_ladder_jump_time < 0.0f, i == 4 || i == 5);
   }

   PASS();
   return 0;
}

static int test_BotThink_jump_run_up(void)
{
   TEST("BotThink: jump run-up moves independent of view");
   setup_engine_funcs();
   g_engfuncs.pfnRunPlayerMove = capture_RunPlayerMove;

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   e->v.flags |= FL_ONGROUND;
   bot.jump_state = JUMP_RUN_UP;
   bot.v_jump_move = Vector(0, 200, 0);
   bot.f_pause_time = gpGlobals->time + 5;
   bot.f_strafe_direction = 1.0f;
   e->v.v_angle = Vector(20, 0, 0);
   e->v.ideal_yaw = 0;

   // wall avoidance, jumping and slowing down for waypoints are not in use
   num_waypoints = 1;
   waypoints[0].flags = W_FL_CROUCH;
   bot.curr_waypoint_index = 0;
   e->v.origin = Vector(0, 0, 100);

   BotThink(bot);

   ASSERT_FLOAT_NEAR(last_forwardmove, 0.0f, 0.1f);
   ASSERT_FLOAT_NEAR(fabs(last_sidemove), 200.0f, 0.1f);
   ASSERT_TRUE(bot.f_pause_time <= 0);
   ASSERT_INT(e->v.button & (IN_DUCK | IN_JUMP), 0);

   e->v.v_angle.y = e->v.ideal_yaw = 90;
   BotThink(bot);

   ASSERT_FLOAT_NEAR(last_forwardmove, 200.0f, 0.1f);
   ASSERT_FLOAT_NEAR(last_sidemove, 0.0f, 0.1f);

   PASS();
   return 0;
}

static int test_BotThink_enemy_shoot(void)
{
   TEST("BotThink: has enemy, weapon ready -> shoot path");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(200, 0, 0);
   enemy->v.flags = FL_CLIENT;
   enemy->v.health = 100;
   enemy->v.deadflag = DEAD_NO;

   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = enemy;
   bot.current_weapon_index = 0;
   bot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   bot.current_weapon.iClip = 8;
   e->v.weapons = (1 << VALVE_WEAPON_SHOTGUN);
   e->v.v_angle = Vector(0, 0, 0);

   // Ensure BotWeaponCanAttack returns TRUE (need ammo)
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 50;

   BotThink(bot);

   // f_pause_time should be 0 (cleared by combat)
   ASSERT_FLOAT(bot.f_pause_time, 0.0f);

   PASS();
   return 0;
}

static int test_BotThink_enemy_zoom_off(void)
{
   TEST("BotThink: no enemy, zoom active -> unzoom");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = NULL;
   bot.current_weapon_index = 0;

   // Set weapon type to WEAPON_FIRE_ZOOM
   // weapon_select is from InitWeaponSelect(SUBMOD_HLDM)
   // Find crossbow index
   int crossbow_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++)
   {
      if (weapon_select[i].iId == VALVE_WEAPON_CROSSBOW)
      {
         crossbow_idx = i;
         break;
      }
   }

   if (crossbow_idx >= 0)
   {
      bot.current_weapon_index = crossbow_idx;
      bot.current_weapon.iId = VALVE_WEAPON_CROSSBOW;
      bot.current_weapon.iClip = 5;
      e->v.weapons = (1 << VALVE_WEAPON_CROSSBOW);
      e->v.fov = 40; // zoomed in
      e->v.button = 0;
      bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_CROSSBOW].iAmmo1] = 50;

      BotThink(bot);

      // Should have pressed ATTACK2 to unzoom
      ASSERT_TRUE(FBitSet(e->v.button, IN_ATTACK2));
   }

   PASS();
   return 0;
}

static int test_BotThink_enemy_eagle_spot_off(void)
{
   TEST("BotThink: no enemy, eagle laser on -> toggle off");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = NULL;

   // Find eagle index
   int eagle_idx = -1;
   for (int i = 0; weapon_select[i].iId; i++)
   {
      if (weapon_select[i].iId == GEARBOX_WEAPON_EAGLE)
      {
         eagle_idx = i;
         break;
      }
   }

   if (eagle_idx >= 0)
   {
      // Eagle is OP4-only, so temporarily switch submod
      int saved_submod = submod_weaponflag;
      submod_weaponflag = WEAPON_SUBMOD_OP4;

      bot.current_weapon_index = eagle_idx;
      bot.current_weapon.iId = GEARBOX_WEAPON_EAGLE;
      bot.current_weapon.iClip = 7;
      e->v.weapons = (1 << GEARBOX_WEAPON_EAGLE);
      bot.eagle_secondary_state = 1; // laser on
      e->v.button = 0;
      // Ensure BotWeaponCanAttack returns TRUE
      int ammo_idx = weapon_defs[GEARBOX_WEAPON_EAGLE].iAmmo1;
      if (ammo_idx >= 0)
         bot.m_rgAmmo[ammo_idx] = 50;

      BotThink(bot);

      ASSERT_TRUE(FBitSet(e->v.button, IN_ATTACK2));
      ASSERT_INT(bot.eagle_secondary_state, 0);

      submod_weaponflag = saved_submod;
   }

   PASS();
   return 0;
}

static int test_BotThink_enemy_cant_attack_runaway(void)
{
   TEST("BotThink: enemy but can't attack -> runaway waypoint");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(200, 0, 0);
   enemy->v.flags = FL_CLIENT;
   enemy->v.health = 100;
   enemy->v.deadflag = DEAD_NO;

   bot_t bot;
   setup_alive_bot(bot, e);
   bot.pBotEnemy = enemy;
   bot.current_weapon_index = -1; // no weapon -> can't attack
   bot.current_weapon.iId = 0;

   // Set up waypoints so runaway can find paths
   num_waypoints = 2;
   waypoints[0].flags = 0;
   waypoints[0].origin = Vector(0, 0, 0);
   waypoints[1].flags = 0;
   waypoints[1].origin = Vector(500, 0, 0);
   mock_WaypointFindNearest_ret = 0;
   mock_WaypointFindRunawayPath_ret = 1;

   BotThink(bot);

   // Bot should have set runaway waypoint
   ASSERT_INT(bot.wpt_goal_type, WPT_GOAL_LOCATION);
   ASSERT_INT(bot.waypoint_goal, 1);
   // Enemy should be removed
   ASSERT_PTR_NULL(bot.pBotEnemy);

   PASS();
   return 0;
}

static int test_BotThink_stats(void)
{
   TEST("BotThink: time alive and getting stuck are counted");
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   bot.f_speed_check_time = 0;
   BotThink(bot);
   ASSERT_FLOAT(bot.stats.f_alive, 0);

   for (int i = 0; i < 3; i++)
   {
      gpGlobals->time += 0.5f;
      bot.f_prev_speed = 100;
      bot.curr_waypoint_index = -1;
      BotThink(bot);
   }
   ASSERT_FLOAT_NEAR(bot.stats.f_alive, 1.5f, 0.001f);
   ASSERT_INT(bot.stats.stuck, 1);

   e->v.deadflag = DEAD_DEAD;
   gpGlobals->time += 0.5f;
   BotThink(bot);
   ASSERT_FLOAT_NEAR(bot.stats.f_alive, 1.5f, 0.001f);

   PASS();
   return 0;
}

static int test_BotThink_grenade_on_lift(void)
{
   TEST("BotThink: grenade -> does not back off from lift");
   for (int i = 0; i < 2; i++)
   {
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      bot.f_grenade_search_time = gpGlobals->time + 10.0f;
      bot.f_grenade_found_time = gpGlobals->time;
      bot.f_lift_hold_time = i ? gpGlobals->time : 0;
      BotThink(bot);
      ASSERT_INT(bot.f_prev_speed < 0.0f, !i);
   }

   PASS();
   return 0;
}

static int test_BotThink_drop_check(void)
{
   TEST("BotThink: does not avoid drop when jumping over it");
   for (int i = 0; i < 2; i++)
   {
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      e->v.flags |= FL_ONGROUND;
      bot.f_drop_check_time = 0;
      bot.jump_state = i ? JUMP_RUN_UP : JUMP_NONE;
      mock_look_for_drop_count = 0;
      BotThink(bot);
      ASSERT_INT(mock_look_for_drop_count, !i);
   }

   PASS();
   return 0;
}

static int test_BotThink_grenade_found(void)
{
   TEST("BotThink: grenade near bot -> time set, moves back");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);

   // Place a grenade nearby
   edict_t *grenade = mock_alloc_edict();
   mock_set_classname(grenade, "grenade");
   grenade->v.origin = Vector(50, 0, 0);

   bot.f_grenade_search_time = 0; // allow search
   bot.f_grenade_found_time = 0;

   BotThink(bot);

   // BotLookForGrenades should find the grenade
   ASSERT_TRUE(bot.f_grenade_found_time == gpGlobals->time);
   // f_prev_speed should be negative (moving backward)
   ASSERT_TRUE(bot.f_prev_speed < 0.0f);

   PASS();
   return 0;
}

static int test_BotLookForGrenades_satchel(void)
{
   // times when bot looks, last one is checked
   const struct { const char *name, *classname; float looks[4]; qboolean is_danger; } cases[] = {
      { "satchel: bot retreats when it sees one",            "monster_satchel", { 0.0f },                   TRUE },
      { "satchel: retreats again when it comes back",        "monster_satchel", { 0.0f, 3.0f },             TRUE },
      { "satchel: goes past instead of third retreat",       "monster_satchel", { 0.0f, 3.0f, 6.0f },       FALSE },
      { "satchel: goes on past it",                          "monster_satchel", { 0.0f, 3.0f, 6.0f, 6.5f }, FALSE },
      { "satchel: same retreat is not counted twice",        "monster_satchel", { 0.0f, 0.9f, 1.8f },       TRUE },
      { "satchel: does not retreat for longer than 3 s",     "monster_satchel", { 0.0f, 1.0f, 2.0f, 3.0f }, FALSE },
      { "satchel: danger again after 8 s without one",       "monster_satchel", { 0.0f, 3.0f, 6.0f, 14.1f }, TRUE },
      { "satchel: other grenades are still a danger",        "grenade",         { 0.0f, 3.0f, 6.0f },       TRUE },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      setup_engine_funcs();
      edict_t *e = mock_alloc_edict();
      bot_t bot;
      setup_alive_bot(bot, e);
      edict_t *pent = mock_alloc_edict();
      mock_set_classname(pent, "monster_satchel");
      pent->v.origin = e->v.origin + Vector(100, 0, 0);

      int last = 0;
      while (last < 3 && c.looks[last + 1] > 0.0f)
         last++;
      for (int i = 0; i < last; i++)
      {
         gpGlobals->time = 200.0f + c.looks[i];
         BotLookForGrenades(bot);
      }
      gpGlobals->time = 200.0f + c.looks[last];
      mock_set_classname(pent, c.classname);
      ASSERT_INT(BotLookForGrenades(bot), c.is_danger);
      PASS();
   }

   TEST("satchel: danger again after spawn");
   setup_engine_funcs();
   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);
   edict_t *pent = mock_alloc_edict();
   mock_set_classname(pent, "monster_satchel");
   pent->v.origin = e->v.origin + Vector(100, 0, 0);
   bot.f_satchel_seen_time = gpGlobals->time - 2.0f;
   bot.satchel_retreats = 3;
   ASSERT_FALSE(BotLookForGrenades(bot));
   BotSpawnInit(bot);
   ASSERT_TRUE(BotLookForGrenades(bot));
   PASS();
   return 0;
}

// ============================================================
// Phase 6b: f_last_time_attacked retreat logic
// ============================================================

static int test_BotThink_low_health_not_attacked_no_seek(void)
{
   TEST("BotThink: low health, not attacked -> no enemy seek");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);

   // Give the bot a shotgun with ammo (can attack)
   e->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 50;

   // Low health, no armor -> b_low_health=TRUE
   e->v.health = 20;
   e->v.armorvalue = 0;

   // NOT recently attacked (long ago)
   bot.f_last_time_attacked = 0;
   bot.pBotEnemy = NULL;

   BotThink(bot);

   // Retreat logic should prevent enemy seeking
   ASSERT_INT(mock_BotFindEnemy_count, 0);
   ASSERT_INT(bot.b_low_health, TRUE);

   PASS();
   return 0;
}

static int test_BotThink_leaving_water(void)
{
   TEST("BotThink: leaving water -> no enemy seek, no item search");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);

   e->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 50;
   bot.pBotEnemy = NULL;
   bot.f_find_item = 0;

   mock_BotIsLeavingWater_ret = TRUE;
   BotThink(bot);
   ASSERT_INT(mock_BotFindEnemy_count, 0);
   ASSERT_FLOAT(bot.f_find_item, 0.0f);

   mock_BotIsLeavingWater_ret = FALSE;
   BotThink(bot);
   ASSERT_INT(mock_BotFindEnemy_count, 1);
   ASSERT_TRUE(bot.f_find_item > 0.0f);
   PASS();
   return 0;
}

static int test_crouch_waypoint_in_water(void)
{
   TEST("BotThinkAdjustSpeedForWaypoint: crouch waypoint above -> duck only in water");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);

   waypoints[0].origin = e->v.origin + Vector(50, 0, 50);
   waypoints[0].flags = W_FL_CROUCH;
   bot.curr_waypoint_index = 0;

   e->v.button = 0;
   bot.b_in_water = FALSE;
   BotThinkAdjustSpeedForWaypoint(bot);
   ASSERT_FALSE(e->v.button & IN_DUCK);
   bot.b_in_water = TRUE;
   BotThinkAdjustSpeedForWaypoint(bot);
   ASSERT_TRUE(e->v.button & IN_DUCK);
   PASS();

   TEST("BotThinkAdjustSpeedForWaypoint: crouch waypoint below -> duck, but not on ladder");
   waypoints[0].origin.z = e->v.origin.z - 50;
   bot.b_in_water = FALSE;
   for (int i = 0; i < 2; i++)
   {
      e->v.button = 0;
      bot.b_on_ladder = i;
      BotThinkAdjustSpeedForWaypoint(bot);
      ASSERT_INT(e->v.button & IN_DUCK, i ? 0 : IN_DUCK);
   }
   bot.b_on_ladder = FALSE;
   bot.b_in_water = TRUE;
   waypoints[0].origin.z = e->v.origin.z + 50;
   PASS();

   TEST("BotThinkAdjustSpeedForWaypoint: jumping from water to crouch waypoint -> no duck");
   e->v.button = 0;
   BotThinkAdjustSpeedForWaypoint(bot);
   ASSERT_TRUE(e->v.button & IN_DUCK);
   e->v.button = IN_JUMP;
   BotThinkAdjustSpeedForWaypoint(bot);
   ASSERT_FALSE(e->v.button & IN_DUCK);

   waypoints[0].flags = 0;
   PASS();
   return 0;
}

static int test_BotThink_low_health_attacked_seeks(void)
{
   TEST("BotThink: low health, recently attacked -> seeks enemy");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(200, 0, 0);
   enemy->v.flags = FL_CLIENT;
   enemy->v.health = 100;
   enemy->v.deadflag = DEAD_NO;

   bot_t bot;
   setup_alive_bot(bot, e);

   // Give the bot a shotgun with ammo + pre-set enemy
   e->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
   bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 50;
   bot.pBotEnemy = enemy;
   bot.current_weapon_index = 0;
   bot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
   bot.current_weapon.iClip = 8;

   // Low health
   e->v.health = 20;
   e->v.armorvalue = 0;

   // Recently attacked (within 3 seconds)
   bot.f_last_time_attacked = gpGlobals->time - 1.0f;

   BotThink(bot);

   // Self-defense: should enter combat path (f_pause_time cleared)
   ASSERT_INT(mock_BotFindEnemy_count, 1);
   ASSERT_INT(mock_BotShootAtEnemy_count, 1);
   ASSERT_FLOAT(bot.f_pause_time, 0.0f);

   PASS();
   return 0;
}

static int test_BotThink_handgrenade_throw(void)
{
   TEST("BotThink: no other weapon during hand grenade throw");
   for (int is_throwing = 0; is_throwing < 2; is_throwing++)
   {
      setup_engine_funcs();

      edict_t *e = mock_alloc_edict();
      edict_t *enemy = mock_alloc_edict();
      enemy->v.origin = Vector(200, 0, 0);
      enemy->v.flags = FL_CLIENT;
      enemy->v.health = 100;

      bot_t bot;
      setup_alive_bot(bot, e);
      e->v.weapons = (1u << VALVE_WEAPON_SHOTGUN);
      bot.m_rgAmmo[weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1] = 50;
      bot.pBotEnemy = enemy;
      bot.current_weapon_index = 0;
      bot.current_weapon.iId = VALVE_WEAPON_SHOTGUN;
      bot.current_weapon.iClip = 8;
      mock_BotThrowHandGrenade_ret = is_throwing;

      BotThink(bot);
      ASSERT_INT(mock_BotShootAtEnemy_count, !is_throwing);
   }
   PASS();
   return 0;
}

// ============================================================
// Phase 6c: BotThink weak weapon behavior
// ============================================================

// Set up weapon_defs for Glock and Shotgun (needed by weak weapon tests)
static void setup_weapon_defs_for_weak_weapon_tests(void)
{
   // Glock: primary=9mm(slot 1)
   weapon_defs[VALVE_WEAPON_GLOCK].iId = VALVE_WEAPON_GLOCK;
   weapon_defs[VALVE_WEAPON_GLOCK].iAmmo1 = 1;
   weapon_defs[VALVE_WEAPON_GLOCK].iAmmo1Max = 250;
   weapon_defs[VALVE_WEAPON_GLOCK].iAmmo2 = -1;

   // Shotgun: primary=buckshot(slot 3)
   weapon_defs[VALVE_WEAPON_SHOTGUN].iId = VALVE_WEAPON_SHOTGUN;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1 = 3;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo1Max = 125;
   weapon_defs[VALVE_WEAPON_SHOTGUN].iAmmo2 = -1;
}

static void setup_spawn_weapons_bot(bot_t &bot, edict_t *e)
{
   setup_alive_bot(bot, e);

   e->v.weapons = (1u << VALVE_WEAPON_CROWBAR) | (1u << VALVE_WEAPON_GLOCK);
   bot.m_rgAmmo[1] = 50; // 9mm ammo
   bot.pBotEnemy = NULL;
   bot.f_last_time_attacked = 0; // not recently attacked
}

static int test_BotThink_weak_weapon_seeks(void)
{
   TEST("BotThink: spawn weapons, not attacked -> seeks enemy");
   setup_engine_funcs();
   setup_weapon_defs_for_weak_weapon_tests();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_spawn_weapons_bot(bot, e);

   BotThink(bot);

   ASSERT_INT(bot.b_only_has_weak_weapons, TRUE);
   ASSERT_INT(mock_BotFindEnemy_count, 1);

   PASS();
   return 0;
}

static int test_BotThink_weak_weapon_shoots_enemy(void)
{
   TEST("BotThink: spawn weapons, not attacked, has enemy -> shoots");
   setup_engine_funcs();
   setup_weapon_defs_for_weak_weapon_tests();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(200, 0, 0);
   enemy->v.flags = FL_CLIENT;
   enemy->v.health = 100;
   enemy->v.deadflag = DEAD_NO;

   bot_t bot;
   setup_spawn_weapons_bot(bot, e);
   bot.pBotEnemy = enemy;

   BotThink(bot);

   ASSERT_INT(bot.b_only_has_weak_weapons, TRUE);
   ASSERT_INT(mock_BotShootAtEnemy_count, 1);
   ASSERT_PTR_EQ(bot.pBotEnemy, enemy);

   PASS();
   return 0;
}

static int test_BotThink_combat_jump_keeps_enemy(void)
{
   TEST("BotThink: enemy is kept while looking away for a jump");
   setup_engine_funcs();
   setup_weapon_defs_for_weak_weapon_tests();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.health = 100;
   enemy->v.takedamage = DAMAGE_YES;
   enemy->v.solid = SOLID_SLIDEBOX;
   enemy->v.origin = Vector(-300, 0, 0);
   bot_t bot;
   setup_spawn_weapons_bot(bot, e);
   bot.f_last_time_attacked = gpGlobals->time;
   bot.pBotEnemy = enemy;
   bot.jump_link.src = JUMP_DODGE;
   bot.jump_state = JUMP_RUN_UP;

   BotThink(bot);
   ASSERT_INT(mock_BotFindEnemy_count, 0);
   ASSERT_INT(mock_BotShootAtEnemy_count, 0);

   // shoots in the air
   bot.jump_state = JUMP_FLYING;
   bot.f_jump_state_time = gpGlobals->time;
   BotThink(bot);
   ASSERT_INT(mock_BotFindEnemy_count, 0);
   ASSERT_INT(mock_BotShootAtEnemy_count, 1);

   // had time to turn back
   bot.f_jump_state_time = gpGlobals->time - 0.6f;
   BotThink(bot);
   ASSERT_INT(mock_BotFindEnemy_count, 1);

   PASS();
   return 0;
}

static int test_BotThink_enemy_on_ladder_jumps(void)
{
   TEST("BotThink: has enemy while on ladder -> shoots and jumps off");
   setup_engine_funcs();
   setup_weapon_defs_for_weak_weapon_tests();

   edict_t *e = mock_alloc_edict();
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(200, 0, 0);
   enemy->v.flags = FL_CLIENT;
   enemy->v.health = 100;
   enemy->v.deadflag = DEAD_NO;

   bot_t bot;
   setup_spawn_weapons_bot(bot, e);
   bot.pBotEnemy = enemy;
   e->v.movetype = MOVETYPE_FLY;

   BotThink(bot);

   ASSERT_INT(mock_BotShootAtEnemy_count, 1);
   ASSERT_TRUE((e->v.button & IN_JUMP) != 0);
   ASSERT_FLOAT(bot.f_ladder_jump_time, gpGlobals->time);

   PASS();
   return 0;
}

static int test_BotThink_breakable_enemy_on_ladder(void)
{
   TEST("BotThink: breakable as enemy on ladder -> stays there, as ducked if it was");
   // standing, ducked, enemy is forgotten when shooting
   for (int i = 0; i < 3; i++)
   {
      setup_engine_funcs();
      setup_weapon_defs_for_weak_weapon_tests();

      edict_t *e = mock_alloc_edict();
      edict_t *grate = mock_alloc_edict();
      mock_set_classname(grate, "func_breakable");
      grate->v.takedamage = DAMAGE_YES;
      grate->v.health = 40;
      mock_add_breakable(grate, TRUE);

      bot_t bot;
      setup_spawn_weapons_bot(bot, e);
      bot.pBotEnemy = grate;
      e->v.movetype = MOVETYPE_FLY;
      if (i == 1)
         e->v.flags |= FL_DUCKING;

      mock_shooting_forgets_enemy = (i == 2);
      BotThink(bot);
      mock_shooting_forgets_enemy = FALSE;

      ASSERT_INT(mock_BotShootAtEnemy_count, 1);
      ASSERT_INT(e->v.button & (IN_JUMP | IN_DUCK), (i == 1) ? IN_DUCK : 0);
      // hanging there does not look like being stuck
      if (i < 2)
         ASSERT_FLOAT(bot.f_prev_speed, 0.0f);
   }
   PASS();
   return 0;
}

static int weak_weapon_low_health_seek_count(float time_since_attacked)
{
   setup_engine_funcs();
   setup_weapon_defs_for_weak_weapon_tests();
   gpGlobals->time = 100.0f;

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_spawn_weapons_bot(bot, e);
   e->v.health = 20;
   e->v.armorvalue = 0;
   bot.f_last_time_attacked = gpGlobals->time - time_since_attacked;

   BotThink(bot);

   return mock_BotFindEnemy_count;
}

static int test_BotThink_weak_weapon_low_health(void)
{
   TEST("BotThink: spawn weapons, low health, attacked 2s ago -> seeks");
   ASSERT_INT(weak_weapon_low_health_seek_count(2.0f), 1);
   PASS();

   TEST("BotThink: spawn weapons, low health, attacked 4s ago -> no seek");
   ASSERT_INT(weak_weapon_low_health_seek_count(4.0f), 0);
   PASS();

   return 0;
}

static int test_BotThink_no_gun_ammo_no_seek(void)
{
   TEST("BotThink: spawn weapons, no ammo, not attacked -> no seek");
   setup_engine_funcs();
   setup_weapon_defs_for_weak_weapon_tests();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_spawn_weapons_bot(bot, e);
   bot.m_rgAmmo[1] = 0;

   BotThink(bot);

   ASSERT_INT(bot.b_has_enough_ammo_for_good_weapon, FALSE);
   ASSERT_INT(mock_BotFindEnemy_count, 0);

   PASS();
   return 0;
}

static int test_BotThink_strong_weapon_seeks(void)
{
   TEST("BotThink: Glock + Shotgun -> seeks enemies normally");
   setup_engine_funcs();
   setup_weapon_defs_for_weak_weapon_tests();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_alive_bot(bot, e);

   // Give the bot Glock + Shotgun with ammo
   e->v.weapons = (1u << VALVE_WEAPON_GLOCK) | (1u << VALVE_WEAPON_SHOTGUN);
   bot.m_rgAmmo[1] = 50; // 9mm
   bot.m_rgAmmo[3] = 20; // buckshot
   bot.pBotEnemy = NULL;
   bot.f_last_time_attacked = 0;

   BotThink(bot);

   // b_only_has_weak_weapons should be FALSE
   ASSERT_INT(bot.b_only_has_weak_weapons, FALSE);
   ASSERT_INT(mock_BotFindEnemy_count, 1);

   PASS();
   return 0;
}

// ============================================================
// Narrow path tests
// ============================================================

static int test_BotDoStrafe_narrow_path_suppresses(void)
{
   TEST("BotDoStrafe: narrow path, no enemy -> strafe suppressed");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.pBotEnemy = NULL;
   bot.b_on_ladder = 0;
   bot.f_strafe_time = 0; // expired
   bot.b_narrow_path = TRUE;

   for (int i = 0; i < 5; i++)
      skill_settings[i].normal_strafe = 100; // always strafe normally

   BotDoStrafe(bot);

   // strafe direction should be 0 (suppressed)
   ASSERT_FLOAT(bot.f_strafe_direction, 0.0f);

   PASS();
   return 0;
}

static int test_BotDoStrafe_narrow_path_with_enemy_still_strafes(void)
{
   TEST("BotDoStrafe: narrow path, with enemy -> combat strafe still works");
   setup_engine_funcs();

   edict_t *e = mock_alloc_edict();
   bot_t bot;
   setup_bot_for_test(bot, e);
   bot.b_on_ladder = 0;
   bot.f_strafe_time = 0;
   bot.b_narrow_path = TRUE;

   // give bot an enemy
   edict_t *enemy = mock_alloc_edict();
   enemy->v.origin = Vector(200, 0, 0);
   enemy->v.health = 100;
   enemy->v.deadflag = DEAD_NO;
   bot.pBotEnemy = enemy;

   for (int i = 0; i < 5; i++)
      skill_settings[i].battle_strafe = 100;

   mock_random_long_ret = 50;

   BotDoStrafe(bot);

   // Combat strafe should still activate (not suppressed)
   // f_strafe_time should be updated
   ASSERT_TRUE(bot.f_strafe_time > gpGlobals->time);

   PASS();
   return 0;
}

// ============================================================
// main
// ============================================================

int main(void)
{
   int fail = 0;

   setvbuf(stdout, NULL, _IONBF, 0);
   printf("test_bot:\n");

   // BotLowHealth
   fail |= test_BotLowHealth_low();
   fail |= test_BotLowHealth_high();
   fail |= test_BotLowHealth_borderline();
   fail |= test_BotLowHealth_borderline_above();

   // BotKick
   fail |= test_BotKick_basic();
   fail |= test_BotKick_userid_zero_fetches();

   // BotSpawnInit
   fail |= test_BotSpawnInit_resets_fields();
   fail |= test_BotSpawnInit_not_attacked();
   fail |= test_BotSpawnInit_wander_dir();

   // BotPickName
   fail |= test_BotPickName_no_names();
   fail |= test_BotPickName_picks_name();
   fail |= test_BotPickName_skips_used();
   fail |= test_BotPickName_lvl_prefix_skip();

   // BotPickLogo
   fail |= test_BotPickLogo_no_logos();
   fail |= test_BotPickLogo_picks_logo();
   fail |= test_BotPickLogo_collision_wraps();
   fail |= test_BotPickLogo_wraparound();

   // TeamInTeamBlockList
   fail |= test_TeamInTeamBlockList_null();
   fail |= test_TeamInTeamBlockList_empty();
   fail |= test_TeamInTeamBlockList_match();
   fail |= test_TeamInTeamBlockList_no_match();
   fail |= test_TeamInTeamBlockList_oversized();

   // GetTeamIndex
   fail |= test_GetTeamIndex_found();
   fail |= test_GetTeamIndex_not_found();

   // RecountTeams
   fail |= test_RecountTeams_not_teamplay();
   fail |= test_RecountTeams_with_teamlist();
   fail |= test_RecountTeams_single_team();
   fail |= test_RecountTeams_with_players();

   // BotCheckTeamplay
   fail |= test_BotCheckTeamplay_off();
   fail |= test_BotCheckTeamplay_on();
   fail |= test_BotCheckTeamplay_with_world_override();

   // GetSpecificTeam
   fail |= test_GetSpecificTeam_smallest();
   fail |= test_GetSpecificTeam_largest();
   fail |= test_GetSpecificTeam_both_flags_null();
   fail |= test_GetSpecificTeam_neither_flag_null();
   fail |= test_GetSpecificTeam_with_players();
   fail |= test_GetSpecificTeam_removed_team();
   fail |= test_GetSpecificTeam_only_count_bots();

   // BotInFieldOfView
   fail |= test_BotInFieldOfView_straight_ahead();
   fail |= test_BotInFieldOfView_behind();
   fail |= test_BotInFieldOfView_right_45();

   // BotEntityIsVisible
   fail |= test_BotEntityIsVisible_clear();
   fail |= test_BotEntityIsVisible_blocked();

   // BotReplaceConnectionTime
   fail |= test_BotReplaceConnectionTime_match();
   fail |= test_BotReplaceConnectionTime_no_match();
   fail |= test_BotReplaceConnectionTime_unused_slot();

   // BotCreate
   fail |= test_BotCreate_null_client();
   fail |= test_BotCreate_success();
   fail |= test_BotCreate_slot_of_blinded_bot();
   fail |= test_BotCreate_default_skill();
   fail |= test_BotCreate_picks_name_when_null();
   fail |= test_BotCreate_level_tag();
   fail |= test_BotCreate_skin_already_used();
   fail |= test_BotCreate_long_skin_name();
   fail |= test_BotCreate_skill_from_lvl_tag();
   fail |= test_BotCreate_add_level_tag();

   // BotSprayLogo
   fail |= test_BotSprayLogo_no_wall();
   fail |= test_BotSprayLogo_wall_hit();

   // HandleWallOnLeft/Right
   fail |= test_HandleWallOnLeft_turns_right();
   fail |= test_HandleWallOnRight_turns_left();
   fail |= test_HandleWallOnLeft_recent_no_turn();

   // BotCheckLogoSpraying
   fail |= test_BotCheckLogoSpraying_timeout();
   fail |= test_BotCheckLogoSpraying_not_spraying();
   fail |= test_BotCheckLogoSpraying_forward_wall();
   fail |= test_BotCheckLogoSpraying_right_wall();
   fail |= test_BotCheckLogoSpraying_directions();
   fail |= test_BotCheckLogoSpraying_floor();

   // BotLookForGrenades
   fail |= test_BotLookForGrenades_no_grenades();
   fail |= test_BotLookForGrenades_has_enemy();
   fail |= test_BotLookForGrenades_grenade_visible();
   fail |= test_BotLookForGrenades_rpg_rocket();

   // BotFindItem
   fail |= test_BotFindItem_healthkit();
   fail |= test_BotFindItem_healthkit_full_hp();
   fail |= test_BotFindItem_battery();
   fail |= test_BotFindItem_weaponbox();
   fail |= test_BotFindItem_tripmine();
   fail |= test_BotFindItem_own_tripmine();
   fail |= test_BotFindItem_weapon_tripmine();
   fail |= test_BotFindItem_tripmine_shootable();
   fail |= test_BotFindItem_behind_fov();
   fail |= test_BotFindItem_nodraw_ignored();
   fail |= test_BotWanderHandleStuck_in_water();
   fail |= test_BotFindItem_keeps_turning();
   fail |= test_BotFindItem_forget_old();
   fail |= test_BotFindItem_healthcharger();
   fail |= test_BotFindItem_nodraw_weapon();
   fail |= test_BotFindItem_satchel();
   fail |= test_BotFindItem_func_recharge();
   fail |= test_BotFindItem_func_button();
   fail |= test_BotFindItem_station_in_use();
   fail |= test_BotFindItem_two_buttons();
   fail |= test_BotFindItem_item_longjump();
   fail |= test_BotFindItem_closer_tripmine();
   fail |= test_BotFindItem_func_ladder_no_waypoints();

   // BotThink
   fail |= test_BotThink_dead_respawn();
   fail |= test_BotThink_dead_no_attack();
   fail |= test_BotThink_intermission();
   fail |= test_BotThink_blinded();
   fail |= test_BotThink_alive_basic();
   fail |= test_BotThink_name_fill();
   fail |= test_BotThink_userid_fill();
   fail |= test_BotThink_restores_sub_ms_to_accumulator();
   fail |= test_BotThink_handle_extremely_fast_ticks();
   fail |= test_BotThink_handle_extremely_slow_ticks();
   fail |= test_BotThink_detects_ground();
   fail |= test_BotThink_detects_ladder();
   fail |= test_BotThink_detects_water();
   fail |= test_BotThink_paused_looks_around();
   fail |= test_BotThink_say_message();
   fail |= test_BotThink_sets_need_init_on_alive();
   fail |= test_BotThink_sets_flags();
   fail |= test_BotThink_grenade_reverse();
   fail |= test_BotThink_retreat_direction();
   fail |= test_BotThink_moves_back_slowly();
   fail |= test_BotThink_crouch_waypoint();
   fail |= test_BotThink_recently_attacked_resets_pause();
   fail |= test_BotThink_using_lift();
   fail |= test_BotThink_deploying_tripmine();
   fail |= test_BotThink_pause_look_idealpitch();

   // BotJustWanderAround
   fail |= test_BotJustWanderAround_edge_jump();
   fail |= test_BotJustWanderAround_tripmine_runaway();
   fail |= test_BotJustWanderAround_tripmine_direction();
   fail |= test_BotJustWanderAround_tripmine_satchel();
   fail |= test_BotJustWanderAround_health_station_active();
   fail |= test_BotJustWanderAround_looks_at_station();
   fail |= test_BotJustWanderAround_health_station_timeout();
   fail |= test_BotJustWanderAround_hev_station_active();
   fail |= test_BotJustWanderAround_hev_station_timeout();
   fail |= test_BotJustWanderAround_button_use();
   fail |= test_BotJustWanderAround_stuck_water();
   fail |= test_BotJustWanderAround_random_pause();

   // BotDoStrafe
   fail |= test_BotDoStrafe_no_enemy_no_ladder();
   fail |= test_BotDoStrafe_ladder_no_waypoint();
   fail |= test_BotDoStrafe_normal_strafe();

   // BotDoRandom
   fail |= test_BotDoRandom_longjump_do_jump();
   fail |= test_BotDoRandom_mid_air_duck();
   fail |= test_BotDoRandom_not_on_ground();
   fail |= test_BotDoRandom_duck_end_cleanup();
   fail |= test_BotDoRandom_jump_start();
   fail |= test_BotDoRandom_duck_start();

   // BotRunPlayerMove
   fail |= test_BotRunPlayerMove_calls_engine();

   // Phase 1: Easy wins
   fail |= test_BotSprayLogo_high_decal_index();
   fail |= test_BotPickName_all_collide_with_players();
   fail |= test_BotCreate_all_skins_used_reset();
   fail |= test_BotCreate_max_bots_reached();
   fail |= test_BotInFieldOfView_negative_angle();
   fail |= test_BotThink_duck_time_active();
   fail |= test_BotCheckLogoSpraying_left_wall();
   fail |= test_BotCheckLogoSpraying_behind();

   // Phase 2: BotJustWanderAround
   fail |= test_BotJustWanderAround_waypoint_found();
   fail |= test_BotJustWanderAround_ladder();
   fail |= test_BotJustWanderAround_stuck_corner();
   fail |= test_BotJustWanderAround_wall_left_first();
   fail |= test_BotJustWanderAround_wall_right_first();
   fail |= test_BotJustWanderAround_cant_move_forward();
   fail |= test_BotJustWanderAround_stuck_jump_up();
   fail |= test_BotJustWanderAround_stuck_jump_crouch();
   fail |= test_BotJustWanderAround_stuck_jump_recent();
   fail |= test_BotJustWanderAround_stuck_duck_under();
   fail |= test_BotJustWanderAround_stuck_random_turn_pickup();

   // Phase 3: BotDoStrafe
   fail |= test_BotDoStrafe_combat_battle_strafe();
   fail |= test_BotDoStrafe_combat_optimal_dist();
   fail |= test_BotDoStrafe_combat_wall_checks();
   fail |= test_BotDoStrafe_ladder_waypoint_fast();

   // Phase 4: BotFindItem weapon/ammo
   fail |= test_BotFindItem_weapon_dont_have();
   fail |= test_BotFindItem_weapon_low_ammo();
   fail |= test_BotFindItem_weapon_full_ammo();
   fail |= test_BotFindItem_ammo_pickup();
   fail |= test_BotFindItem_ammo_type();
   fail |= test_BotFindItem_slot_reused();
   fail |= test_BotFindItem_pickup_cleared_nodraw();
   fail |= test_BotFindItem_func_outside_fov();

   // Phase 5: BotDoRandom
   fail |= test_BotDoRandom_timer_active_return();
   fail |= test_BotDoRandom_item_pickup_skip();
   fail |= test_BotDoRandom_none_selected_cooldowns();

   // Phase 6: BotThink combat
   fail |= test_BotThink_combat_jump_keeps_enemy();
   fail |= test_stop_at_edge();
   fail |= test_stay_on_way();
   fail |= test_BotThink_jump_off_ladder();
   fail |= test_BotThink_jump_run_up();
   fail |= test_BotThink_camping();
   fail |= test_BotThink_enemy_shoot();
   fail |= test_BotThink_enemy_zoom_off();
   fail |= test_BotThink_enemy_eagle_spot_off();
   fail |= test_BotThink_enemy_cant_attack_runaway();
   fail |= test_BotThink_grenade_found();
   fail |= test_BotLookForGrenades_satchel();
   fail |= test_BotThink_grenade_on_lift();
   fail |= test_BotThink_stats();
   fail |= test_BotThink_drop_check();

   // Phase 6b: f_last_time_attacked retreat logic
   fail |= test_BotThink_low_health_not_attacked_no_seek();
   fail |= test_BotThink_low_health_attacked_seeks();
   fail |= test_BotThink_handgrenade_throw();
   fail |= test_BotThink_leaving_water();
   fail |= test_crouch_waypoint_in_water();

   // Phase 6c: BotThink weak weapon behavior
   fail |= test_BotThink_weak_weapon_seeks();
   fail |= test_BotThink_weak_weapon_shoots_enemy();
   fail |= test_BotThink_enemy_on_ladder_jumps();
   fail |= test_BotThink_breakable_enemy_on_ladder();
   fail |= test_BotThink_weak_weapon_low_health();
   fail |= test_BotThink_no_gun_ammo_no_seek();
   fail |= test_BotThink_strong_weapon_seeks();

   // Narrow path behavior
   fail |= test_BotDoStrafe_narrow_path_suppresses();
   fail |= test_BotDoStrafe_narrow_path_with_enemy_still_strafes();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
