//
// JK_Botti - be more human!
//
// bot_lift.h
//

#ifndef BOT_LIFT_H
#define BOT_LIFT_H

#define SF_DOOR_USE_ONLY   256

void LiftsReset(void);
void LiftAdd(edict_t *pent, const Vector &v_low, const Vector &v_high);
void LiftAddManagerTarget(edict_t *pManager, const char *target);

qboolean LiftIsLift(edict_t *pent);
qboolean LiftIsControl(edict_t *pent);
qboolean LiftCanRideDown(edict_t *pent);

qboolean BotIsAvoidingLift(const bot_t &pBot, int lift_end);
qboolean BotIsUsingLift(const bot_t &pBot);
qboolean BotIsOnLiftAtWaypoint(const bot_t &pBot);
qboolean BotUseLiftRoute(bot_t &pBot, qboolean did_shoot);

// Waiting for a lift or riding it, other movement would take the bot off.
inline qboolean BotIsHoldingForLift(const bot_t &pBot)
{
   return pBot.f_lift_hold_time > 0 && pBot.f_lift_hold_time == gpGlobals->time;
}

#endif // BOT_LIFT_H
