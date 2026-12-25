//
// JK_Botti - tests for bot_stats.cpp
//
// test_bot_stats.cpp
//

#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>

#include "../bot_stats.cpp"

#include "engine_mock.h"
#include "test_common.h"

static char log_buf[2048];
static int log_count = 0;

static void capture_log(ALERT_TYPE atype, char *szFmt, ...)
{
   if (atype != at_logged)
      return;

   va_list ap;
   va_start(ap, szFmt);
   vsnprintf(log_buf, sizeof(log_buf), szFmt, ap);
   va_end(ap);
   log_count++;
}

static bot_t &setup_bot(void)
{
   mock_reset();
   g_engfuncs.pfnAlertMessage = capture_log;
   gpGlobals->time = 100;
   log_count = 0;
   log_buf[0] = 0;
   bot_trace_level = BOT_TRACE_LOG;

   bot_t &bot = bots[0];
   bot.is_used = TRUE;
   bot.need_to_initialize = TRUE;
   bot.pEdict = mock_alloc_edict();
   bot.pEdict->v.netname = (string_t)(long)"tester";
   bot.bot_skill = 2;
   bot.curr_waypoint_index = 0;
   return bot;
}

static void think(bot_t &bot, float time, float distance)
{
   gpGlobals->time += time;
   bot.pEdict->v.origin.x += distance;
   BotStatsThink(bot);
}

static int test_time_and_distance(void)
{
   TEST("time and distance");
   bot_t &bot = setup_bot();
   think(bot, 0, 0);
   ASSERT_FLOAT(bot.stats.f_alive, 0);
   for (int i = 0; i < 10; i++)
      think(bot, 0.1f, 30);
   ASSERT_FLOAT_NEAR(bot.stats.f_alive, 1.0f, 0.001f);
   ASSERT_FLOAT_NEAR(bot.stats.f_distance, 300.0f, 0.001f);
   ASSERT_FLOAT(bot.stats.f_no_waypoint, 0);
   PASS();

   TEST("teleporting, respawn and long pause are not movement");
   think(bot, 0.1f, 2000);
   ASSERT_FLOAT_NEAR(bot.stats.f_distance, 300.0f, 0.001f);
   BotStatsTeleported(bot);
   ASSERT_INT(bot.stats.teleports, 1);
   think(bot, 0.1f, 100);
   ASSERT_FLOAT_NEAR(bot.stats.f_distance, 300.0f, 0.001f);
   ASSERT_FLOAT_NEAR(bot.stats.f_alive, 1.1f, 0.001f);
   think(bot, 5.0f, 100);
   think(bot, 0.0f, 100);
   ASSERT_FLOAT_NEAR(bot.stats.f_distance, 300.0f, 0.001f);
   ASSERT_FLOAT_NEAR(bot.stats.f_alive, 1.1f, 0.001f);
   PASS();

   TEST("time by what bot is doing");
   setup_bot();
   think(bot, 0, 0);
   bot.b_on_ladder = TRUE;
   think(bot, 0.1f, 0);
   bot.b_on_ladder = FALSE;
   bot.b_in_water = TRUE;
   think(bot, 0.2f, 0);
   bot.b_in_water = FALSE;
   bot.curr_waypoint_index = -1;
   think(bot, 0.3f, 0);
   bot.pBotEnemy = bot.pEdict;
   think(bot, 0.4f, 0);
   ASSERT_FLOAT_NEAR(bot.stats.f_ladder, 0.1f, 0.001f);
   ASSERT_FLOAT_NEAR(bot.stats.f_water, 0.2f, 0.001f);
   ASSERT_FLOAT_NEAR(bot.stats.f_no_waypoint, 0.3f, 0.001f);
   ASSERT_FLOAT_NEAR(bot.stats.f_enemy, 0.4f, 0.001f);
   PASS();

   return 0;
}

