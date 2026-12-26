//
// JK_Botti - tests for bot_teleport.cpp
//
// test_bot_teleport.cpp
//

#include "../bot_teleport.cpp"

#include "engine_mock.h"
#include "test_common.h"

static string_t to_string(const char *text) { return (string_t)(long)text; }

// bot_waypoint paths, one for each waypoint
static int path_to[8];
int WaypointFindPath(int &path_index, int waypoint_index) { return (++path_index == 0) ? path_to[waypoint_index] : -1; }

static int num_interrupts;
void BotInterruptJump(bot_t &) { num_interrupts++; }

static edict_t *add_destination(const char *name, const Vector &v_origin)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "info_teleport_destination");
   e->v.targetname = to_string(name);
   e->v.origin = v_origin;
   return e;
}

static edict_t *add_teleport(const Vector &v_min, const Vector &v_max, const char *target)
{
   edict_t *e = mock_alloc_edict();
   mock_set_classname(e, "trigger_teleport");
   e->v.solid = SOLID_TRIGGER;
   e->v.absmin = v_min;
   e->v.absmax = v_max;
   if (target != NULL)
      e->v.target = to_string(target);
   return e;
}

// Teleport at (100..164, -32..32, 0..100) to (1000, 0, 0)
static edict_t *setup_teleport(void)
{
   mock_reset();
   TeleportsReset();
   gpGlobals->time = 100;
   num_interrupts = 0;
   num_waypoints = 0;
   memset(waypoints, 0, sizeof(waypoints[0]) * 8);
   memset(path_to, -1, sizeof(path_to));

   add_destination("dest", Vector(1000, 0, 0));
   return add_teleport(Vector(100, -32, 0), Vector(164, 32, 100), "dest");
}

static void add_waypoint(const Vector &v_origin, int flags, int path)
{
   waypoints[num_waypoints].origin = v_origin;
   waypoints[num_waypoints].flags = flags;
   path_to[num_waypoints++] = path;
}

// 0 = teleport, 1 = at the destination, 2 = near the teleport
static bot_t &setup_bot(void)
{
   setup_teleport();
   TeleportsFind();

   add_waypoint(Vector(132, 0, 36), W_FL_TELEPORT, 1);
   add_waypoint(Vector(1010, 0, 36), 0, -1);
   add_waypoint(Vector(0, 0, 36), 0, 0);

   memset(bots, 0, sizeof(bots));
   bot_t &bot = bots[0];
   bot.pEdict = mock_alloc_edict();
   mock_set_classname(bot.pEdict, "player");
   bot.pEdict->v.origin = Vector(90, 0, 36);
   bot.is_used = TRUE;
   bot.f_frame_time = 0.01f;
   bot.curr_waypoint_index = 0;
   bot.waypoint_goal = 1;
   bot.teleport_avoided = -1;
   for (int i = 0; i < 5; i++)
      bot.prev_waypoint_index[i] = 2;

   return bot;
}

static int test_find(void)
{
   TEST("teleports are found with their destinations");
   edict_t *pent = setup_teleport();
   ASSERT_PTR_NULL(TeleportGet(0));
   TeleportsFind();
   ASSERT_PTR_NOT_NULL(TeleportGet(0));
   ASSERT_TRUE(TeleportGet(0)->pEdict == pent);
   ASSERT_TRUE(TeleportGet(0)->v_dest == Vector(1000, 0, 37));
   ASSERT_PTR_NULL(TeleportGet(1));
   ASSERT_PTR_NULL(TeleportGet(-1));
   TeleportsFind();
   ASSERT_PTR_NULL(TeleportGet(1));
   TeleportsReset();
   ASSERT_PTR_NULL(TeleportGet(0));
   PASS();

   TEST("first destination with the name is used");
   setup_teleport();
   add_destination("dest", Vector(2000, 0, 0));
   TeleportsFind();
   ASSERT_TRUE(TeleportGet(0)->v_dest == Vector(1000, 0, 37));
   PASS();

   TEST("teleports that do not work for players are skipped");
   setup_teleport()->v.spawnflags = SF_TRIGGER_NOCLIENTS;
   add_teleport(Vector(0, 0, 0), Vector(1, 1, 1), NULL);
   add_teleport(Vector(0, 0, 0), Vector(1, 1, 1), "missing");
   TeleportsFind();
   ASSERT_PTR_NULL(TeleportGet(0));
   PASS();

   return 0;
}

