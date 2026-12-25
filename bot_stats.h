//
// JK_Botti - be more human!
//
// bot_stats.h
//
// How well bots move around the map, for comparing versions of the bot. Kills are in the server log.
//

#ifndef BOT_STATS_H
#define BOT_STATS_H

#define BOT_STATS_LINE_LEN 384

void BotStatsThink(bot_t &pBot);
void BotStatsFormat(const bot_t &pBot, char *buf, size_t bufsize);
void BotStatsLog(bot_t &pBot);
void BotStatsLogAll(void);

// Navigation can time out on every frame until bot finds a new waypoint, count these as one.
inline void BotStatsNavTimeout(bot_t &pBot)
{
   if (pBot.stats.nav_timeouts == 0 || pBot.stats.f_nav_timeout_time + 1.0f < gpGlobals->time)
      pBot.stats.nav_timeouts++;

   pBot.stats.f_nav_timeout_time = gpGlobals->time;
}

// Same for bot that does not get away from the place.
inline void BotStatsStuck(bot_t &pBot)
{
   if (pBot.stats.stuck == 0 || pBot.stats.f_stuck_time + 1.0f < gpGlobals->time)
      pBot.stats.stuck++;

   pBot.stats.f_stuck_time = gpGlobals->time;
}

// Weapon and its ammo are different messages. Weapons that are given on spawn come before bot starts to think.
inline void BotStatsPickup(bot_t &pBot)
{
   if (!pBot.need_to_initialize || (pBot.stats.items > 0 && pBot.stats.f_item_time == gpGlobals->time))
      return;

   pBot.stats.items++;
   pBot.stats.f_item_time = gpGlobals->time;
}

inline void BotStatsTeleported(bot_t &pBot)
{
   pBot.stats.teleports++;
   pBot.stats.b_last_known = FALSE;
}

#endif // BOT_STATS_H