static int test_events(void)
{
   TEST("navigation timeouts on successive frames are one");
   bot_t &bot = setup_bot();
   gpGlobals->time = 0.5f;
   for (int i = 0; i < 100; i++)
   {
      BotStatsNavTimeout(bot);
      gpGlobals->time += 0.1f;
   }
   ASSERT_INT(bot.stats.nav_timeouts, 1);
   gpGlobals->time += 5.0f;
   BotStatsNavTimeout(bot);
   ASSERT_INT(bot.stats.nav_timeouts, 2);
   PASS();

   TEST("stuck is counted once until bot gets away");
   bot.curr_waypoint_index = -1;
   for (int i = 0; i < 100; i++)
   {
      BotStatsStuck(bot);
      gpGlobals->time += 0.1f;
   }
   ASSERT_INT(bot.stats.stuck, 1);
   gpGlobals->time += 5.0f;
   BotStatsStuck(bot);
   ASSERT_INT(bot.stats.stuck, 2);
   PASS();

   TEST("weapon and its ammo are one item");
   BotStatsPickup(bot);
   BotStatsPickup(bot);
   ASSERT_INT(bot.stats.items, 1);
   gpGlobals->time += 0.1f;
   BotStatsPickup(bot);
   ASSERT_INT(bot.stats.items, 2);
   PASS();

   TEST("weapons given on spawn are not items");
   gpGlobals->time += 0.1f;
   bot.need_to_initialize = FALSE;
   BotStatsPickup(bot);
   ASSERT_INT(bot.stats.items, 2);
   PASS();

   return 0;
}

static int test_log(void)
{
   TEST("line has all values");
   bot_t &bot = setup_bot();
   bot_stats_t &stats = bot.stats;
   stats.f_alive = 61.25f;
   stats.f_distance = 12345.6f;
   stats.f_no_waypoint = 1.5f;
   stats.f_enemy = 2.5f;
   stats.f_ladder = 3.5f;
   stats.f_water = 4.5f;
   stats.nav_timeouts = 5;
   stats.stuck = 6;
   stats.items = 7;
   stats.jumps = 8;
   stats.jumps_failed = 9;
   stats.combat_jumps = 10;
   stats.lifts = 11;
   stats.lifts_failed = 12;
   stats.teleports = 13;
   stats.teleports_failed = 14;
   stats.drops = 15;
   stats.drops_failed = 16;
   stats.runjumps = 17;
   stats.runjumps_failed = 18;
   const char *line = "stats: skill=3 alive=61.2 dist=12346 nowpt=1.5 enemy=2.5 ladder=3.5 water=4.5 navto=5 stuck=6 "
      "items=7 jumps=8 jumpfail=9 combatjumps=10 lifts=11 liftfail=12 teleports=13 teleportfail=14 "
      "drops=15 dropfail=16 runjumps=17 runjumpfail=18";
   char buf[BOT_STATS_LINE_LEN];
   BotStatsFormat(bot, buf, sizeof(buf));
   ASSERT_STR(buf, line);
   PASS();

   TEST("large values fit to the line");
   {
      bot_t &other = bots[1];
      other = bot;
      bot_stats_t &big = other.stats;
      big.f_alive = big.f_no_waypoint = big.f_enemy = big.f_ladder = big.f_water = 99999.0f;
      big.f_distance = 99999999.0f;
      big.nav_timeouts = big.stuck = big.items = big.jumps = big.jumps_failed = big.combat_jumps = 99999;
      big.lifts = big.lifts_failed = big.teleports = big.teleports_failed = big.drops = big.drops_failed = big.runjumps = big.runjumps_failed = 99999;
      BotStatsFormat(other, buf, sizeof(buf));
      ASSERT_PTR_NOT_NULL(strstr(buf, " runjumpfail=99999"));
      memset(&other, 0, sizeof(other));
   }
   PASS();

   TEST("written once with each bot, also when bot leaves after map end");
   bots[2].is_used = TRUE;   // has not been alive
   bots[2].pEdict = mock_alloc_edict();
   bots[3].stats.f_alive = 10;   // left earlier
   BotStatsLogAll();
   ASSERT_INT(log_count, 1);
   ASSERT_PTR_NOT_NULL(strstr(log_buf, "\"tester<"));
   ASSERT_PTR_NOT_NULL(strstr(log_buf, line));
   BotStatsLog(bot);
   ASSERT_INT(log_count, 1);
   ASSERT_FLOAT(stats.f_alive, 0);
   ASSERT_FALSE(stats.b_last_known);
   PASS();

   TEST("not written without tracing, goes to log also with bot say");
   stats.f_alive = 10;
   bot_trace_level = BOT_TRACE_OFF;
   BotStatsLog(bot);
   ASSERT_INT(log_count, 1);
   stats.f_alive = 10;
   bot_trace_level = BOT_TRACE_SAY;
   BotStatsLog(bot);
   ASSERT_INT(log_count, 2);
   ASSERT_PTR_NOT_NULL(strstr(log_buf, " runjumpfail=0\""));
   PASS();

   return 0;
}

int main(void)
{
   int fail = 0;

   printf("=== bot_stats tests ===\n");
   fail |= test_time_and_distance();
   fail |= test_events();
   fail |= test_log();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail;
}
