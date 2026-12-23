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

#define MAX_JUMP_LINKS     1024

void JumpLinksReset(void);
void JumpLinksThink(double end_time);

float JumpFlightTime(float up_speed, float height);
qboolean JumpFlightIsClear(const Vector &v_start, const Vector &v_velocity, float time, IGNORE_MONSTERS igmon, edict_t *pSkip);

int BotJumpSelectRoute(bot_t &pBot, int next_waypoint);
qboolean BotFollowJumpLink(bot_t &pBot, qboolean did_shoot);
void BotStopJump(bot_t &pBot);

#endif // BOT_JUMP_H
