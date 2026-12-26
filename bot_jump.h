//
// JK_Botti - be more human!
//
// bot_jump.h
//

#ifndef BOT_JUMP_H
#define BOT_JUMP_H

// Long jump in PM_Jump() sets both speeds, sv_maxspeed and sv_gravity do not change them.
#define LONGJUMP_SPEED     560.0f
#define LONGJUMP_UP_SPEED  299.33f  // sqrt(2 * 800 * 56)
#define LONGJUMP_MAX_PITCH 45.0f    // looking down makes the jump shorter

// Normal jump. Released secondary attack of gauss is fired after it in the same frame.
#define JUMP_UP_SPEED      268.33f  // sqrt(2 * 800 * 45)
#define FALL_HURT_SPEED    580.0f   // faster landing hurts

// How much lower can the floor be, so that landing after a normal jump does not hurt?
static inline float JumpSafeHeight(float gravity)
{
   return (FALL_HURT_SPEED * FALL_HURT_SPEED - JUMP_UP_SPEED * JUMP_UP_SPEED) / (2.0f * gravity);
}

// Recoil of gauss is 5 times the damage, which is 200 * charge / 1.5s in multiplayer.
#define GAUSS_MIN_CHARGE   0.5f
#define GAUSS_MAX_CHARGE   1.5f
#define GAUSS_MAX_KICK     1000.0f

#define MAX_JUMP_LINKS     1024  // of each type

// Bot runs over the launch place without stopping, and steers in the air.
static inline qboolean JumpHasStraightRun(const jump_link_t &link)
{
   return link.type == JUMP_LINK_DROP || link.type == JUMP_LINK_RUNJUMP;
}

void JumpLinksReset(void);
qboolean JumpLinksThink(double end_time);
void JumpLinksShow(edict_t *pPlayer, int waypoint);

float JumpFlightTime(float up_speed, float height);
qboolean JumpFallHurts(const Vector &v_start, const Vector &v_velocity, int hull, edict_t *pSkip);
qboolean JumpFindLanding(const Vector &v_start, const Vector &v_velocity, IGNORE_MONSTERS igmon, edict_t *pSkip, Vector &v_land, qboolean must_stay = FALSE);
qboolean JumpFlightIsClear(const Vector &v_start, const Vector &v_velocity, float time, IGNORE_MONSTERS igmon, edict_t *pSkip);

qboolean BotWantsRouteLongjump(bot_t &pBot);
int BotJumpSelectRoute(bot_t &pBot, int next_waypoint);
qboolean BotFollowJumpLink(bot_t &pBot, qboolean did_shoot);
void BotStopJump(bot_t &pBot);
void BotInterruptJump(bot_t &pBot);
void BotDieInJump(bot_t &pBot);

qboolean BotCombatJump(bot_t &pBot);

// Bot has to get there on the ground and be able to stop at the edge.
inline qboolean BotIsGoingToJumpLaunch(const bot_t &pBot)
{
   return pBot.pBotEnemy == NULL && pBot.waypoint_goal == pBot.jump_goal &&
          pBot.curr_waypoint_index != -1 && pBot.curr_waypoint_index == pBot.jump_launch_waypoint;
}

// Bot looks to the direction of the jump and not at enemy.
inline qboolean BotIsTurningForCombatJump(const bot_t &pBot)
{
   return pBot.jump_state == JUMP_RUN_UP && pBot.jump_link.src < 0;
}

#endif // BOT_JUMP_H