static int test_masters(void)
{
   TEST("teleport that can be locked is skipped");
   edict_t *pent = setup_teleport();
   edict_t *pOther = add_teleport(Vector(0, 0, 0), Vector(1, 1, 1), "dest");
   TeleportAddMaster(pent, "ms");
   mock_set_classname(add_destination("ms", Vector(0, 0, 0)), "multisource");
   TeleportsFind();
   ASSERT_TRUE(TeleportGet(0)->pEdict == pOther);
   ASSERT_PTR_NULL(TeleportGet(1));
   PASS();

   TEST("master that does not exist is ignored");
   pent = setup_teleport();
   TeleportAddMaster(pent, "ms");
   TeleportAddMaster(pent, "");
   ASSERT_INT(num_masters, 1);
   TeleportsFind();
   ASSERT_PTR_NOT_NULL(TeleportGet(0));
   PASS();

   TEST("number of masters is limited");
   for (int i = 0; i < MAX_TELEPORTS + 5; i++)
      TeleportAddMaster(pent, "ms");
   ASSERT_INT(num_masters, MAX_TELEPORTS);
   PASS();

   return 0;
}

static int test_geometry(void)
{
   TEST("touching and going through");
   edict_t *pent = setup_teleport();
   TeleportsFind();
   const teleport_t &teleport = *TeleportGet(0);
   ASSERT_TRUE(TeleportTouches(teleport, Vector(132, 0, 36), human_hull));
   ASSERT_TRUE(TeleportTouches(teleport, Vector(90, 0, 36), human_hull));
   ASSERT_FALSE(TeleportTouches(teleport, Vector(80, 0, 36), human_hull));
   ASSERT_TRUE(TeleportTouches(teleport, Vector(132, 0, 130), human_hull));
   ASSERT_FALSE(TeleportTouches(teleport, Vector(132, 0, 130), head_hull));
   ASSERT_TRUE(TeleportIsOnWay(teleport, Vector(0, 0, 36), Vector(300, 0, 36), human_hull));
   ASSERT_FALSE(TeleportIsOnWay(teleport, Vector(0, 0, 36), Vector(0, 300, 36), human_hull));
   // boxes of the way and teleport overlap
   ASSERT_FALSE(TeleportIsOnWay(teleport, Vector(0, 0, 36), Vector(170, 300, 36), human_hull));
   PASS();

   TEST("way is blocked unless it ends in the teleport");
   ASSERT_TRUE(TeleportBlocksWay(Vector(0, 0, 36), Vector(300, 0, 36), human_hull));
   ASSERT_FALSE(TeleportBlocksWay(Vector(0, 0, 36), Vector(132, 0, 36), human_hull));
   ASSERT_FALSE(TeleportBlocksWay(Vector(0, 0, 36), Vector(0, 300, 36), human_hull));
   PASS();

   TEST("teleport that was turned off or removed");
   pent->v.solid = SOLID_NOT;
   ASSERT_FALSE(TeleportTouches(teleport, Vector(132, 0, 36), human_hull));
   pent->v.solid = SOLID_TRIGGER;
   pent->free = TRUE;
   ASSERT_FALSE(TeleportBlocksWay(Vector(0, 0, 36), Vector(300, 0, 36), human_hull));
   pent->free = FALSE;
   PASS();

   TEST("entity slot used by something else");
   mock_set_classname(pent, "weapon_rpg");
   ASSERT_FALSE(TeleportTouches(teleport, Vector(132, 0, 36), human_hull));
   PASS();

   return 0;
}

