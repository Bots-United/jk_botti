//
// JK_Botti - be more human!
//
// bot_stats.cpp
//

#include <string.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "bot_trace.h"
#include "bot_stats.h"

#define STATS_MAX_FRAME_TIME 1.0f     // bot was not thinking between frames
#define STATS_MAX_SPEED      3500.0f  // faster movement is teleporting


// Called on every frame when bot is alive.
void BotStatsThink(bot_t &pBot)
{
   bot_stats_t &stats = pBot.stats;
   const Vector v_origin = pBot.pEdict->v.origin;
   const float time = gpGlobals->time - stats.f_last_time;

   if (stats.b_last_known && time > 0.0f && time <= STATS_MAX_FRAME_TIME)
   {
      const float distance = (v_origin - stats.v_last_origin).Length();

      stats.f_alive += time;

      if (distance <= STATS_MAX_SPEED * time)
         stats.f_distance += distance;

      if (pBot.pBotEnemy != NULL)
         stats.f_enemy += time;
      else if (pBot.curr_waypoint_index == -1)
         stats.f_no_waypoint += time;

      if (pBot.b_on_ladder)
         stats.f_ladder += time;

      if (pBot.b_in_water)
         stats.f_water += time;
   }

   stats.v_last_origin = v_origin;
   stats.f_last_time = gpGlobals->time;
   stats.b_last_known = TRUE;
}


void BotStatsFormat(const bot_t &pBot, char *buf, size_t bufsize)
{
   const bot_stats_t &stats = pBot.stats;

   safevoid_snprintf(buf, bufsize,
      "stats: skill=%d alive=%.1f dist=%.0f nowpt=%.1f enemy=%.1f ladder=%.1f water=%.1f navto=%d stuck=%d items=%d "
      "jumps=%d jumpfail=%d combatjumps=%d lifts=%d liftfail=%d teleports=%d teleportfail=%d "
      "drops=%d dropfail=%d runjumps=%d runjumpfail=%d",
      pBot.bot_skill + 1, stats.f_alive, stats.f_distance, stats.f_no_waypoint, stats.f_enemy, stats.f_ladder,
      stats.f_water, stats.nav_timeouts, stats.stuck, stats.items, stats.jumps, stats.jumps_failed, stats.combat_jumps,
      stats.lifts, stats.lifts_failed, stats.teleports, stats.teleports_failed, stats.drops, stats.drops_failed,
      stats.runjumps, stats.runjumps_failed);
}


// Write statistics to the server log and start from zero, bot can leave after the map has already ended.
void BotStatsLog(bot_t &pBot)
{
   char msg[BOT_STATS_LINE_LEN];

   if (bot_trace_level > BOT_TRACE_OFF && pBot.stats.f_alive > 0.0f)
   {
      BotStatsFormat(pBot, msg, sizeof(msg));
      BotTraceLog(pBot, msg);
   }

   memset(&pBot.stats, 0, sizeof(pBot.stats));
}


void BotStatsLogAll(void)
{
   for (int i = 0; i < 32; i++)
      if (bots[i].is_used)
         BotStatsLog(bots[i]);
}
