//
// JK_Botti - be more human!
//
// bot_teleport.cpp
//
// Teleports of the map (trigger_teleport) and bots going through them.
//

#include <string.h>
#include <math.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "bot_jump.h"
#include "bot_teleport.h"
#include "bot_trace.h"
#include "bot_stats.h"
#include "waypoint.h"

extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int num_waypoints;

#define MAX_TELEPORTS          128

#define SF_TRIGGER_NOCLIENTS   2

#define TELEPORT_MAX_SPEED     3500.0f  // sv_maxvelocity is 2000 for each axis
#define TELEPORT_DEST_RANGE    48.0f    // ducked player ends up 18 units lower
#define TELEPORT_AVOID_TIME    60.0f

typedef struct
{
   edict_t *pEdict;
   char name[64];
} teleport_master_t;

static teleport_t teleports[MAX_TELEPORTS];
static int num_teleports = 0;

static teleport_master_t masters[MAX_TELEPORTS];
static int num_masters = 0;


void TeleportsReset(void)
{
   num_teleports = 0;
   num_masters = 0;
}


// Name of the master is private to the game dll after spawn.
void TeleportAddMaster(edict_t *pent, const char *master)
{
   if (num_masters >= MAX_TELEPORTS || master[0] == 0)
      return;

   masters[num_masters].pEdict = pent;
   safe_strcopy(masters[num_masters].name, sizeof(masters[num_masters].name), master);
   num_masters++;
}


static qboolean TeleportHasMaster(const edict_t *pent)
{
   // game ignores masters that do not exist
   for (int i = 0; i < num_masters; i++)
      if (masters[i].pEdict == pent && !FNullEnt(UTIL_FindEntityByTargetname(NULL, masters[i].name)))
         return TRUE;

   return FALSE;
}


void TeleportsFind(void)
{
   edict_t *pent = NULL;

   num_teleports = 0;

   while (num_teleports < MAX_TELEPORTS && !FNullEnt(pent = UTIL_FindEntityByClassname(pent, "trigger_teleport")))
   {
      if ((pent->v.spawnflags & SF_TRIGGER_NOCLIENTS) || FStringNull(pent->v.target))
         continue;

      // other map logic can lock the teleport at any time, so routes cannot depend on it
      if (TeleportHasMaster(pent))
         continue;

      // game uses the first one
      edict_t *pTarget = UTIL_FindEntityByTargetname(NULL, STRING(pent->v.target));
      if (FNullEnt(pTarget))
         continue;

      teleport_t &teleport = teleports[num_teleports++];

      teleport.pEdict = pent;
      teleport.v_dest = pTarget->v.origin + Vector(0, 0, 36 + 1);
   }
}


const teleport_t *TeleportGet(int index)
{
   return (index >= 0 && index < num_teleports) ? &teleports[index] : NULL;
}


// Is some part of the way inside the teleport?
qboolean TeleportIsOnWay(const teleport_t &teleport, const Vector &v_src, const Vector &v_dest, int hull)
{
   edict_t *pent = teleport.pEdict;

   // map logic can remove entities
   if (FNullEnt(pent) || pent->free || pent->v.solid == SOLID_NOT || !FIsClassname(pent, "trigger_teleport"))
      return FALSE;

   const Vector v_size(16, 16, (hull == head_hull) ? 18 : 36);

   for (int i = 0; i < 3; i++)
      if (fmaxf(v_src[i], v_dest[i]) + v_size[i] < pent->v.absmin[i] || fminf(v_src[i], v_dest[i]) - v_size[i] > pent->v.absmax[i])
         return FALSE;

   // brush does not have to be a box
   TraceResult tr;
   g_engfuncs.pfnTraceModel(v_src, v_dest, hull, pent, &tr);

   return tr.fStartSolid || tr.flFraction < 1.0f;
}


qboolean TeleportTouches(const teleport_t &teleport, const Vector &v_origin, int hull)
{
   return TeleportIsOnWay(teleport, v_origin, v_origin, hull);
}


// Would player end up in some other place when walking to v_dest?
qboolean TeleportBlocksWay(const Vector &v_src, const Vector &v_dest, int hull)
{
   for (int i = 0; i < num_teleports; i++)
      if (TeleportIsOnWay(teleports[i], v_src, v_dest, hull) && !TeleportTouches(teleports[i], v_dest, hull))
         return TRUE;

   return FALSE;
}


static qboolean TeleportIsDestination(const teleport_t &teleport, const Vector &v_origin)
{
   return (teleport.v_dest - v_origin).Length() < TELEPORT_DEST_RANGE;
}