static int test_check(void)
{
   TEST("bot continues from the destination");
   bot_t &bot = setup_bot();
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   bot.pEdict->v.origin = Vector(95, 0, 36);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   bot.f_waypoint_time = 90;
   bot.pEdict->v.origin = Vector(1000, 0, 37);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   ASSERT_TRUE(bot.v_prev_waypoint_origin == Vector(1000, 0, 37));
   ASSERT_TRUE(bot.v_prev_origin == Vector(1000, 0, 37));
   ASSERT_INT(bot.waypoint_goal, 1);
   ASSERT_INT(bot.prev_waypoint_index[0], -1);
   ASSERT_FLOAT(bot.f_waypoint_time, 100.0f);
   ASSERT_INT(num_interrupts, 1);
   ASSERT_INT(bot.stats.teleports, 1);
   PASS();

   TEST("stays there on next frame");
   BotCheckTeleport(bot);
   ASSERT_INT(num_interrupts, 1);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();

   TEST("accidental teleport uses the same waypoint");
   setup_bot();
   bot.curr_waypoint_index = 2;
   BotCheckTeleport(bot);
   bot.pEdict->v.origin = Vector(1000, 0, 37);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();

   TEST("destination without waypoint");
   setup_bot();
   BotCheckTeleport(bot);
   bot.pEdict->v.origin = Vector(1000, 500, 37);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   PASS();

   TEST("waypoint without path is skipped");
   setup_bot();
   path_to[0] = -1;
   add_waypoint(Vector(140, 0, 36), W_FL_TELEPORT, -1);
   add_waypoint(Vector(120, 0, 36), W_FL_TELEPORT, 1);
   for (int i = 0; i < 2; i++)
   {
      // going to the first one, or to somewhere else
      bot.b_last_origin_known = FALSE;
      bot.pEdict->v.origin = Vector(90, 0, 36);
      BotCheckTeleport(bot);
      bot.curr_waypoint_index = i ? 2 : 0;
      bot.pEdict->v.origin = Vector(1000, 0, 37);
      BotCheckTeleport(bot);
      ASSERT_INT(bot.curr_waypoint_index, 1);
   }
   PASS();

   TEST("deleted waypoint is not used");
   setup_bot();
   waypoints[0].flags |= W_FL_DELETED;
   BotCheckTeleport(bot);
   bot.pEdict->v.origin = Vector(1000, 0, 37);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, -1);
   PASS();

   TEST("what bot was doing is interrupted");
   setup_bot();
   bot.f_tripmine_deploy_end = 101;
   bot.f_enemy_hidden_time = 100;
   bot.f_handgrenade_give_up_time = 101;
   bot.f_ladder_jump_time = 100;
   bot.pLiftControl = bot.pEdict;
   bot.b_use_button = bot.b_use_health_station = bot.b_use_HEV_station = TRUE;
   bot.pBotPickupItem = bot.pEdict;
   BotCheckTeleport(bot);
   ASSERT_TRUE(bot.b_use_button);
   bot.pEdict->v.origin = Vector(1000, 0, 37);
   BotCheckTeleport(bot);
   ASSERT_INT(num_interrupts, 1);
   ASSERT_FLOAT(bot.f_tripmine_deploy_end, 100.0f);
   ASSERT_FLOAT(bot.f_enemy_hidden_time, 0.0f);
   ASSERT_FLOAT(bot.f_handgrenade_give_up_time, 100.0f);
   ASSERT_FLOAT(bot.v_handgrenade_target.x, 1500.0f);
   ASSERT_FLOAT(bot.f_ladder_jump_time, -1.0f);
   ASSERT_PTR_NULL(bot.pLiftControl);
   ASSERT_FALSE(bot.b_use_button || bot.b_use_health_station || bot.b_use_HEV_station);
   ASSERT_PTR_NULL(bot.pBotPickupItem);
   PASS();

   TEST("destinations above each other");
   setup_bot();
   add_destination("up", Vector(1000, 0, 500));
   add_teleport(Vector(100, 200, 0), Vector(164, 264, 100), "up");
   TeleportsFind();
   add_waypoint(Vector(132, 232, 36), W_FL_TELEPORT, 4);
   add_waypoint(Vector(1000, 0, 536), 0, -1);
   for (int i = 0; i < 2; i++)
   {
      // going to either of them, or to somewhere else
      for (int j = 0; j < 3; j++)
      {
         bot.b_last_origin_known = FALSE;
         bot.pEdict->v.origin = Vector(90, 100, 36);
         BotCheckTeleport(bot);
         bot.curr_waypoint_index = (j == 0) ? 0 : (j == 1) ? 3 : 2;
         bot.pEdict->v.origin = Vector(1000, 0, i ? 537 : 37);
         BotCheckTeleport(bot);
         ASSERT_INT(bot.curr_waypoint_index, i ? 4 : 1);
      }
   }
   PASS();

   TEST("short teleport");
   setup_bot();
   add_destination("near", Vector(20, 0, 0));
   {
      edict_t *pent = TeleportGet(0)->pEdict;
      pent->v.target = to_string("near");
      TeleportsFind();
   }
   waypoints[1].origin = Vector(20, 0, 36);
   bot.pEdict->v.origin = Vector(84, 0, 36);
   bot.pEdict->v.velocity = Vector(300, 0, 0);
   BotCheckTeleport(bot);
   bot.pEdict->v.origin = Vector(20, 0, 37);
   bot.pEdict->v.velocity = Vector(0, 0, 0);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();

   TEST("ducked bot ends up lower");
   bot.curr_waypoint_index = 0;
   bot.pEdict->v.origin = Vector(84, 0, 18);
   BotCheckTeleport(bot);
   bot.pEdict->v.origin = Vector(20, 0, 19);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, 1);
   PASS();

   TEST("walking over the destination is not teleport");
   bot.curr_waypoint_index = 0;
   bot.f_frame_time = 0.1f;
   for (int i = 0; i < 6; i++)
   {
      bot.b_last_origin_known = (i > 0);
      bot.pEdict->v.origin = Vector(-60 + i * 30, 0, 36);
      bot.pEdict->v.velocity = Vector(300, 0, 0);
      BotCheckTeleport(bot);
      ASSERT_INT(bot.curr_waypoint_index, 0);
   }
   PASS();

   TEST("fastest possible bot was not teleported");
   setup_bot();
   bot.f_frame_time = 0.05f;
   BotCheckTeleport(bot);
   bot.pEdict->v.origin = Vector(90 + 122, 122, 36 + 122);
   bot.pEdict->v.velocity = Vector(2000, 2000, 2000);
   BotCheckTeleport(bot);
   ASSERT_INT(bot.curr_waypoint_index, 0);
   ASSERT_INT(num_interrupts, 0);
   PASS();

   return 0;
}

