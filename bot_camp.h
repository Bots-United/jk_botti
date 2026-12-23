//
// JK_Botti - be more human!
//
// bot_camp.h
//

#ifndef BOT_CAMP_H
#define BOT_CAMP_H

void CampSpotsReset(void);
void CampSpotsThink(double end_time);

qboolean BotFindCampGoal(bot_t &pBot);
void BotStartCamping(bot_t &pBot);
void BotStopCamping(bot_t &pBot, const char *reason);
qboolean BotCamp(bot_t &pBot, qboolean did_shoot);
int BotSnipingWeaponIndex(bot_t &pBot);

inline qboolean BotIsCamping(const bot_t &pBot)
{
   return pBot.camp_type != WPT_GOAL_NONE;
}

inline qboolean BotIsArrivingToCampPlace(const bot_t &pBot)
{
   return (pBot.wpt_goal_type == WPT_GOAL_SNIPE || pBot.wpt_goal_type == WPT_GOAL_CAMP) &&
      pBot.waypoint_goal != -1 && pBot.curr_waypoint_index == pBot.waypoint_goal;
}

inline qboolean BotIsHoldingCampPlace(const bot_t &pBot)
{
   return BotIsCamping(pBot) && pBot.b_camp_in_place;
}

#endif // BOT_CAMP_H