// Does teleport at the waypoint move player to this place?
static qboolean TeleportWaypointLeadsTo(int index, const Vector &v_origin)
{
   const int hull = (waypoints[index].flags & W_FL_CROUCH) ? head_hull : human_hull;

   if ((waypoints[index].flags & W_FL_DELETED) || !(waypoints[index].flags & W_FL_TELEPORT))
      return FALSE;

   for (int i = 0; i < num_teleports; i++)
      if (TeleportIsDestination(teleports[i], v_origin) && TeleportTouches(teleports[i], waypoints[index].origin, hull))
         return TRUE;

   return FALSE;
}


// Find waypoint at the other end of the teleport that moved the bot.
static int BotFindTeleportArrival(const bot_t &pBot)
{
   int path_index = -1;
   int arrival = -1;

   // the one that bot was going to is not always the one that it touched
   if (BotIsUsingTeleport(pBot) && TeleportWaypointLeadsTo(pBot.curr_waypoint_index, pBot.pEdict->v.origin))
      arrival = WaypointFindPath(path_index, pBot.curr_waypoint_index);

   // paths can be removed with commands
   for (int i = 0; i < num_waypoints && arrival == -1; i++)
   {
      path_index = -1;
      if (TeleportWaypointLeadsTo(i, pBot.pEdict->v.origin))
         arrival = WaypointFindPath(path_index, i);
   }

   return arrival;
}


// Has bot moved more since the last frame than it can by itself?
static qboolean BotWasTeleported(const bot_t &pBot)
{
   const entvars_t &v = pBot.pEdict->v;
   const float distance = (v.origin - pBot.v_last_origin).Length();
   const float speed = fmaxf(pBot.v_last_velocity.Length(), v.velocity.Length());

   if (distance > 64.0f + TELEPORT_MAX_SPEED * pBot.f_frame_time)
      return TRUE;

   if (distance <= 32.0f + 2.0f * speed * pBot.f_frame_time)
      return FALSE;

   for (int i = 0; i < num_teleports; i++)
      if (TeleportIsDestination(teleports[i], v.origin))
         return TRUE;

   return FALSE;
}


// Notice when bot was moved to other place, and continue from there.
void BotCheckTeleport(bot_t &pBot)
{
   const Vector v_origin = pBot.pEdict->v.origin;
   const qboolean teleported = pBot.b_last_origin_known && BotWasTeleported(pBot);

   pBot.v_last_origin = v_origin;
   pBot.v_last_velocity = pBot.pEdict->v.velocity;
   pBot.b_last_origin_known = TRUE;

   if (!teleported)
      return;

   int arrival = BotFindTeleportArrival(pBot);

   BotTrace(pBot, "teleport: from=%d to=%d goal=%d", pBot.curr_waypoint_index, arrival, pBot.waypoint_goal);

   BotStatsTeleported(pBot);

   // everything that was going on at the old place
   BotInterruptJump(pBot);
   pBot.f_ladder_jump_time = -1.0f;
   if (pBot.f_tripmine_deploy_end > 0)
      pBot.f_tripmine_deploy_end = gpGlobals->time;
   pBot.f_enemy_hidden_time = 0;
   pBot.f_handgrenade_give_up_time = gpGlobals->time;
   // when the pin is already pulled
   pBot.v_handgrenade_target = v_origin + UTIL_AnglesToForward(Vector(0, pBot.pEdict->v.v_angle.y, 0)) * 500.0f;
   pBot.pLiftControl = NULL;
   pBot.pBotPickupItem = NULL;
   pBot.b_use_button = FALSE;
   pBot.b_use_health_station = FALSE;
   pBot.b_use_HEV_station = FALSE;

   for (int i = 0; i < 5; i++)
      pBot.prev_waypoint_index[i] = -1;

   // nearest waypoint is searched if this place is not known
   pBot.curr_waypoint_index = arrival;
   if (arrival != -1)
      pBot.v_prev_waypoint_origin = v_origin;

   pBot.f_waypoint_time = gpGlobals->time;
   pBot.prev_waypoint_distance = 0;
   pBot.v_prev_origin = v_origin;
}


qboolean BotIsUsingTeleport(const bot_t &pBot)
{
   return pBot.curr_waypoint_index != -1 && (waypoints[pBot.curr_waypoint_index].flags & W_FL_TELEPORT) != 0;
}


// Teleport does not work, or bot cannot get to it.
void BotGiveUpTeleport(bot_t &pBot)
{
   if (!BotIsUsingTeleport(pBot))
      return;

   BotTrace(pBot, "teleport: give up wpt=%d", pBot.curr_waypoint_index);

   pBot.stats.teleports_failed++;
   pBot.teleport_avoided = pBot.curr_waypoint_index;
   pBot.f_teleport_avoid_time = gpGlobals->time + TELEPORT_AVOID_TIME;
}


qboolean BotIsAvoidingTeleport(const bot_t &pBot, int index)
{
   return pBot.teleport_avoided == index && pBot.f_teleport_avoid_time > gpGlobals->time;
}
