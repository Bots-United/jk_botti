//
// JK_Botti - be more human!
//
// bot_teleport.h
//

#ifndef BOT_TELEPORT_H
#define BOT_TELEPORT_H

typedef struct
{
   edict_t *pEdict;
   Vector v_dest;        // origin of player after teleport
} teleport_t;

void TeleportsReset(void);
void TeleportAddMaster(edict_t *pent, const char *master);
void TeleportsFind(void);
const teleport_t *TeleportGet(int index);

qboolean TeleportTouches(const teleport_t &teleport, const Vector &v_origin, int hull);
qboolean TeleportIsOnWay(const teleport_t &teleport, const Vector &v_src, const Vector &v_dest, int hull);
qboolean TeleportBlocksWay(const Vector &v_src, const Vector &v_dest, int hull);

void BotCheckTeleport(bot_t &pBot);
void BotGiveUpTeleport(bot_t &pBot);
qboolean BotIsUsingTeleport(const bot_t &pBot);
qboolean BotIsAvoidingTeleport(const bot_t &pBot, int index);

#endif // BOT_TELEPORT_H