static int test_avoid(void)
{
   TEST("teleport that did not work is avoided for some time");
   bot_t &bot = setup_bot();
   ASSERT_TRUE(BotIsUsingTeleport(bot));
   ASSERT_FALSE(BotIsAvoidingTeleport(bot, 0));
   BotGiveUpTeleport(bot);
   ASSERT_TRUE(BotIsAvoidingTeleport(bot, 0));
   ASSERT_FALSE(BotIsAvoidingTeleport(bot, 2));
   ASSERT_INT(bot.stats.teleports_failed, 1);
   gpGlobals->time += TELEPORT_AVOID_TIME + 1;
   ASSERT_FALSE(BotIsAvoidingTeleport(bot, 0));
   PASS();

   TEST("other waypoints are not avoided");
   setup_bot();
   bot.curr_waypoint_index = 2;
   ASSERT_FALSE(BotIsUsingTeleport(bot));
   BotGiveUpTeleport(bot);
   ASSERT_INT(bot.teleport_avoided, -1);
   ASSERT_INT(bot.stats.teleports_failed, 0);
   bot.curr_waypoint_index = -1;
   ASSERT_FALSE(BotIsUsingTeleport(bot));
   PASS();

   return 0;
}

int main()
{
   int fail = 0;

   printf("=== bot_teleport tests ===\n");

   fail |= test_find();
   fail |= test_masters();
   fail |= test_geometry();
   fail |= test_check();
   fail |= test_avoid();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail;
}
