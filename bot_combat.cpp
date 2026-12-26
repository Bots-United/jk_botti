//
// JK_Botti - be more human!
//
// bot_combat.cpp
//

#define BOTCOMBAT

#include <string.h>

#include <malloc.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "bot_weapons.h"
#include "bot_skill.h"
#include "waypoint.h"
#include "bot_sound.h"
#include "bot_trace.h"
#include "bot_jump.h"
#include "bot_camp.h"
#include "bot_lift.h"
#include "bot_teleport.h"
#include "player.h"

extern bot_weapon_t weapon_defs[MAX_WEAPONS];
extern qboolean b_observer_mode;
extern qboolean is_team_play;
extern bot_t bots[32];
extern qboolean checked_teamplay;
extern int num_logos;
extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int submod_id;
extern qboolean b_botdontshoot;
extern int bot_shoot_breakables;

char g_team_list[TEAMPLAY_TEAMLISTLENGTH];
char g_team_names[MAX_TEAMS][MAX_TEAMNAME_LENGTH];
int g_team_scores[MAX_TEAMS];
int g_num_teams = 0;
qboolean g_team_limit = FALSE;

typedef struct select_list_s
{
   struct select_list_s *next;
   qboolean use_primary, use_secondary;
   int percent_start, percent_end, select_index;
} select_list_t;


//
static qboolean BotAimsAtSomething (bot_t &pBot)
{
   if(!pBot.pBotEnemy)
      return FALSE;

   qboolean visible = FPredictedVisible(pBot);

   return(visible);
}


// speeds of aim filter are degrees per frame of this length, skill settings are tuned for it
#define AIM_FRAME_TIME (1.0f / 30.0f)


//
static void BotPointGun(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // this function purpose is to make the bot move its crosshair to the direction
   // where it wants to look. There is some kind of filtering for the view, to make
   // it human-like.

   // speed kept from earlier frames would grow without limit with settings outside of these
   float turn_skill = fminf(fmaxf(skill_settings[pBot.bot_skill].turn_skill, 0.0f), 7.0f);
   float updown_turn_ration = fmaxf(skill_settings[pBot.bot_skill].updown_turn_ration, 1.0f);
   float frame_time = AIM_FRAME_TIME / fmaxf(skill_settings[pBot.bot_skill].turn_slowness, 0.1f);
   float speed; // speed : 0.1 - 1.3

   // if bot is aiming at something, aim fast, else take our time...
   if (BotIsTurningForCombatJump(pBot))
      speed = 0.7 + (turn_skill - 1) / 10; // fast aim
   else if(BotAimsAtSomething (pBot))
   {
      float custom = 1.0;

      // customized aim speed with weapons
      bot_weapon_select_t * pSelect = GetWeaponSelect(pBot.current_weapon.iId);
      if(pSelect)
         custom = (pSelect->aim_speed <= 1.0 && pSelect->aim_speed >= 0.0) ? pSelect->aim_speed : 1.0;

      speed = (0.5 * custom + 0.2) + (turn_skill - 1) / (10 * (1.0 - custom) + 10);
   }
   else if(pBot.curr_waypoint_index != -1 || !FNullEnt(pBot.pBotPickupItem))
      speed = 0.5 + (turn_skill - 1) / 15; // medium aim
   else
      speed = 0.2 + (turn_skill - 1) / 20; // slow aim

   // thanks Tobias "Killaruna" Heimann and Johannes "@$3.1415rin" Lampel for this one
   double decay = pow(speed / 2, frame_time * 20);

   // longer frame than filter is made for would make the aim swing over the target
   const float frames = pBot.f_frame_time / AIM_FRAME_TIME;
   const int num_steps = (frames > 1.01f) ? (int)ceilf(frames - 0.01f) : 1;
   const float step = frames / num_steps;

   // part of the change of speed that happens in this step
   const double kept = decay * (frame_time * 20);
   const double change = (1 - pow(kept, step)) / (1 - kept);

   for (int i = 0; i < num_steps; i++)
   {
      Vector v_deviation = UTIL_WrapAngles (Vector (pEdict->v.idealpitch, pEdict->v.ideal_yaw, 0) - pEdict->v.v_angle);

      float yaw_speed = (pEdict->v.yaw_speed * decay
                         + speed * v_deviation.y * (1 - decay))
                        * frame_time * 20;
      float pitch_speed = (pEdict->v.pitch_speed * decay
                           + speed * v_deviation.x * (1 - decay))
                          * frame_time * 20;

      // influence of y movement on x axis, based on skill (less influence than x on y since it's
      // easier and more natural for the bot to "move its mouse" horizontally than vertically)
      if (pitch_speed > 0)
         pitch_speed += yaw_speed / (updown_turn_ration * (1 + turn_skill));
      else
         pitch_speed -= yaw_speed / (updown_turn_ration * (1 + turn_skill));

      // influence of x movement on y axis, based on skill
      if (yaw_speed > 0)
         yaw_speed += pitch_speed / (1 + turn_skill);
      else
         yaw_speed -= pitch_speed / (1 + turn_skill);

      pEdict->v.yaw_speed = pEdict->v.yaw_speed * (1 - change) + yaw_speed * change;
      pEdict->v.pitch_speed = pEdict->v.pitch_speed * (1 - change) + pitch_speed * change;

      // move the aim cursor
      pEdict->v.v_angle = UTIL_WrapAngles (pEdict->v.v_angle + Vector (pEdict->v.pitch_speed, pEdict->v.yaw_speed, 0) * step);
   }

   // set the body angles to point the gun correctly
   pEdict->v.angles.x = UTIL_WrapAngle (-pEdict->v.v_angle.x / 3);
   pEdict->v.angles.y = UTIL_WrapAngle (pEdict->v.v_angle.y);
   pEdict->v.angles.z = 0;
}


// Called before g_engfuncs.pfnRunPlayerMove
void BotAimPre( bot_t &pBot )
{
   // make bot aim and turn
   BotPointGun(pBot); // update and save this bot's view angles

   // wrap angles that were not wrapped in pointgun
   pBot.pEdict->v.idealpitch = UTIL_WrapAngle(pBot.pEdict->v.idealpitch);
   pBot.pEdict->v.ideal_yaw = UTIL_WrapAngle(pBot.pEdict->v.ideal_yaw);

   // special aiming angle for mp5 grenade
   if(pBot.b_set_special_shoot_angle)
   {
      float old_angle = pBot.pEdict->v.v_angle.x;

      pBot.pEdict->v.v_angle.x = pBot.f_special_shoot_angle;
      pBot.pEdict->v.angles.x = UTIL_WrapAngle (-pBot.pEdict->v.v_angle.x / 3);

      pBot.f_special_shoot_angle = old_angle;
   }
}


// Called after g_engfuncs.pfnRunPlayerMove
void BotAimPost( bot_t &pBot )
{
   // special aiming angle for mp5 grenade
   if(pBot.b_set_special_shoot_angle)
   {
      pBot.pEdict->v.v_angle.x = pBot.f_special_shoot_angle;
      pBot.pEdict->v.angles.x = UTIL_WrapAngle (-pBot.pEdict->v.v_angle.x / 3);

      pBot.b_set_special_shoot_angle = FALSE;
      pBot.f_special_shoot_angle = 0.0;
   }

   // special case for m249
   if(pBot.current_weapon.iId == GEARBOX_WEAPON_M249)
   {
      if((pBot.pEdict->v.flags & FL_DUCKING) == FL_DUCKING)
         pBot.f_recoil /= 4;
   }
   // special case for eagle
   else if(pBot.current_weapon.iId == GEARBOX_WEAPON_EAGLE)
   {
      if(pBot.eagle_secondary_state != 0)
         pBot.f_recoil /= 15;
   }

   // add any recoil left to punch angle now
   pBot.pEdict->v.punchangle.x += pBot.f_recoil;

   pBot.f_recoil = 0;
}


// flavour xy axis over z on finding closest enemy
static Vector GetModifiedEnemyDistance(bot_t &pBot, const Vector & distance)
{
   return( Vector(distance.x, distance.y, distance.z * skill_settings[pBot.bot_skill].updown_turn_ration) );
}


//
static void BotResetReactionTime(bot_t &pBot, qboolean have_slow_reaction = FALSE)
{
   float delay_min = skill_settings[pBot.bot_skill].react_delay_min;
   float delay_max = skill_settings[pBot.bot_skill].react_delay_max;

   float react_delay = RANDOM_FLOAT2(delay_min, delay_max);

   if(have_slow_reaction)
      react_delay *= 4;

   pBot.f_reaction_target_time = gpGlobals->time + react_delay;

   pBot.f_next_find_visible_sound_enemy_time = gpGlobals->time + 0.2f;
}


// called in clientdisconnect
void free_posdata_list(int idx)
{
   posdata_free_list(players[idx].posdata_mem, POSDATA_SIZE, &players[idx].position_latest, &players[idx].position_oldest);
}


static posdata_t *get_posdata_slot(int idx)
{
   return posdata_get_slot(players[idx].posdata_mem, POSDATA_SIZE, gpGlobals->time,
                           &players[idx].position_latest, &players[idx].position_oldest);
}


//
static void add_next_posdata(int idx, edict_t *pEdict)
{
   posdata_t * new_latest = get_posdata_slot(idx);

   JKASSERT(new_latest == NULL);
   if(new_latest == NULL)
      return;

   posdata_link_as_latest(&players[idx].position_latest, &players[idx].position_oldest, new_latest);

   players[idx].position_latest->origin = pEdict->v.origin;
   players[idx].position_latest->velocity = pEdict->v.basevelocity + pEdict->v.velocity;

   players[idx].position_latest->was_alive = !!IsAlive(pEdict);
   players[idx].position_latest->ducking = (pEdict->v.flags & FL_DUCKING) == FL_DUCKING;

   players[idx].position_latest->time = gpGlobals->time;
}


// remove data older than max + 100ms
static void timetrim_posdata(int idx)
{
   if(!players[idx].position_oldest)
      return;

   // max + 100ms
   // max is maximum by skill + max randomness added in GetPredictedPlayerPosition()
   float cutoff_time = gpGlobals->time - (skill_settings[4].ping_emu_latency + 0.1);

   posdata_timetrim(&players[idx].position_latest, &players[idx].position_oldest, cutoff_time);
}


// called every PlayerPostThink
void GatherPlayerData(edict_t * pEdict)
{
   int idx = -1;

   if(!FNullEnt(pEdict) && !FBitSet(pEdict->v.flags, FL_PROXY))
      idx = ENTINDEX(pEdict) - 1;

   if(idx < 0 || idx >= gpGlobals->maxClients)
      return;

   add_next_posdata(idx, pEdict);
   timetrim_posdata(idx);
}


//
static Vector AddPredictionVelocityVaritation(bot_t &pBot, const Vector & velocity)
{
   if(velocity.x == 0 && velocity.y == 0)
      return velocity;

   float maxvar = (1.0 + skill_settings[pBot.bot_skill].ping_emu_speed_varitation);
   float minvar = (1.0 - skill_settings[pBot.bot_skill].ping_emu_speed_varitation);

#if 0
   Vector2D flat = Vector2D(velocity.x, velocity.y);

   flat = flat.Normalize() * (flat.Length() * RANDOM_FLOAT2(minvar, maxvar));

   return Vector(flat.x, flat.y, velocity.z);
#else
   return velocity.Normalize() * (velocity.Length() * RANDOM_FLOAT2(minvar, maxvar));
#endif
}

//
static Vector AddPredictionPositionVaritation(bot_t &pBot)
{
   Vector v_rnd_angles;

   v_rnd_angles.x = UTIL_WrapAngle(RANDOM_FLOAT2(-90, 90));
   v_rnd_angles.y = UTIL_WrapAngle(RANDOM_FLOAT2(-180, 180));
   v_rnd_angles.z = 0;

   return UTIL_AnglesToForward(v_rnd_angles) * skill_settings[pBot.bot_skill].ping_emu_position_varitation;
}


// Prevent bots from shooting at on ground when aiming on falling player that hits ground (Z axis fixup only)
static Vector TracePredictedMovement(bot_t &pBot, edict_t *pPlayer, const Vector &v_src, const Vector &cv_velocity, float time, qboolean ducking, qboolean without_velocity)
{
   if(without_velocity)
      return(v_src);

   Vector v_dest, v_velocity;

   v_velocity = AddPredictionVelocityVaritation(pBot, cv_velocity);
   v_dest = v_src + v_velocity * time + AddPredictionPositionVaritation(pBot);

   TraceResult tr;
   UTIL_TraceHull( v_src, v_dest, ignore_monsters, (ducking) ? head_hull : human_hull, pPlayer ? pPlayer->v.pContainingEntity : NULL, &tr);

   if(!tr.fStartSolid && tr.flFraction < 1.0f)
      v_dest.z = tr.vecEndPos.z;

   return(v_dest);
}


// used instead of using pBotEnemy->v.origin in aim code.
//  if bot's aim lags behind moving target increase value of AHEAD_MULTIPLIER.
#define AHEAD_MULTIPLIER 1.5

static int GetPredictedPlayerPosition_FindTimeSlots(bot_t &pBot, edict_t *pPlayer, float time, posdata_t *&newer, posdata_t *&older, Vector &exact_result, qboolean without_velocity)
{
   if(FNullEnt(pPlayer))
      return -1;

   int idx = ENTINDEX(pPlayer) - 1;
   if(idx < 0 || idx >= gpGlobals->maxClients || !players[idx].position_latest || !players[idx].position_oldest)
      return 0;

   // find position data slots that are around 'time'
   newer = players[idx].position_latest;
   older = 0;
   while(newer)
   {
      if(newer->time > time)
      {
         if(newer->older == newer)
            break;

         //this is too new for us.. proceed
         newer = newer->older;
         continue;
      }
      if(newer->time == time)
      {
         exact_result = TracePredictedMovement(pBot, pPlayer, newer->origin, newer->velocity, fabs(gpGlobals->time - newer->time) * AHEAD_MULTIPLIER, newer->ducking, without_velocity);
         return 1;
      }

      //this time is older than previous..
      older = newer;
      newer = older->newer;
      break;
   }

   return 2;
}

static qboolean GetPredictedPlayerPosition_HandleMissingData(bot_t &pBot, edict_t *pPlayer, float time, posdata_t *&newer, posdata_t *&older, posdata_t &newertmp, Vector &result, qboolean without_velocity)
{
   int idx = ENTINDEX(pPlayer) - 1;

   if(!older)
   {
      result = TracePredictedMovement(pBot, pPlayer, players[idx].position_oldest->origin, players[idx].position_oldest->velocity, fabs(gpGlobals->time - players[idx].position_oldest->time) * AHEAD_MULTIPLIER, players[idx].position_oldest->ducking, without_velocity);
      return TRUE;
   }

   if(!newer)
   {
      memset(&newertmp, 0, sizeof(newertmp));

      newertmp.origin = pPlayer->v.origin;
      newertmp.velocity = pPlayer->v.basevelocity + pPlayer->v.velocity;
      newertmp.time = gpGlobals->time;
      newertmp.was_alive = !!IsAlive(pPlayer);
      newertmp.ducking = (pPlayer->v.flags & FL_DUCKING) == FL_DUCKING;

      newer = &newertmp;
   }

   // Don't mix dead data with alive data.
   // When one sample is dead and other alive (target just died or respawned),
   // use the dead/last-known position instead of the new spawn location.
   // This prevents unnatural aim snaps to potentially non-visible respawn
   // locations -- a respawned target is effectively a new entity.
   if(!newer->was_alive && older->was_alive)
   {
      result = TracePredictedMovement(pBot, pPlayer, newer->origin, newer->velocity, fabs(gpGlobals->time - newer->time) * AHEAD_MULTIPLIER, newer->ducking, without_velocity);
      return TRUE;
   }
   if(!older->was_alive && newer->was_alive)
   {
      result = TracePredictedMovement(pBot, pPlayer, older->origin, older->velocity, fabs(gpGlobals->time - older->time) * AHEAD_MULTIPLIER, older->ducking, without_velocity);
      return TRUE;
   }

   return FALSE;
}

static Vector GetPredictedPlayerPosition_Interpolate(bot_t &pBot, edict_t *pPlayer, posdata_t *newer, posdata_t *older, float time, qboolean without_velocity)
{
   float newer_diff = fabs(newer->time - time);
   float older_diff = fabs(older->time - time);
   float total_diff = newer_diff + older_diff;

   if(total_diff <= 0.0)
   {
      // zero div would crash server..
      // zero diff means that both data are from same time
      return(TracePredictedMovement(pBot, pPlayer, newer->origin, newer->velocity, fabs(gpGlobals->time - newer->time) * AHEAD_MULTIPLIER, newer->ducking, without_velocity));
   }

   // make weighted average
   Vector pred_origin = (older_diff/total_diff) * newer->origin + (newer_diff/total_diff) * older->origin;
   Vector pred_velocity;
   if(!without_velocity)
      pred_velocity = (older_diff/total_diff) * newer->velocity + (newer_diff/total_diff) * older->velocity;

   // use old origin and use old velocity to predict current position
   return(TracePredictedMovement(pBot, pPlayer, pred_origin, pred_velocity, fabs(gpGlobals->time - time) * AHEAD_MULTIPLIER, newer->ducking, without_velocity));
}

static Vector GetPredictedPlayerPosition(bot_t &pBot, edict_t * pPlayer, qboolean without_velocity = FALSE)
{
   posdata_t * newer;
   posdata_t * older;
   posdata_t newertmp;
   Vector result;

   // get prediction time based on bot skill
   float time = gpGlobals->time - skill_settings[pBot.bot_skill].ping_emu_latency;

   int slot_result = GetPredictedPlayerPosition_FindTimeSlots(pBot, pPlayer, time, newer, older, result, without_velocity);
   if(slot_result == -1)
      return(Vector(0,0,0));
   if(slot_result == 0)
      return(UTIL_GetOrigin(pPlayer));
   if(slot_result == 1)
      return(result);

   if(GetPredictedPlayerPosition_HandleMissingData(pBot, pPlayer, time, newer, older, newertmp, result, without_velocity))
      return(result);

   return(GetPredictedPlayerPosition_Interpolate(pBot, pPlayer, newer, older, time, without_velocity));
}


//
qboolean FPredictedVisible(bot_t &pBot)
{
   if(!pBot.pBotEnemy)
      return(FALSE);

   Vector v_enemy = GetPredictedPlayerPosition(pBot, pBot.pBotEnemy, TRUE); //only get position

   return(FVisibleEnemy(v_enemy, pBot.pEdict, pBot.pBotEnemy));
}


#if 0
//
static qboolean GetPredictedIsAlive(edict_t * pPlayer, float time)
{
   posdata_t * newer;
   int idx;

   idx = ENTINDEX(pPlayer) - 1;
   if(idx < 0 || idx >= gpGlobals->maxClients || !players[idx].position_latest || !players[idx].position_oldest)
      return(!!IsAlive(pPlayer));

   // find position data slots that are around 'time'
   newer = players[idx].position_latest;
   while(newer)
   {
      if(newer->time > time)
      {
         if(newer->older == newer)
            break;

         //this is too new for us.. proceed
         newer = newer->older;
         continue;
      }
      if(newer->time == time)
      {
         return(newer->was_alive);
      }

      //this time is older than previous..
      newer = newer->newer;
      break;
   }

   if(!newer)
   {
      return(!!IsAlive(pPlayer));
   }

   return(newer->was_alive);
}


//
static qboolean HaveSameModels(edict_t * pEnt1, edict_t * pEnt2)
{
   char *infobuffer;
   char model_name1[32];
   char model_name2[32];

   infobuffer = GET_INFOKEYBUFFER( pEnt1 );
   *model_name1=0; strncat(model_name1, INFOKEY_VALUE (infobuffer, "model"), sizeof(model_name1));

   infobuffer = GET_INFOKEYBUFFER( pEnt2 );
   *model_name2=0; strncat(model_name2, INFOKEY_VALUE (infobuffer, "model"), sizeof(model_name2));

   return(!stricmp(model_name1, model_name2));
}
#endif


//
static qboolean FCanShootInHead(edict_t * pEdict, edict_t * pTarget, const Vector & v_dest)
{
   if(!FIsClassname("player", pTarget))
      return FALSE;

   float neg = pTarget->v.view_ofs.z >= 2.0f ? 2.0f : 0.0f;

   // first check for if head is visible
   if(!FVisible( pTarget->v.origin + (pTarget->v.view_ofs - Vector(0,0,neg)), pEdict, pTarget ))
      return FALSE;

   // check center/feet
   if(!FVisible( pTarget->v.origin, pEdict, pTarget ))
      if(!FVisible( pTarget->v.origin - (pTarget->v.view_ofs - Vector(0,0,neg)), pEdict, pTarget ))
         return TRUE; //only head visible

   float distance = (v_dest - pEdict->v.origin).Length();

   Vector2D triangle;

   triangle.x = distance;
   triangle.y = pTarget->v.view_ofs.z - neg;

   if(fcos(deg2rad(12.5)) < (distance / triangle.Length()))
      return FALSE; //greater angle, smaller cosine

   return TRUE;
}


qboolean AreTeamMates(edict_t * pOther, edict_t * pEdict)
{
   // is team play enabled?
   if (is_team_play)
   {
      char other_model[MAX_TEAMNAME_LENGTH];
      char edict_model[MAX_TEAMNAME_LENGTH];

      return(!stricmp(UTIL_GetTeam(pOther, other_model, sizeof(other_model)), UTIL_GetTeam(pEdict, edict_model, sizeof(edict_model))));
   }

   return FALSE;
}


//
static edict_t *BotFindEnemyNearestToPoint(bot_t &pBot, const Vector &v_point, float radius, Vector *v_found)
{
   edict_t *pBotEdict = pBot.pEdict;

   float nearestdistance = radius;
   edict_t * pNearestEnemy = NULL;
   Vector v_nearestorigin = Vector(0,0,0);

   // search the world for players...
   for (int i = 1; i <= gpGlobals->maxClients; i++)
   {
      Vector v_player;
      edict_t *pPlayer = INDEXENT(i);

      // skip invalid players and skip self (i.e. this bot)
      if ((pPlayer) && (!pPlayer->free) && (pPlayer != pBotEdict) && !FBitSet(pPlayer->v.flags, FL_PROXY))
      {
         if ((b_observer_mode) && !(FBitSet(pPlayer->v.flags, FL_FAKECLIENT) || FBitSet(pPlayer->v.flags, FL_THIRDPARTYBOT)))
            continue;

         // check first.. since this is very fast check
         Vector v_origin = pPlayer->v.origin;
         float distance = (v_origin - v_point).Length();
         if (distance > nearestdistance)
            continue;

         // skip this player if not alive (i.e. dead or dying)
         if (!IsAlive(pPlayer))
            continue;

         // skip this player if respawned lately
         float time_since_respawn = UTIL_GetTimeSinceRespawn(pPlayer);
         if(time_since_respawn != -1.0 && time_since_respawn < skill_settings[pBot.bot_skill].respawn_react_delay)
            continue;

         // skip this player if facing wall
         if(IsPlayerChatProtected(pPlayer))
            continue;

         // don't target teammates
         if(AreTeamMates(pPlayer, pBotEdict))
            continue;

         // see if bot can't see the player...
         if (!FVisible( v_point, pPlayer, pBotEdict ))
            continue;

         nearestdistance = distance;
         pNearestEnemy = pPlayer;
         v_nearestorigin = v_origin;
      }
   }

   if(nearestdistance <= radius)
   {
      if(v_found)
         *v_found = v_nearestorigin;

      return(pNearestEnemy);
   }

   return(NULL);
}


// called on every think frame
void BotUpdateHearingSensitivity(bot_t &pBot)
{
   if (pBot.pBotEnemy != NULL)
   {
      // have enemy, use best hearing sensitivity for all
      pBot.f_current_hearing_sensitivity = skill_settings[BEST_BOT_LEVEL].hearing_sensitivity;
      return;
   }

   // reduce from best to worst in 3 sec
   pBot.f_current_hearing_sensitivity -= (skill_settings[BEST_BOT_LEVEL].hearing_sensitivity - skill_settings[WORST_BOT_LEVEL].hearing_sensitivity) * pBot.f_frame_time / 3;
   if (pBot.f_current_hearing_sensitivity < skill_settings[pBot.bot_skill].hearing_sensitivity)
      pBot.f_current_hearing_sensitivity = skill_settings[pBot.bot_skill].hearing_sensitivity;
}


//
float BotGetHearingSensitivity(const bot_t &pBot)
{
   if(pBot.f_current_hearing_sensitivity < skill_settings[pBot.bot_skill].hearing_sensitivity)
      return skill_settings[pBot.bot_skill].hearing_sensitivity;
   return pBot.f_current_hearing_sensitivity;
}


//
static edict_t *BotFindVisibleSoundEnemy( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   int iSound;
   CSound *pCurrentSound;
   float mindistance;
   edict_t *pMinDistanceEdict = NULL;

   mindistance = 99999.0;

   // walk through active sound linked list
   for(iSound = CSoundEnt::ActiveList(); iSound != SOUNDLIST_EMPTY; iSound = pCurrentSound->m_iNext)
   {
      pCurrentSound = CSoundEnt::SoundPointerForIndex( iSound );

      if(!pCurrentSound)
         break;

      // ignore sounds created by bot itself
      if(pCurrentSound->m_iBotOwner == (&pBot - &bots[0]))
         continue;

      // is sound too far away? (bot cannot hear; keep 1x range for 360-degree visual snapping)
      float s_distance = (pCurrentSound->m_vecOrigin - pEdict->v.origin).Length();
      if(s_distance > pCurrentSound->m_iVolume * BotGetHearingSensitivity(pBot))
         continue;

      // more distant than what we got already?
      float distance = (pCurrentSound->m_vecOrigin - pEdict->v.origin).Length();
      if (distance >= mindistance)
         continue;

      // any enemy near sound?
      Vector v_enemy = Vector(0,0,0);
      edict_t * pNewEnemy = BotFindEnemyNearestToPoint(pBot, pCurrentSound->m_vecOrigin, 512.0, &v_enemy);
      if(FNullEnt(pNewEnemy))
         continue;

      // is enemy visible?
      if (!FVisible( v_enemy, pEdict, pNewEnemy ))
         continue;

      mindistance = distance;
      pMinDistanceEdict = pNewEnemy;
   }

   return pMinDistanceEdict;
}


//
void BotRemoveEnemy( bot_t &pBot, qboolean b_keep_tracking, const char *reason )
{
   edict_t *pEdict = pBot.pEdict;

   //JKASSERT(pBot.pBotEnemy == NULL);

   // track enemy?
   if(pBot.pBotEnemy != NULL && b_keep_tracking)
   {
      BotSetTrackSoundGoal(pBot, -1, pBot.pBotEnemy);

      if(BotUpdateTrackSoundGoal(pBot) && pBot.waypoint_goal == -1)
      {
         int waypoint = WaypointFindNearest(pBot.pTrackSoundEdict, 1024);

         //if(pBot.waypoint_goal != waypoint)
         //   UTIL_ConsolePrintf("[%s] Couldn't find sound to track, using edict-wpt: %d -> %d", pBot.name, pBot.waypoint_goal, waypoint);

         pBot.waypoint_goal = waypoint;
      }
   }

   if (b_keep_tracking)
      BotTrace(pBot, "elost (%s) trk=%d", reason, pBot.waypoint_goal);
   else
      BotTrace(pBot, "elost (%s)", reason);

   // don't have an enemy anymore so null out the pointer...
   pBot.pBotEnemy = NULL;

   // reset reactions
   BotResetReactionTime(pBot);
   pBot.f_next_find_visible_sound_enemy_time = gpGlobals->time + 0.2f;

   // update bot waypoint after combat
   if (!BotIsUsingLift(pBot) && !BotIsUsingTeleport(pBot))
      BotSetWaypoint(pBot, WaypointFindNearest(pEdict, 1024));
}


//#define DEBUG_ENEMY_SELECT 1
#if DEBUG_ENEMY_SELECT
static char g_debug_enemy_info[1024];
static const char *g_debug_enemy_type = "";
#endif


// Early exit if b_botdontshoot; clears enemy, presses reload
static qboolean BotFindEnemyCheckDontShoot(bot_t &pBot)
{
   if (!b_botdontshoot)
      return FALSE;

   edict_t *pEdict = pBot.pEdict;

   pBot.f_bot_see_enemy_time = -1;  // so we won't keep reloading
   pBot.v_bot_see_enemy_origin = Vector(-99999,-99999,-99999);

   pEdict->v.button |= IN_RELOAD;  // press reload button

   if (pBot.pBotEnemy != NULL)
      BotRemoveEnemy(pBot, FALSE, "dontshoot");

   return TRUE;
}


// how long bot stays on ladder to shoot the same breakable
#define LADDER_BREAKABLE_TIME 10.0f

// how far up or down along the ladder bot notices a breakable
#define LADDER_BREAKABLE_DISTANCE 40.0f

static qboolean BotFindEnemyMaintainCurrent_CheckValidity(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // if the enemy is dead?
   // if the enemy is chat protected?
   // is the enemy dead?, assume bot killed it
   qboolean chatprot = FALSE;
   if (!IsAlive(pBot.pBotEnemy) || TRUE == (chatprot = IsPlayerChatProtected(pBot.pBotEnemy)))
   {
      // the enemy is dead, jump for joy about 10% of the time (jump would throw bot off the ladder)
      if (!chatprot && RANDOM_LONG2(1, 100) <= 10 && !pBot.b_on_ladder)
         pEdict->v.button |= IN_JUMP;

      // don't have an enemy anymore so null out the pointer...
      BotRemoveEnemy(pBot, FALSE, chatprot ? "chat_protected" : "enemy_dead");

      // level look
      pEdict->v.idealpitch = 0;

      return FALSE;
   }

   return TRUE;
}

// Bot stays on ladder to shoot a breakable, so do that only when it blocks the path.
static qboolean BotShootsOnlyPathBreakables(const bot_t &pBot)
{
   return bot_shoot_breakables == 2 || (bot_shoot_breakables == 1 && pBot.b_on_ladder);
}

static int BotFindEnemyMaintainCurrent_StickyBreakable(bot_t &pBot)
{
   // mode 2: sticky breakable targeting — keep targeting a path-blocking
   // breakable as long as bot hasn't moved too far away from it
   if (BotShootsOnlyPathBreakables(pBot) && UTIL_LookupBreakable(pBot.pBotEnemy))
   {
      edict_t *pEdict = pBot.pEdict;
      Vector v_origin = UTIL_GetOriginWithExtent(pBot, pBot.pBotEnemy);
      float dist = (pEdict->v.origin - v_origin).Length();

      // does it break at all?
      if (pBot.b_on_ladder && pBot.f_enemy_found_time + LADDER_BREAKABLE_TIME < gpGlobals->time)
      {
         BotRemoveEnemy(pBot, FALSE, "breakable_slow");
         BotJumpOffLadder(pBot);

         return 1; // do not find it again before bot is off the ladder
      }

      if (dist < (pBot.b_on_ladder ? 150 : 500) && !v_origin.is_zero_vector() &&
          FVisible( v_origin, pEdict, pBot.pBotEnemy ))
      {
         // face the breakable
         Vector v_enemy = v_origin - pEdict->v.origin;
         Vector bot_angles = UTIL_VecToAngles( v_enemy );

         pEdict->v.ideal_yaw = bot_angles.y;

         BotFixIdealYaw(pEdict);

         pBot.f_bot_see_enemy_time = gpGlobals->time;
         pBot.v_bot_see_enemy_origin = v_origin;

         return 1; // keep targeting this breakable
      }

      // too far or not visible, drop it
      BotRemoveEnemy(pBot, FALSE, "breakable_lost");
      pEdict->v.idealpitch = 0;

      return -1;
   }

   return 0;
}

static qboolean BotFindEnemyMaintainCurrent_TrackVisibility(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // non-breakable enemy visibility tracking
   Vector vecPredEnemy = UTIL_AdjustOriginWithExtent(pBot, GetPredictedPlayerPosition(pBot, pBot.pBotEnemy), pBot.pBotEnemy);

   Vector vecEnd = vecPredEnemy;
   if(FCanShootInHead(pEdict, pBot.pBotEnemy, vecPredEnemy))
      vecEnd += pBot.pBotEnemy->v.view_ofs;

   if( FInViewCone( vecEnd, pEdict ) && FVisibleEnemy( vecEnd, pEdict, pBot.pBotEnemy ))
   {
      // face the enemy
      Vector v_enemy = vecPredEnemy - pEdict->v.origin;
      Vector bot_angles = UTIL_VecToAngles( v_enemy );

      pEdict->v.ideal_yaw = bot_angles.y;

      BotFixIdealYaw(pEdict);

      // keep track of when we last saw an enemy
      pBot.f_bot_see_enemy_time = gpGlobals->time;
      pBot.v_bot_see_enemy_origin = UTIL_GetOrigin(pBot.pBotEnemy);

      return TRUE; // don't change pBot.pBotEnemy
   }

   // enemy has gone out of bot's line of sight
   if( pBot.f_bot_see_enemy_time > 0 && pBot.f_bot_see_enemy_time + 0.5 >= gpGlobals->time)
   {
      const qboolean is_hidden = FInViewCone(vecEnd, pEdict);

      // enemy that ran past the bot did not hide
      if (is_hidden)
         pBot.f_enemy_hidden_time = gpGlobals->time;

      // start sound tracking
      char vis_reason[80];
      BotTraceFormat(vis_reason, sizeof(vis_reason),
         "oos/%s p=%.0f,%.0f,%.0f e=%.0f,%.0f,%.0f",
         is_hidden ? "blk" : "vcone",
         pEdict->v.origin.x, pEdict->v.origin.y, pEdict->v.origin.z,
         pBot.pBotEnemy->v.origin.x, pBot.pBotEnemy->v.origin.y, pBot.pBotEnemy->v.origin.z);
      BotRemoveEnemy(pBot, TRUE, vis_reason);
   }
   else
   {
      // bot has looked elsewhere for a while, too late for tracking
      BotRemoveEnemy(pBot, FALSE, "oos_late");
   }

   // level look
   pEdict->v.idealpitch = 0;

   return FALSE;
}

// Validate existing enemy (dead/chat-protected, sticky breakable mode, visibility tracking).
// Returns TRUE if enemy still valid, or new one is not wanted yet (caller returns)
static qboolean BotFindEnemyMaintainCurrent(bot_t &pBot)
{
   if (pBot.pBotEnemy == NULL)
      return FALSE;

   // enemy is still alive
   if (!BotFindEnemyMaintainCurrent_CheckValidity(pBot))
      return FALSE;

   int breakable_result = BotFindEnemyMaintainCurrent_StickyBreakable(pBot);
   if (breakable_result == 1)
      return TRUE;
   if (breakable_result == -1)
      return FALSE;

   return BotFindEnemyMaintainCurrent_TrackVisibility(pBot);
}


static qboolean CanBreakableBeShot(const edict_t *pBreakable)
{
   return (int)pBreakable->v.takedamage != DAMAGE_NO && pBreakable->v.solid != SOLID_NOT && pBreakable->v.deadflag != DEAD_DEAD &&
          pBreakable->v.health > 0 && pBreakable->v.health <= 8000;  // skip breakables with large health
}

static qboolean IsBreakableTarget(edict_t *pEntity)
{
   return !FNullEnt(pEntity) && UTIL_LookupBreakable(pEntity) != NULL && CanBreakableBeShot(pEntity);
}

// Can bots break this to get through? Does not change when bot reloads or looks elsewhere.
qboolean BotCanShootBreakable(edict_t *pEntity)
{
   return bot_shoot_breakables != 0 && !b_botdontshoot && IsBreakableTarget(pEntity);
}

// Does bot shoot this breakable when it blocks the path?
qboolean BotShootsBreakable(bot_t &pBot, edict_t *pEntity)
{
   return BotCanShootBreakable(pEntity) &&
          !BotIsLeavingWater(pBot) && BotLooksForEnemies(pBot) && BotWeaponCanAttack(pBot, FALSE);
}

static qboolean BotFindEnemySearchBreakables_IsValidCandidate(bot_t &pBot, breakable_list_t *pBreakable, float nearestdistance, float &distance, Vector &v_origin)
{
   if (FNullEnt(pBreakable->pEdict) || !pBreakable->material_breakable || !CanBreakableBeShot(pBreakable->pEdict))
      return FALSE;

   v_origin = UTIL_GetOriginWithExtent(pBot, pBreakable->pEdict);

   // 0,0,0 is considered invalid
   if(v_origin.is_zero_vector())
      return FALSE;

   edict_t *pEdict = pBot.pEdict;
   distance = GetModifiedEnemyDistance(pBot, v_origin - pEdict->v.origin).Length();
   if (distance >= nearestdistance)
      return FALSE;

   // see if bot can't see ...
   if (!(FInViewCone( v_origin, pEdict ) && FVisible( v_origin, pEdict, pBreakable->pEdict )))
      return FALSE;

   return TRUE;
}

static void BotFindEnemySearchBreakables_CheckAndUpdate(bot_t &pBot, breakable_list_t *pBreakable, float distance, const Vector &v_origin, edict_t *&pNewEnemy, Vector &v_newenemy, float &nearestdistance)
{
   nearestdistance = distance;
   pNewEnemy = pBreakable->pEdict;
   v_newenemy = v_origin;

#if DEBUG_ENEMY_SELECT
   g_debug_enemy_type = "breakable";
   snprintf(g_debug_enemy_info, sizeof(g_debug_enemy_info), "%s[or:e-%.1f:%.1f:%.1f, or:o-%.1f:%.1f:%.1f, mins-%.1f:%.1f:%.1f, maxs-%.1f:%.1f:%.1f, absmin-%.1f:%.1f:%.1f, size-%.1f:%.1f:%.1f, td-%.0f, s-%d, df-%d, h-%.0f]",
       g_debug_enemy_type, v_origin.x, v_origin.y, v_origin.z,
       UTIL_GetOrigin(pBreakable->pEdict).x, UTIL_GetOrigin(pBreakable->pEdict).y, UTIL_GetOrigin(pBreakable->pEdict).z,
       pBreakable->pEdict->v.mins.x, pBreakable->pEdict->v.mins.y, pBreakable->pEdict->v.mins.z,
       pBreakable->pEdict->v.maxs.x, pBreakable->pEdict->v.maxs.y, pBreakable->pEdict->v.maxs.z,
            pBreakable->pEdict->v.absmin.x, pBreakable->pEdict->v.absmin.y, pBreakable->pEdict->v.absmin.z,
       pBreakable->pEdict->v.size.x, pBreakable->pEdict->v.size.y, pBreakable->pEdict->v.size.z,
       pBreakable->pEdict->v.takedamage,
       pBreakable->pEdict->v.solid,
       pBreakable->pEdict->v.deadflag,
       pBreakable->pEdict->v.health
     );
   g_debug_enemy_type = g_debug_enemy_info;
#endif
}

// Mode 1: iterate func_breakables, update pNewEnemy/v_newenemy/nearestdistance
static void BotFindEnemySearchBreakables(bot_t &pBot, edict_t *&pNewEnemy, Vector &v_newenemy, float &nearestdistance)
{
   if (bot_shoot_breakables != 1 || BotShootsOnlyPathBreakables(pBot))
      return;

   // search func_breakables that we collected at map start (We need to collect in order to get the material value)
   breakable_list_t *pBreakable = NULL;
   while((pBreakable = UTIL_FindBreakable(pBreakable)) != NULL)
   {
      float distance;
      Vector v_origin;

      if (!BotFindEnemySearchBreakables_IsValidCandidate(pBot, pBreakable, nearestdistance, distance, v_origin))
         continue;

      BotFindEnemySearchBreakables_CheckAndUpdate(pBot, pBreakable, distance, v_origin, pNewEnemy, v_newenemy, nearestdistance);
   }
}


// Search monsters within 1000 units
static void BotFindEnemySearchMonsters(bot_t &pBot, edict_t *&pNewEnemy, Vector &v_newenemy, float &nearestdistance)
{
   edict_t *pEdict = pBot.pEdict;

   // search the world for monsters...
   edict_t *pMonster = NULL;
   while (!FNullEnt (pMonster = UTIL_FindEntityInSphere (pMonster, pEdict->v.origin, 1000)))
   {
      if (!(pMonster->v.flags & FL_MONSTER) || (int)pMonster->v.takedamage == DAMAGE_NO)
         continue; // discard anything that is not a monster

      if (!IsAlive (pMonster))
         continue; // discard dead or dying monsters

      // 0,0,0 is considered invalid
      if(pMonster->v.origin.is_zero_vector())
         continue;

      if (FIsClassname(pMonster, "hornet"))
         continue; // skip hornets

      if (FIsClassname(pMonster, "monster_snark"))
         continue; // skip snarks

      if (FIsClassname(pMonster, "monster_penguin"))
         continue; // skip penguins

      if (pMonster->v.health > 4000)
         continue; // skip monsters with large health

      float distance = GetModifiedEnemyDistance(pBot, UTIL_GetOriginWithExtent(pBot, pMonster) - pEdict->v.origin).Length();
      if (distance >= nearestdistance)
         continue;

      Vector vecEnd = pMonster->v.origin + pMonster->v.view_ofs;

      // see if bot can't see ...
      if (!(FInViewCone( vecEnd, pEdict ) && FVisibleEnemy( vecEnd, pEdict, pMonster )))
         continue;

      nearestdistance = distance;
      pNewEnemy = pMonster;
      v_newenemy = pMonster->v.origin;

#if DEBUG_ENEMY_SELECT
      g_debug_enemy_type = "monster";
      snprintf(g_debug_enemy_info, sizeof(g_debug_enemy_info), "%s[or:o-%.1f:%.1f:%.1f, or:g-%.1f:%.1f:%.1f, td-%.0f(%f), df-%d, h-%.0f, f-%d, s-%d]",
          g_debug_enemy_type,
          pMonster->v.origin.x, pMonster->v.origin.y, pMonster->v.origin.z,
          UTIL_GetOrigin(pMonster).x, UTIL_GetOrigin(pMonster).y, UTIL_GetOrigin(pMonster).z,
          pMonster->v.takedamage, pMonster->v.takedamage - (long long)pMonster->v.takedamage,
          pMonster->v.deadflag,
          pMonster->v.health,
          pMonster->v.flags,
          pMonster->v.solid
        );
      g_debug_enemy_type = g_debug_enemy_info;
#endif
   }
}


static qboolean BotFindEnemySearchPlayers_IsValidCandidate(bot_t &pBot, edict_t *pPlayer, float nearestdistance, float &distance)
{
   edict_t *pEdict = pBot.pEdict;

   // skip invalid players and skip self (i.e. this bot)
   if (!(pPlayer) || (pPlayer->free) || (pPlayer == pEdict) || FBitSet(pPlayer->v.flags, FL_PROXY))
      return FALSE;

   if ((b_observer_mode) && !(FBitSet(pPlayer->v.flags, FL_FAKECLIENT) || FBitSet(pPlayer->v.flags, FL_THIRDPARTYBOT)))
      return FALSE;

   // 0,0,0 is considered invalid
   if(pPlayer->v.origin.is_zero_vector())
      return FALSE;

   // skip this player if not alive (i.e. dead or dying)
   if (!IsAlive(pPlayer))
      return FALSE;

   // skip this player if facing wall
   if(IsPlayerChatProtected(pPlayer))
      return FALSE;

   // don't target teammates
   if(AreTeamMates(pPlayer, pEdict))
      return FALSE;

   distance = GetModifiedEnemyDistance(pBot, UTIL_GetOriginWithExtent(pBot, pPlayer) - pEdict->v.origin).Length();
   if (distance >= nearestdistance)
      return FALSE;

   // skip this player if respawned lately
   float time_since_respawn = UTIL_GetTimeSinceRespawn(pPlayer);
   if(time_since_respawn != -1.0 && time_since_respawn < skill_settings[pBot.bot_skill].respawn_react_delay)
      return FALSE;

   Vector vecEnd = GetGunPosition(pPlayer);

   // see if bot can't see the player...
   if (!(FInViewCone( vecEnd, pEdict ) && FVisibleEnemy( vecEnd, pEdict, pPlayer )))
      return FALSE;

   return TRUE;
}

static void BotFindEnemySearchPlayers_UpdateBest(bot_t &pBot, edict_t *pPlayer, float distance, edict_t *&pNewEnemy, Vector &v_newenemy, float &nearestdistance)
{
   nearestdistance = distance;
   pNewEnemy = pPlayer;
   v_newenemy = pPlayer->v.origin;

#if DEBUG_ENEMY_SELECT
   g_debug_enemy_type = "player";
   snprintf(g_debug_enemy_info, sizeof(g_debug_enemy_info), "%s[or:o-%.1f:%.1f:%.1f, or:g-%.1f:%.1f:%.1f, mins-%.1f:%.1f:%.1f, maxs-%.1f:%.1f:%.1f, absmin-%.1f:%.1f:%.1f, size-%.1f:%.1f:%.1f, td-%.0f(%f), df-%d, h-%.0f, f-%d, s-%d]",
    g_debug_enemy_type,
    pPlayer->v.origin.x, pPlayer->v.origin.y, pPlayer->v.origin.z,
    UTIL_GetOrigin(pPlayer).x, UTIL_GetOrigin(pPlayer).y, UTIL_GetOrigin(pPlayer).z,
    pPlayer->v.mins.x, pPlayer->v.mins.y, pPlayer->v.mins.z,
    pPlayer->v.maxs.x, pPlayer->v.maxs.y, pPlayer->v.maxs.z,
         pPlayer->v.absmin.x, pPlayer->v.absmin.y, pPlayer->v.absmin.z,
    pPlayer->v.size.x, pPlayer->v.size.y, pPlayer->v.size.z,
    pPlayer->v.takedamage, pPlayer->v.takedamage - (long long)pPlayer->v.takedamage,
    pPlayer->v.deadflag,
    pPlayer->v.health,
    pPlayer->v.flags,
    pPlayer->v.solid
  );
   g_debug_enemy_type = g_debug_enemy_info;
#endif
}

// Search all clients for enemy players
static void BotFindEnemySearchPlayers(bot_t &pBot, edict_t *&pNewEnemy, Vector &v_newenemy, float &nearestdistance)
{
   // search the world for players...
   for (int i = 1; i <= gpGlobals->maxClients; i++)
   {
      edict_t *pPlayer = INDEXENT(i);
      float distance;

      if (!BotFindEnemySearchPlayers_IsValidCandidate(pBot, pPlayer, nearestdistance, distance))
         continue;

      BotFindEnemySearchPlayers_UpdateBest(pBot, pPlayer, distance, pNewEnemy, v_newenemy, nearestdistance);
   }
}


static qboolean BotTracePathBreakable(bot_t &pBot, const Vector &v_move, qboolean check_view_cone, edict_t *&pNewEnemy, Vector &v_newenemy)
{
   edict_t *pEdict = pBot.pEdict;
   TraceResult tr;

   UTIL_TraceHull(pEdict->v.origin, pEdict->v.origin + v_move, dont_ignore_monsters, head_hull, pEdict, &tr);

   if (!IsBreakableTarget(tr.pHit))
      return FALSE;

   const Vector v_origin = UTIL_GetOriginWithExtent(pBot, tr.pHit);

   if (v_origin.is_zero_vector() ||
       (check_view_cone && !FInViewCone( v_origin, pEdict )) ||
       !FVisible( v_origin, pEdict, tr.pHit ))
      return FALSE;

   pNewEnemy = tr.pHit;
   v_newenemy = v_origin;

#if DEBUG_ENEMY_SELECT
   g_debug_enemy_type = "breakable-path";
#endif

   return TRUE;
}


// Find breakable that blocks the path ahead, or the way up or down the ladder
static void BotFindEnemySearchPathBreakable(bot_t &pBot, edict_t *&pNewEnemy, Vector &v_newenemy)
{
   if (!BotShootsOnlyPathBreakables(pBot) || pNewEnemy != NULL)
      return;

   if (BotTracePathBreakable(pBot, UTIL_AnglesToForward(pBot.pEdict->v.v_angle) * 100, TRUE, pNewEnemy, v_newenemy))
      return;

   // view is towards the ladder or away from it, not to where bot is going
   if (pBot.b_on_ladder && pBot.ladder_dir != LADDER_UNKNOWN)
   {
      const float distance = (pBot.ladder_dir == LADDER_UP) ? LADDER_BREAKABLE_DISTANCE : -LADDER_BREAKABLE_DISTANCE;

      BotTracePathBreakable(pBot, Vector(0, 0, distance), FALSE, pNewEnemy, v_newenemy);
   }
}


// Sound-based detection via BotFindVisibleSoundEnemy. Returns TRUE = is_sound_enemy
static qboolean BotFindEnemySearchSound(bot_t &pBot, edict_t *&pNewEnemy, Vector &v_newenemy)
{
   if (!FNullEnt(pNewEnemy) || pBot.f_next_find_visible_sound_enemy_time > gpGlobals->time)
      return FALSE;

   // only run this 5fps
   pNewEnemy = BotFindVisibleSoundEnemy(pBot);
   pBot.f_next_find_visible_sound_enemy_time = gpGlobals->time + 0.2f;

   if(!FNullEnt(pNewEnemy))
   {
      v_newenemy = pNewEnemy->v.origin;

#if DEBUG_ENEMY_SELECT
      g_debug_enemy_type = "sound-enemy";
#endif

      return TRUE;
   }

   return FALSE;
}


//
void BotFindEnemy( bot_t &pBot )
{
#if DEBUG_ENEMY_SELECT
   g_debug_enemy_type = "";
#endif

   edict_t *pEdict = pBot.pEdict;

   if (BotFindEnemyCheckDontShoot(pBot))
      return;

   if (BotFindEnemyMaintainCurrent(pBot))
      return;

   edict_t *pNewEnemy = NULL;
   Vector v_newenemy = Vector(0,0,0);
   float nearestdistance = 99999;

   BotFindEnemySearchBreakables(pBot, pNewEnemy, v_newenemy, nearestdistance);
   BotFindEnemySearchMonsters(pBot, pNewEnemy, v_newenemy, nearestdistance);
   BotFindEnemySearchPlayers(pBot, pNewEnemy, v_newenemy, nearestdistance);
   BotFindEnemySearchPathBreakable(pBot, pNewEnemy, v_newenemy);

   qboolean is_sound_enemy = BotFindEnemySearchSound(pBot, pNewEnemy, v_newenemy);

   //
   if (!FNullEnt(pNewEnemy))
   {
      // face the enemy
      Vector v_enemy = v_newenemy - pEdict->v.origin;
      Vector bot_angles = UTIL_VecToAngles( v_enemy );

      pEdict->v.ideal_yaw = bot_angles.y;

      BotFixIdealYaw(pEdict);

      // keep track of when we last saw an enemy
      pBot.f_bot_see_enemy_time = gpGlobals->time;
      pBot.v_bot_see_enemy_origin = UTIL_GetOrigin(pNewEnemy);

      pBot.f_enemy_found_time = gpGlobals->time;

      BotResetReactionTime(pBot, is_sound_enemy);

#if DEBUG_ENEMY_SELECT
      if(pBot.waypoint_goal != -1)
         UTIL_ConsolePrintf("[%s] Found enemy, forget goal: %d -> %d", pBot.name, pBot.waypoint_goal, -1);

      UTIL_ConsolePrintf("[%s] Found enemy, type: %s", pBot.name, g_debug_enemy_type);
#endif

      BotTrace(pBot, "efound: %s d=%.0f h=%.0f a=%.0f",
         STRING(pNewEnemy->v.netname), nearestdistance, pEdict->v.health, pEdict->v.armorvalue);

      // clear goal waypoint
      pBot.waypoint_goal = -1;
      pBot.wpt_goal_type = WPT_GOAL_ENEMY;
   }

   // has the bot NOT seen an ememy for at least 5 seconds (time to reload)?
   else if ((pBot.f_bot_see_enemy_time > 0) && ((pBot.f_bot_see_enemy_time + 5.0) <= gpGlobals->time))
   {
      pBot.f_bot_see_enemy_time = -1;  // so we won't keep reloading
      pBot.v_bot_see_enemy_origin = Vector(-99999,-99999,-99999);

      pEdict->v.button |= IN_RELOAD;  // press reload button
   }

   pBot.pBotEnemy = pNewEnemy;
}


//
static qboolean HaveRoomForThrow(bot_t & pBot)
{
   edict_t *pEdict = pBot.pEdict;
   qboolean feet_ok, center_ok, head_ok;

   // trace from feet to feet and head to head
   TraceResult tr;
   Vector v_start, v_end;

   //feet
   v_start = pEdict->v.origin - pEdict->v.view_ofs;
   v_end = pBot.pBotEnemy->v.origin - pBot.pBotEnemy->v.view_ofs;

   UTIL_TraceMove(v_start, v_end, ignore_monsters, pEdict, &tr);

   feet_ok = (tr.flFraction > 0.999999f || tr.pHit == pBot.pBotEnemy);

   //center
   v_start = pEdict->v.origin;
   v_end = pBot.pBotEnemy->v.origin;

   UTIL_TraceMove(v_start, v_end, ignore_monsters, pEdict, &tr);

   center_ok = (tr.flFraction > 0.999999f || tr.pHit == pBot.pBotEnemy);

   if(center_ok && !feet_ok)
   {
      //head
      v_start = pEdict->v.origin + pEdict->v.view_ofs;
      v_end = pBot.pBotEnemy->v.origin + pBot.pBotEnemy->v.view_ofs;

      UTIL_TraceMove(v_start, v_end, ignore_monsters, pEdict, &tr);

      head_ok = (tr.flFraction > 0.999999f || tr.pHit == pBot.pBotEnemy);
   }
   else
      head_ok = FALSE;

   return((center_ok && feet_ok) || (center_ok && head_ok));
}


//
static qboolean CheckWeaponFireConditions(bot_t & pBot, const bot_weapon_select_t &select, qboolean &use_primary, qboolean &use_secondary)
{
   edict_t *pEdict = pBot.pEdict;

   //
   if ((select.type & WEAPON_MELEE) == WEAPON_MELEE)
   {
      // check if bot needs to duck down to hit enemy...
      if (fabs(pBot.pBotEnemy->v.origin.z - pEdict->v.origin.z) > 16 &&
          (pBot.pBotEnemy->v.origin - pEdict->v.origin).Length() < 64)
         pBot.f_duck_time = gpGlobals->time + 1.0;
   }
   else if((select.type & WEAPON_THROW) == WEAPON_THROW && !HaveRoomForThrow(pBot))
   {
      return FALSE;
   }
   else if (select.iId == VALVE_WEAPON_MP5 && use_secondary)
   {
      qboolean ok = FALSE;

      if(HaveRoomForThrow(pBot))
      {
         // setup bot aim angle by distance and height to enemy
         Vector v_enemy = pBot.pBotEnemy->v.origin - GetGunPosition(pEdict);

         float angle = ValveWeaponMP5_GetBestLaunchAngleByDistanceAndHeight(v_enemy.Length(), v_enemy.z);
         if(angle >= -89.0 && angle <= 89.0)
         {
            pBot.b_set_special_shoot_angle = TRUE;
            pBot.f_special_shoot_angle = angle;
            ok = TRUE;
         }
      }

      if(!ok)
         use_primary = !(use_secondary = FALSE);
   }

   return TRUE;
}


// Setup special weapon behaviors (zoom, eagle aimspot, M249 duck)
static void BotFireSelectedWeaponSetupSpecial(bot_t &pBot, const bot_weapon_select_t &select, qboolean &use_primary, qboolean &use_secondary)
{
   edict_t *pEdict = pBot.pEdict;

   // use secondary once to enable zoom
   if(use_primary && (select.type & WEAPON_FIRE_ZOOM) == WEAPON_FIRE_ZOOM && pEdict->v.fov == 0)
      use_primary = !(use_secondary = TRUE);

   // use secondary once to enable aimspot
   if(use_primary && select.iId == GEARBOX_WEAPON_EAGLE && pBot.eagle_secondary_state == 0)
   {
      use_primary = !(use_secondary = TRUE);
      pBot.eagle_secondary_state = 1;
   }

   //duck for better aim
   if(select.iId == GEARBOX_WEAPON_M249)
   {
      pBot.f_duck_time = gpGlobals->time + 0.5f;
      pEdict->v.button |= IN_DUCK;
   }
}


// how long bot tries to throw satchel, attack is not held during the last 0.5 seconds
#define SATCHEL_THROWING_TIME 2.0f

static int BotPrimaryAmmo(const bot_t &pBot, int weapon_id)
{
   const int index = weapon_defs[weapon_id].iAmmo1;

   return (index >= 0 && index < MAX_AMMO_SLOTS) ? pBot.m_rgAmmo[index] : 0;
}


// Set shoot time for primary or secondary fire (charge, hold, or delay)
static void BotFireSelectedWeaponSetShootTime(bot_t &pBot, const bot_weapon_select_t &select, const bot_fire_delay_t &delay, qboolean is_primary)
{
   edict_t *pEdict = pBot.pEdict;
   const int iId = select.iId;

   pEdict->v.button |= is_primary ? IN_ATTACK : IN_ATTACK2;

   if (is_primary ? select.primary_fire_charge : select.secondary_fire_charge)
   {
      pBot.charging_weapon_id = iId;

      // release fire after the appropriate delay...
      if (is_primary)
         pBot.f_primary_charging = gpGlobals->time + select.primary_charge_delay;
      else
      {
         pBot.f_secondary_charging = gpGlobals->time + select.secondary_charge_delay;
         pBot.f_gauss_hold_time = 0;  // for charge of interrupted jump only
      }

      pBot.f_shoot_time = gpGlobals->time;  // keep charging
   }
   else
   {
      // set next time to shoot
      if (is_primary ? select.primary_fire_hold : select.secondary_fire_hold)
         pBot.f_shoot_time = gpGlobals->time;  // don't let button up
      else
      {
         int skill = pBot.bot_skill;
         float base_delay, min_delay, max_delay;

         if (is_primary)
         {
            base_delay = delay.primary_base_delay;
            min_delay = delay.primary_min_delay[skill];
            max_delay = delay.primary_max_delay[skill];
         }
         else
         {
            base_delay = delay.secondary_base_delay;
            min_delay = delay.secondary_min_delay[skill];
            max_delay = delay.secondary_max_delay[skill];
         }

         if(min_delay == 0 && max_delay == 0)
            pBot.f_shoot_time = gpGlobals->time + base_delay;
         else
            pBot.f_shoot_time = gpGlobals->time + base_delay + RANDOM_FLOAT2(min_delay, max_delay);
      }

      // game ignores attack right after weapon switch, hold it until satchel is thrown
      if (is_primary && iId == VALVE_WEAPON_SATCHEL)
      {
         if (pBot.f_satchel_throw_time <= 0)
         {
            pBot.f_satchel_throw_time = gpGlobals->time + SATCHEL_THROWING_TIME;
            pBot.satchel_throw_ammo = BotPrimaryAmmo(pBot, VALVE_WEAPON_SATCHEL);
         }
         pBot.f_shoot_time = gpGlobals->time;
      }
   }
}


//
static qboolean BotFireSelectedWeapon(bot_t & pBot, const bot_weapon_select_t &select, const bot_fire_delay_t &delay, qboolean use_primary, qboolean use_secondary)
{
   // Select primary or secondary based on bot skill and random percent
   if(use_primary && use_secondary)
   {
      BotSelectAttack(pBot, select, use_primary, use_secondary);
   }

   // Check if weapon can be fired and setup bot for firing this weapon
   if(!CheckWeaponFireConditions(pBot, select, use_primary, use_secondary))
      return FALSE;

   BotFireSelectedWeaponSetupSpecial(pBot, select, use_primary, use_secondary);
   BotFireSelectedWeaponSetShootTime(pBot, select, delay, use_primary);

   return TRUE;  // weapon was fired
}

//
static qboolean TrySelectWeapon(bot_t &pBot, const int select_index, const bot_weapon_select_t &select, const bot_fire_delay_t &delay)
{
   // select this weapon if it isn't already selected
   if (pBot.current_weapon.iId != select.iId)
   {
      UTIL_SelectItem(pBot.pEdict, select.weapon_name);
      BotTrace(pBot, "wsel: %s", select.weapon_name);
   }

   if (delay.iId != select.iId)
   {
      pBot.current_weapon_index = -1;

      return FALSE;
   }

   pBot.current_weapon_index = select_index;
   pBot.f_weaponchange_time = gpGlobals->time +
      RANDOM_FLOAT2(skill_settings[pBot.bot_skill].weaponchange_rate_min,
                    skill_settings[pBot.bot_skill].weaponchange_rate_max);

   return TRUE;
}


// Reset weapon if can't use underwater
static void BotFireWeaponHandleUnderwater(bot_t &pBot, const bot_weapon_select_t *pSelect)
{
   if(pBot.b_in_water)
   {
      int select_index = pBot.current_weapon_index;

      if(select_index < 0 || !pSelect[select_index].can_use_underwater)
      {
         pBot.current_weapon_index = -1;
         pBot.f_primary_charging = -1;
         pBot.f_secondary_charging = -1;
      }
   }
}


// Handle charging weapon release/continue for primary or secondary fire
static qboolean BotFireWeaponHandleCharging(bot_t &pBot, const bot_weapon_select_t *pSelect, const bot_fire_delay_t *pDelay, qboolean is_primary)
{
   float &f_charging = is_primary ? pBot.f_primary_charging : pBot.f_secondary_charging;

   if (f_charging <= 0)
      return FALSE;

   int iId = pBot.charging_weapon_id;

   // is it time to fire the charged weapon?
   if (f_charging <= gpGlobals->time)
   {
      // we DON'T set pEdict->v.button here to release the
      // fire button which will fire the charged weapon

      f_charging = -1;  // -1 means not charging

      // find the correct fire delay for this weapon
      int select_index = 0;

      while ((pSelect[select_index].iId) &&
             (pSelect[select_index].iId != iId))
         select_index++;

      // set next time to shoot
      int skill = pBot.bot_skill;
      float base_delay, min_delay, max_delay;

      if (is_primary)
      {
         base_delay = pDelay[select_index].primary_base_delay;
         min_delay = pDelay[select_index].primary_min_delay[skill];
         max_delay = pDelay[select_index].primary_max_delay[skill];
      }
      else
      {
         base_delay = pDelay[select_index].secondary_base_delay;
         min_delay = pDelay[select_index].secondary_min_delay[skill];
         max_delay = pDelay[select_index].secondary_max_delay[skill];
      }

      pBot.f_shoot_time = gpGlobals->time + base_delay +
         RANDOM_FLOAT2(min_delay, max_delay);
   }
   else
   {
      pBot.pEdict->v.button |= is_primary ? IN_ATTACK : IN_ATTACK2;  // charge the weapon
      pBot.f_shoot_time = gpGlobals->time;  // keep charging
   }

   return TRUE;
}


// Try reusing current weapon. Returns: 1=fired, 0=error, -1=fall through
static int BotFireWeaponTryReuseCurrent(bot_t &pBot, const bot_weapon_select_t *pSelect, const bot_fire_delay_t *pDelay, float distance, float height, int weapon_choice)
{
   if(pBot.current_weapon_index < 0 || pSelect[pBot.current_weapon_index].avoid_this_gun)
      return -1;

   int select_index = pBot.current_weapon_index;

   qboolean use_primary = FALSE;
   qboolean use_secondary = FALSE;

   // no need to wait for the time of weapon change when this weapon cannot be fired at all
   if (!IsValidWeaponChoose(pBot, pSelect[select_index]) ||
       !IsValidToFireAtTheMoment(pBot, pSelect[select_index]))
   {
      pBot.current_weapon_index = -1;
      return -1;
   }

   // Check if we can use this weapon
   if ((weapon_choice == pSelect[select_index].iId || weapon_choice == 0) &&
       BotCanUseWeapon(pBot, pSelect[select_index]))
   {
      int better_index = -1;

      if(weapon_choice == 0)
      {
         // Check if we REALLY want to change to other weapon (aka current gun IS shit)
         better_index = BotGetBetterWeaponChoice(pBot, pSelect[select_index], pSelect, distance, height, &use_primary, &use_secondary);
         if(better_index > -1)
            select_index = better_index;
      }

      if(better_index == -1)
      {
         // Check if this weapon is ok for current contitions
         use_primary = IsValidPrimaryAttack(pBot, pSelect[select_index], distance, height, weapon_choice != 0);
         use_secondary = IsValidSecondaryAttack(pBot, pSelect[select_index], distance, height, weapon_choice != 0);
      }

      // check if bot has enough skill for attack
      if(use_primary && !BotSkilledEnoughForPrimaryAttack(pBot, pSelect[select_index]))
         use_primary = FALSE;
      if(use_secondary && !BotSkilledEnoughForSecondaryAttack(pBot, pSelect[select_index]))
         use_secondary = FALSE;

      if(use_primary || use_secondary)
      {
         if(!TrySelectWeapon(pBot, select_index, pSelect[select_index], pDelay[select_index]))
            return 0; //error

         return BotFireSelectedWeapon(pBot, pSelect[select_index], pDelay[select_index], use_primary, use_secondary) ? 1 : 0;
      }
   }

   return -1;
}


static void BotFireWeaponChooseFromAvailable_BuildList(bot_t &pBot, const bot_weapon_select_t *pSelect, float distance, float height, int weapon_choice, select_list_t *pool, select_list_t *&tmp_select_list, int &total_percent)
{
   //
   // 1. check which weapons are available and with which percents
   //
   int pool_count = 0;
   select_list_t *tail = NULL;

   // loop through all the weapons until terminator is found...
   int select_index = -1;
   while (pSelect[++select_index].iId)
   {
      // Check if we can use this weapon
      if(!(weapon_choice == pSelect[select_index].iId || weapon_choice == 0))
         continue;

      if(pSelect[select_index].avoid_this_gun)
         continue;

      if(!IsValidWeaponChoose(pBot, pSelect[select_index]) ||
         !BotCanUseWeapon(pBot, pSelect[select_index]) ||
         !IsValidToFireAtTheMoment(pBot, pSelect[select_index]))
         continue;

      // Check if this weapon is ok for current contitions
      qboolean use_primary = IsValidPrimaryAttack(pBot, pSelect[select_index], distance, height, weapon_choice != 0);
      qboolean use_secondary = IsValidSecondaryAttack(pBot, pSelect[select_index], distance, height, weapon_choice != 0);

      // check if bot has enough skill for attack
      if(use_primary && !BotSkilledEnoughForPrimaryAttack(pBot, pSelect[select_index]))
         use_primary = FALSE;
      if(use_secondary && !BotSkilledEnoughForSecondaryAttack(pBot, pSelect[select_index]))
         use_secondary = FALSE;

      if(!use_primary && !use_secondary)
         continue;

      // New code, collect weapon percents to linked list
      select_list_t *next = &pool[pool_count++];
      next->next = NULL;

      // fill data
      next->use_primary = use_primary;
      next->use_secondary = use_secondary;
      next->percent_start = total_percent;
      next->percent_end = total_percent + pSelect[select_index].use_percent;
      next->select_index = select_index;

      //UTIL_ConsolePrintf("add: %d .. %d [%s]", total_percent, total_percent + pSelect[select_index].use_percent, pSelect[select_index].weapon_name);

      total_percent += pSelect[select_index].use_percent;

      // add to end of linked list
      if(tail)
         tail->next = next;
      else
         tmp_select_list = next;
      tail = next;
   }
}

static qboolean BotFireWeaponChooseFromAvailable_RandomSelect(bot_t &pBot, const bot_weapon_select_t *pSelect, const bot_fire_delay_t *pDelay, select_list_t *tmp_select_list, int total_percent)
{
   //
   // 2. Choose weapon
   //
   if(total_percent > 0)
   {
      // random choose
      int choose = RANDOM_LONG2(0, total_percent-1);

      // find choose
      select_list_t * next = tmp_select_list;
      while(next)
      {
         if(choose < next->percent_start || choose >= next->percent_end)
         {
            next = next->next;
            continue;
         }

         // this is our random choosed weapon!
         int select_index = next->select_index;

         //UTIL_ConsolePrintf("choose: %d [%s]", choose, pSelect[select_index].weapon_name);

         if(!TrySelectWeapon(pBot, select_index, pSelect[select_index], pDelay[select_index]))
            return FALSE; //error

         return(BotFireSelectedWeapon(pBot, pSelect[select_index], pDelay[select_index], next->use_primary, next->use_secondary));
      }
   }

   return FALSE;
}

// Build alloca linked list of available weapons and randomly select one by percentage
static qboolean BotFireWeaponChooseFromAvailable(bot_t &pBot, const bot_weapon_select_t *pSelect, const bot_fire_delay_t *pDelay, float distance, float height, int weapon_choice)
{
   int total_percent = 0;
   select_list_t *tmp_select_list = NULL;
   select_list_t pool[MAX_WEAPONS];

   BotFireWeaponChooseFromAvailable_BuildList(pBot, pSelect, distance, height, weapon_choice, pool, tmp_select_list, total_percent);

   return BotFireWeaponChooseFromAvailable_RandomSelect(pBot, pSelect, pDelay, tmp_select_list, total_percent);
}


static void BotFireWeaponFallbackSearch_ScanWeapons(bot_t &pBot, const bot_weapon_select_t *pSelect, float distance, float height, int weapon_choice, int &min_index, int &min_skill, qboolean &min_use_primary, qboolean &min_use_secondary, int &avoid_index, int &avoid_skill, qboolean &avoid_use_primary, qboolean &avoid_use_secondary)
{
   int select_index = -1;
   while (pSelect[++select_index].iId)
   {
      // Check if we can use this weapon
      if(!(weapon_choice == pSelect[select_index].iId || weapon_choice == 0))
         continue;

      if(!IsValidWeaponChoose(pBot, pSelect[select_index]) ||
         !IsValidToFireAtTheMoment(pBot, pSelect[select_index]))
         continue;

      // Check if this weapon is ok for current contitions
      qboolean use_primary = IsValidPrimaryAttack(pBot, pSelect[select_index], distance, height, TRUE);
      qboolean use_secondary = IsValidSecondaryAttack(pBot, pSelect[select_index], distance, height, TRUE);
      if(use_primary || use_secondary)
      {
         if(pSelect[select_index].avoid_this_gun)
         {
            // check if bot has enough skill for attack
            if(use_primary && !BotSkilledEnoughForPrimaryAttack(pBot, pSelect[select_index]))
               use_primary = FALSE;
            if(use_secondary && !BotSkilledEnoughForSecondaryAttack(pBot, pSelect[select_index]))
               use_secondary = FALSE;

            if((use_primary && pSelect[select_index].primary_skill_level < avoid_skill) ||
               (use_secondary && pSelect[select_index].secondary_skill_level < avoid_skill))
            {
               avoid_skill = MIN(use_primary ? pSelect[select_index].primary_skill_level : avoid_skill,
                                 use_secondary ? pSelect[select_index].secondary_skill_level : avoid_skill);
               avoid_index = select_index;
               avoid_use_primary = use_primary;
               avoid_use_secondary = use_secondary;
            }
         }
         else if((use_primary && pSelect[select_index].primary_skill_level > min_skill) ||
            (use_secondary && pSelect[select_index].secondary_skill_level > min_skill))
         {
            min_skill = MAX(use_primary ? pSelect[select_index].primary_skill_level : min_skill,
                            use_secondary ? pSelect[select_index].secondary_skill_level : min_skill);
            min_index = select_index;
            min_use_primary = use_primary;
            min_use_secondary = use_secondary;
         }
      }
   }
}

static void BotFireWeaponFallbackSearch_SelectAttackType(const bot_weapon_select_t &pWeapon, qboolean &use_primary, qboolean &use_secondary)
{
   if(use_primary && use_secondary)
   {
      //use least skilled
      if(pWeapon.primary_skill_level < pWeapon.secondary_skill_level)
         use_primary = FALSE;
      else if(pWeapon.primary_skill_level > pWeapon.secondary_skill_level)
         use_secondary = FALSE;
   }
}

static qboolean BotFireWeaponFallbackSearch_TryFireWeapon(bot_t &pBot, const bot_weapon_select_t *pSelect, const bot_fire_delay_t *pDelay, int select_index, qboolean use_primary, qboolean use_secondary)
{
   if(!TrySelectWeapon(pBot, select_index, pSelect[select_index], pDelay[select_index]))
      return FALSE; //error

   return(BotFireSelectedWeapon(pBot, pSelect[select_index], pDelay[select_index], use_primary, use_secondary));
}

// Search for highest-skill non-avoided weapon, then best avoidable as last resort
static qboolean BotFireWeaponFallbackSearch(bot_t &pBot, const bot_weapon_select_t *pSelect, const bot_fire_delay_t *pDelay, float distance, float height, int weapon_choice)
{
   // AT THIS POINT:
   // We didn't find good weapon, now try find least skilled weapon that bot has, but avoid avoidable weapons
   // Also get best avoidable weapon bot can use
   int min_index = -1;
   int min_skill = -1;
   qboolean min_use_primary = FALSE;
   qboolean min_use_secondary = FALSE;

   int avoid_index = -1;
   int avoid_skill = 6;
   qboolean avoid_use_primary = FALSE;
   qboolean avoid_use_secondary = FALSE;

   BotFireWeaponFallbackSearch_ScanWeapons(pBot, pSelect, distance, height, weapon_choice, min_index, min_skill, min_use_primary, min_use_secondary, avoid_index, avoid_skill, avoid_use_primary, avoid_use_secondary);

   if(min_index > -1 && min_skill > -1)
   {
      BotFireWeaponFallbackSearch_SelectAttackType(pSelect[min_index], min_use_primary, min_use_secondary);
      return BotFireWeaponFallbackSearch_TryFireWeapon(pBot, pSelect, pDelay, min_index, min_use_primary, min_use_secondary);
   }

   if(avoid_index > -1 && avoid_skill < 6)
      return BotFireWeaponFallbackSearch_TryFireWeapon(pBot, pSelect, pDelay, avoid_index, avoid_use_primary, avoid_use_secondary);

   // didn't have any available weapons or ammo, return FALSE
   return FALSE;
}


// specifing a weapon_choice allows you to choose the weapon the bot will
// use (assuming enough ammo exists for that weapon)
// BotFireWeapon will return TRUE if weapon was fired, FALSE otherwise
static qboolean BotFireWeapon(const Vector & v_enemy, bot_t &pBot, int weapon_choice)
{
   if (FNullEnt(pBot.pBotEnemy))
     return FALSE;

   float distance = v_enemy.Length();  // how far away is the enemy?
   float height = v_enemy.z; // how high is enemy?

   const bot_weapon_select_t *pSelect = &weapon_select[0];
   const bot_fire_delay_t *pDelay = &fire_delay[0];

   BotFireWeaponHandleUnderwater(pBot, pSelect);

   // are we charging primary or secondary fire?
   if (BotFireWeaponHandleCharging(pBot, pSelect, pDelay, TRUE))
      return TRUE;
   if (BotFireWeaponHandleCharging(pBot, pSelect, pDelay, FALSE))
      return TRUE;

   // check if we can reuse currently active weapon
   int reuse = BotFireWeaponTryReuseCurrent(pBot, pSelect, pDelay, distance, height, weapon_choice);
   if(reuse >= 0)
      return reuse ? TRUE : FALSE;

   // don't change weapon too fast
   if(pBot.f_weaponchange_time >= gpGlobals->time && pBot.current_weapon_index >= 0 && weapon_choice == 0)
   {
      // keep tracking the enemy even if we cannot hit right now
      if(weapon_select[pBot.current_weapon_index].type & WEAPON_MELEE)
         return TRUE;

      return FALSE;
   }

   pBot.current_weapon_index = -1; // forget current weapon

   if(BotFireWeaponChooseFromAvailable(pBot, pSelect, pDelay, distance, height, weapon_choice))
      return TRUE;

   return BotFireWeaponFallbackSearch(pBot, pSelect, pDelay, distance, height, weapon_choice);
}


// Choose aim point: feet (WEAPON_FIRE_AT_FEET with trace), head (FCanShootInHead), or center
static Vector BotShootAtEnemyDetermineAimPoint(bot_t &pBot, const Vector &v_predicted_pos)
{
   edict_t *pEdict = pBot.pEdict;

   // do we need to aim at the feet?
   if (pBot.current_weapon_index != -1 && (weapon_select[pBot.current_weapon_index].type & WEAPON_FIRE_AT_FEET) == WEAPON_FIRE_AT_FEET)
   {
      Vector v_src, v_dest;
      TraceResult tr;

      v_src = pEdict->v.origin + pEdict->v.view_ofs;  // bot's eyes
      v_dest = pBot.pBotEnemy->v.origin - pBot.pBotEnemy->v.view_ofs;

      UTIL_TraceLine( v_src, v_dest, dont_ignore_monsters,
                      pEdict->v.pContainingEntity, &tr);

      // can the bot see the enemies feet?

      if ((tr.flFraction > 0.999999f) ||
          ((tr.flFraction >= 0.95f) &&
           FIsClassname("player", tr.pHit)))
      {
         // aim at the feet for RPG type weapons
         return v_predicted_pos - pBot.pBotEnemy->v.view_ofs;
      }
      else
      {
         Vector v_aimpos = v_predicted_pos;
         if(FCanShootInHead(pEdict, pBot.pBotEnemy, v_predicted_pos))
            v_aimpos += pBot.pBotEnemy->v.view_ofs;// aim for the head...
         return v_aimpos;
      }
   }
   else
   {
      Vector v_aimpos = v_predicted_pos;
      if(FCanShootInHead(pEdict, pBot.pBotEnemy, v_predicted_pos))
         v_aimpos += pBot.pBotEnemy->v.view_ofs;// aim for the head...
      return v_aimpos;
   }
}


// Sniper keeps using the same weapon. Returns 0 when any weapon is good.
static int BotSelectSnipingWeapon(bot_t &pBot)
{
   int index = BotSnipingWeaponIndex(pBot);

   if (index == -1)
      return 0;

   pBot.current_weapon_index = index;

   return weapon_select[index].iId;
}


// Check shoot time, visibility, shoot cone; call BotFireWeapon; handle failure
static void BotShootAtEnemyExecuteFire(bot_t &pBot, const Vector &v_enemy_aimpos, const Vector &v_enemy)
{
   edict_t *pEdict = pBot.pEdict;

   // is it time to shoot yet?
   if (pBot.f_shoot_time <= gpGlobals->time)
   {
      // only fire if aiming target circle with specific max radius
      if(FVisibleEnemy(v_enemy_aimpos, pEdict, pBot.pBotEnemy))
      {
         float shootcone_diameter = skill_settings[pBot.bot_skill].shootcone_diameter;
         float shootcone_minangle = skill_settings[pBot.bot_skill].shootcone_minangle;

         // check if it is possible to hit target
         if(FInShootCone(v_enemy_aimpos, pEdict, v_enemy.Length(), shootcone_diameter, shootcone_minangle))
         {
            // select the best weapon to use at this distance and fire...
            if(!BotFireWeapon(v_enemy, pBot, BotSelectSnipingWeapon(pBot)))
            {
               char no_weapon_reason[128];
               if (bot_trace_level > 0)
               {
                  char ammo[96];
                  BotTraceAmmoSummary(pBot, ammo, sizeof(ammo));
                  safevoid_snprintf(no_weapon_reason, sizeof(no_weapon_reason),
                     "nowpn h=%.0f a=%.0f d=%.0f [%s]",
                     pEdict->v.health, pEdict->v.armorvalue, v_enemy.Length(), ammo);
               }
               else
                  no_weapon_reason[0] = '\0';
               BotRemoveEnemy(pBot, TRUE, no_weapon_reason);

               // level look
               pEdict->v.idealpitch = 0;
            }
         }
      }
      else
      {
         // not visible.. reset reaction times
         BotResetReactionTime(pBot);
      }
   }
}


void BotShootAtEnemy( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   if (pBot.f_reaction_target_time > gpGlobals->time)
      return;

   Vector v_predicted_pos = UTIL_AdjustOriginWithExtent(pBot, GetPredictedPlayerPosition(pBot, pBot.pBotEnemy), pBot.pBotEnemy);

   Vector v_enemy_aimpos = BotShootAtEnemyDetermineAimPoint(pBot, v_predicted_pos);

   // Enemy not visible?
   if(!FVisibleEnemy(v_enemy_aimpos, pEdict, pBot.pBotEnemy))
   {
      char vis_reason[80];
      BotTraceFormat(vis_reason, sizeof(vis_reason),
         "nvis/blk p=%.0f,%.0f,%.0f e=%.0f,%.0f,%.0f",
         pEdict->v.origin.x, pEdict->v.origin.y, pEdict->v.origin.z,
         pBot.pBotEnemy->v.origin.x, pBot.pBotEnemy->v.origin.y, pBot.pBotEnemy->v.origin.z);
      if (UTIL_LookupBreakable(pBot.pBotEnemy) == NULL)
         pBot.f_enemy_hidden_time = gpGlobals->time;
      BotRemoveEnemy(pBot, TRUE, vis_reason);

      return;
   }

   Vector v_enemy = v_enemy_aimpos - GetGunPosition(pEdict);

   Vector enemy_angle = UTIL_VecToAngles( v_enemy );

   if (enemy_angle.x > 180)
      enemy_angle.x -=360;

   if (enemy_angle.y > 180)
      enemy_angle.y -=360;

   // adjust the view angle pitch to aim correctly
   enemy_angle.x = -enemy_angle.x;

   pEdict->v.idealpitch = enemy_angle.x;
   BotFixIdealPitch(pEdict);

   pEdict->v.ideal_yaw = enemy_angle.y;
   BotFixIdealYaw(pEdict);

   Vector v_enemy_xy = v_enemy;
   v_enemy_xy.z = 0;  // ignore z component (up & down)

   float f_xy_distance = v_enemy_xy.Length();  // how far away is the enemy scum?

   if (f_xy_distance > 20)      // run if distance to enemy is far
      pBot.f_move_speed = pBot.f_max_speed;
   else                     // don't move too fast if close enough
   {
      pBot.b_not_maxspeed = TRUE;
      pBot.f_move_speed = pBot.f_max_speed/2;
   }

   BotShootAtEnemyExecuteFire(pBot, v_enemy_aimpos, v_enemy);
}


// how long bot tries to detonate satchels, weapon switch takes 0.5 seconds
#define SATCHEL_DETONATING_TIME 2.0f

// other weapons are used before the second and last try
#define SATCHEL_RETRY_TIME 3.0f

// next satchel is ready 0.5 seconds after detonation, but only if weapon is not switched before that
#define SATCHEL_RELOAD_TIME 0.7f

// Does bot have deployed satchels, and is it at safe distance from all of them?
static qboolean BotHasDeployedSatchel(bot_t &pBot, qboolean &is_safe)
{
   qboolean found_satchel = FALSE;
   edict_t *pSatchel = NULL;

   is_safe = TRUE;

   while ((pSatchel = UTIL_FindEntityByClassname(pSatchel, "monster_satchel")) != NULL)
   {
      if (pSatchel->v.owner != pBot.pEdict)
         continue;

      found_satchel = TRUE;

      // Self-damage check: all satchels explode together, is bot within blast radius + margin?
      if ((pSatchel->v.origin - pBot.pEdict->v.origin).Length() < 200.0)
         is_safe = FALSE;
   }

   return found_satchel;
}


static void BotForgetSatchels(bot_t &pBot)
{
   pBot.f_satchel_detonate_time = 0;
   pBot.b_satchel_detonating = FALSE;
}


// Check if any enemy is near bot's deployed satchels and bot is at safe distance. Enemy is not needed after the timeout.
static qboolean BotShouldDetonateSatchel(bot_t &pBot, qboolean timeout_reached)
{
   edict_t *pEdict = pBot.pEdict;
   qboolean is_safe;

   // No satchels found - they were detonated or removed
   if (!BotHasDeployedSatchel(pBot, is_safe))
   {
      BotForgetSatchels(pBot);
      return FALSE;
   }

   if (!is_safe || timeout_reached)
      return is_safe;

   edict_t *pSatchel = NULL;
   while ((pSatchel = UTIL_FindEntityByClassname(pSatchel, "monster_satchel")) != NULL)
   {
      if (pSatchel->v.owner != pEdict)
         continue;

      // Check for enemy players near the satchel
      if (BotFindEnemyNearestToPoint(pBot, pSatchel->v.origin, 300.0, NULL) != NULL)
         return TRUE;
   }

   return FALSE;
}


static qboolean BotDetonateSatchel_HandleDetonating(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   qboolean is_safe;

   // Satchels are gone, or bot is not able to detonate them
   if (!BotIsCarryingWeapon(pBot, VALVE_WEAPON_SATCHEL) || !BotHasDeployedSatchel(pBot, is_safe) ||
       (pBot.f_satchel_detonate_time <= gpGlobals->time && pBot.b_satchel_retried))
   {
      BotForgetSatchels(pBot);
      return FALSE;
   }

   if (pBot.f_satchel_detonate_time <= gpGlobals->time)
   {
      pBot.f_satchel_detonate_time = pBot.f_satchel_check_time = gpGlobals->time + SATCHEL_RETRY_TIME;
      pBot.f_shoot_time = gpGlobals->time;
      pBot.b_satchel_detonating = FALSE;
      pBot.b_satchel_retried = TRUE;
      return FALSE;
   }

   // Bot has moved too close, try again later
   if (!is_safe)
   {
      pBot.f_satchel_detonate_time = gpGlobals->time + 1.0;
      pBot.b_satchel_detonating = FALSE;
      pBot.current_weapon_index = -1;
      return FALSE;
   }

   // Phase 2: already committed to detonation, just waiting for weapon switch
   if (pBot.current_weapon.iId == VALVE_WEAPON_SATCHEL)
   {
      // detonate (primary when m_chargeReady==1), hold until weapon is ready and satchels are gone
      pEdict->v.button |= IN_ATTACK;
      pBot.f_shoot_time = gpGlobals->time + SATCHEL_RELOAD_TIME;
      pBot.current_weapon_index = -1;
   }
   else
   {
      UTIL_SelectItem(pEdict, "weapon_satchel");  // retry select
      // Keep normal firing suppressed until the satchel switch completes
      pBot.f_shoot_time = gpGlobals->time + 0.3;
   }
   return TRUE;
}

static qboolean BotDetonateSatchel_CheckAndCommit(bot_t &pBot)
{
   // Phase 1: decide whether to detonate
   qboolean should_detonate = FALSE;

   // Throttled proximity check (every 0.5s), also used when timeout elapses
   qboolean timeout_reached = (pBot.f_satchel_detonate_time <= gpGlobals->time);

   // No hurry without an enemy, jump first
   if (pBot.f_gauss_charge_start > 0.0f)
      timeout_reached = FALSE;

   if (timeout_reached || pBot.f_satchel_check_time <= gpGlobals->time)
   {
      pBot.f_satchel_check_time = gpGlobals->time + 0.5;
      should_detonate = BotShouldDetonateSatchel(pBot, timeout_reached);

      // If timeout but still unsafe (too close), extend deadline
      if (timeout_reached && !should_detonate && pBot.f_satchel_detonate_time > 0)
         pBot.f_satchel_detonate_time = gpGlobals->time + 1.0;
   }

   if (!should_detonate)
      return FALSE;

   // Commit to detonation, weapon change cancels charging
   pBot.b_satchel_detonating = TRUE;
   pBot.f_secondary_charging = -1;
   pBot.f_gauss_charge_start = 0;
   pBot.f_satchel_detonate_time = gpGlobals->time + SATCHEL_DETONATING_TIME;

   return BotDetonateSatchel_HandleDetonating(pBot);
}

static void BotWatchSatchelThrow(bot_t &pBot)
{
   const int ammo = BotPrimaryAmmo(pBot, VALVE_WEAPON_SATCHEL);

   // after throwing satchel, set up detonation tracking and switch to better weapon
   if (ammo < pBot.satchel_throw_ammo)
   {
      pBot.f_satchel_throw_time = 0;
      pBot.f_satchel_detonate_time = gpGlobals->time + 30.0;  // 30s force-detonate deadline
      pBot.f_satchel_check_time = gpGlobals->time + 2.0;      // first check after throw settles
      pBot.b_satchel_retried = FALSE;
      pBot.current_weapon_index = -1;  // force re-eval -> switch to better weapon
      return;
   }

   pBot.satchel_throw_ammo = ammo;  // bot can pick up more

   if (pBot.f_satchel_throw_time <= gpGlobals->time)
      pBot.f_satchel_throw_time = 0;

   if (pBot.current_weapon.iId != VALVE_WEAPON_SATCHEL)
      return;

   if (pBot.f_satchel_throw_time <= 0)
      pBot.current_weapon_index = -1;
   // ammo count is late, do not give up right after the last try
   else if (pBot.f_satchel_throw_time <= gpGlobals->time + 0.5f)
      pBot.f_shoot_time = pBot.f_satchel_throw_time;
}

// Called from BotThink - handles full detonation flow
qboolean BotDetonateSatchel(bot_t &pBot)
{
   if (pBot.f_satchel_throw_time > 0)
      BotWatchSatchelThrow(pBot);

   if (pBot.f_satchel_detonate_time <= 0)
      return FALSE;

   if (pBot.b_satchel_detonating)
      return BotDetonateSatchel_HandleDetonating(pBot);

   return BotDetonateSatchel_CheckAndCommit(pBot);
}


// weapon switch time of the game
#define HANDGRENADE_READY_TIME 0.5f

// game can change weapon at the same time, for example when bot picks up a better one
#define HANDGRENADE_SELECT_TIME 0.2f
#define HANDGRENADE_GIVE_UP_TIME 1.5f

// game throws 0.5 seconds after the pin was pulled, or later when attack is released
#define HANDGRENADE_HOLD_TIME 0.5f

// bot turning too slowly throws anyway, grenade explodes 3 seconds after the pin was pulled
#define HANDGRENADE_MAX_HOLD_TIME 1.2f
#define HANDGRENADE_FUSE_TIME 3.0f

#define HANDGRENADE_RADIUS 250.0f

// how far from the target grenade is allowed to stop
#define HANDGRENADE_MAX_MISS 100.0f

#define HANDGRENADE_MIN_DISTANCE 350.0f
#define HANDGRENADE_MAX_DISTANCE 1000.0f

#define HANDGRENADE_NEAR_ENEMY 500.0f


// speed of throw depends on version of the game, known after the first throw
static qboolean handgrenade_is_fast = TRUE;


static Vector HandGrenadeVelocity(float pitch, float yaw, qboolean is_fast)
{
   const float angle = -10.0f + pitch * ((pitch < 0 ? 80.0f : 100.0f) / 90.0f);
   const float speed = is_fast ? MIN((90.0f - angle) * 6.5f, 1000.0f) : MIN((90.0f - angle) * 4.0f, 500.0f);

   return UTIL_AnglesToForward(Vector(angle, yaw, 0)) * speed;
}


// Where is grenade when it explodes?
static Vector BotTraceHandGrenade(const bot_t &pBot, Vector v_velocity)
{
   const float step = 0.1f;
   const float gravity = CVAR_GET_FLOAT("sv_gravity") * 0.5f;
   Vector v_origin = GetGunPosition(pBot.pEdict) + v_velocity.Normalize() * 16.0f;

   for (float time = HANDGRENADE_HOLD_TIME; time < HANDGRENADE_FUSE_TIME; time += step)
   {
      TraceResult tr;

      UTIL_TraceLine(v_origin, v_origin + v_velocity * step - Vector(0, 0, gravity * step * step / 2), ignore_monsters, pBot.pEdict, &tr);
      v_origin = tr.vecEndPos;
      v_velocity.z -= gravity * step * tr.flFraction;

      if (tr.flFraction >= 1.0f)
         continue;

      // most of the speed towards the surface is lost
      v_velocity = v_velocity - tr.vecPlaneNormal * (DotProduct(v_velocity, tr.vecPlaneNormal) * 1.2f);
      v_origin = v_origin + tr.vecPlaneNormal;

      if (tr.vecPlaneNormal.z > 0.7f && v_velocity.z < 20.0f)
         break;
   }

   return v_origin;
}


// Selects pitch when it brings grenade nearer to the target than the best one so far
static void BotTryHandGrenadePitch(const bot_t &pBot, const Vector &v_target, float pitch, float yaw, const Vector &v_bot_velocity, float &best_pitch, float &best_miss)
{
   const Vector v_end = BotTraceHandGrenade(pBot, HandGrenadeVelocity(pitch, yaw, handgrenade_is_fast) + v_bot_velocity);
   const float bot_distance = (v_end - pBot.pEdict->v.origin).Length();
   float miss = (v_end - v_target).Length();
   TraceResult tr;

   // grenade with a pulled pin has to go somewhere, as far as possible if nothing is safe
   if (bot_distance < HANDGRENADE_RADIUS)
      miss = 30000.0f - bot_distance;

   if (miss >= best_miss)
      return;

   // wall would stop the explosion
   UTIL_TraceLine(v_end + Vector(0, 0, 8), v_target + Vector(0, 0, 36), ignore_monsters, pBot.pEdict, &tr);
   if (tr.flFraction < 1.0f)
      miss += 10000.0f;

   if (miss >= best_miss)
      return;

   best_miss = miss;
   best_pitch = pitch;
}


// Finds view pitch for the throw, returns how far from the target grenade stops
static float BotAimHandGrenade(const bot_t &pBot, const Vector &v_target, float yaw, const Vector &v_bot_velocity, float &best_pitch)
{
   float best_miss = 99999.0f;

   best_pitch = 0;

   for (float pitch = 60.0f; pitch >= -75.0f; pitch -= 5.0f)
      BotTryHandGrenadePitch(pBot, v_target, pitch, yaw, v_bot_velocity, best_pitch, best_miss);

   for (float step = 2.5f; step > 1.0f; step /= 2)
   {
      const float pitch = best_pitch;

      BotTryHandGrenadePitch(pBot, v_target, pitch - step, yaw, v_bot_velocity, best_pitch, best_miss);
      BotTryHandGrenadePitch(pBot, v_target, pitch + step, yaw, v_bot_velocity, best_pitch, best_miss);
   }

   return best_miss;
}


// Enemy went behind a corner or an edge just now, and is probably still near when grenade explodes
static qboolean BotIsGoodTimeForHandGrenade(bot_t &pBot)
{
   if (pBot.f_enemy_hidden_time <= 0)
      return FALSE;

   if (pBot.pBotEnemy != NULL || !BotIsCarryingWeapon(pBot, VALVE_WEAPON_HANDGRENADE))
   {
      pBot.f_enemy_hidden_time = 0;
      return FALSE;
   }

   // enemy often comes back at once, and bot can be in the middle of a jump
   if (pBot.f_enemy_hidden_time + skill_settings[pBot.bot_skill].react_delay_max > gpGlobals->time ||
       (!pBot.b_on_ground && pBot.f_enemy_hidden_time + 1.0f > gpGlobals->time))
      return FALSE;

   pBot.f_enemy_hidden_time = 0;

   const bot_weapon_select_t *pSelect = GetWeaponSelect(VALVE_WEAPON_HANDGRENADE);
   if (!pSelect || !BotSkilledEnoughForPrimaryAttack(pBot, *pSelect) || BotPrimaryAmmo(pBot, VALVE_WEAPON_HANDGRENADE) <= 0)
      return FALSE;

   if (!pBot.b_on_ground || pBot.b_on_ladder || pBot.b_in_water || pBot.jump_state != JUMP_NONE ||
       BotIsGoingToJumpLaunch(pBot) || BotIsUsingLift(pBot) || BotIsUsingTeleport(pBot) ||
       pBot.f_satchel_throw_time > 0 || BotIsDetonatingSatchel(pBot) || BotIsCamping(pBot) ||
       pBot.f_primary_charging > gpGlobals->time || pBot.f_secondary_charging > gpGlobals->time || pBot.f_gauss_hold_time > gpGlobals->time)
      return FALSE;

   TraceResult tr;
   UTIL_TraceLine(pBot.v_bot_see_enemy_origin, pBot.v_bot_see_enemy_origin - Vector(0, 0, 300), ignore_monsters, pBot.pEdict, &tr);
   pBot.v_handgrenade_target = tr.vecEndPos;

   const Vector v_target = pBot.v_handgrenade_target - GetGunPosition(pBot.pEdict);
   const float distance = v_target.Length();
   float pitch;

   return distance >= HANDGRENADE_MIN_DISTANCE && distance <= HANDGRENADE_MAX_DISTANCE &&
      BotAimHandGrenade(pBot, pBot.v_handgrenade_target, UTIL_VecToAngles(v_target).y, Vector(0, 0, 0), pitch) <= HANDGRENADE_MAX_MISS;
}


static void BotLearnHandGrenadeSpeed(const bot_t &pBot)
{
   edict_t *pGrenade = NULL, *pLast = NULL;
   float last_time = gpGlobals->time + 1.0f;

   while ((pGrenade = UTIL_FindEntityByClassname(pGrenade, "grenade")) != NULL)
   {
      // only grenade with a fuse has this time, MP5 grenade does not
      if (pGrenade->v.owner == pBot.pEdict && pGrenade->v.dmgtime > last_time)
      {
         pLast = pGrenade;
         last_time = pGrenade->v.dmgtime;
      }
   }

   if (pLast == NULL)
      return;

   const float yaw = pBot.pEdict->v.v_angle.y;
   const Vector v_velocity = pLast->v.velocity - pBot.pEdict->v.velocity;

   handgrenade_is_fast = (v_velocity - HandGrenadeVelocity(pBot.f_handgrenade_pitch, yaw, TRUE)).Length() <
                         (v_velocity - HandGrenadeVelocity(pBot.f_handgrenade_pitch, yaw, FALSE)).Length();
}


static void BotStopThrowingHandGrenade(bot_t &pBot, const char *reason)
{
   int prev_id = pBot.handgrenade_prev_weapon_id;

   BotTrace(pBot, "handgrenade: %s", reason);

   pBot.f_handgrenade_ready_time = 0;
   pBot.current_weapon_index = -1;

   if (prev_id > 0 && prev_id < MAX_WEAPONS && prev_id != VALVE_WEAPON_HANDGRENADE && BotIsCarryingWeapon(pBot, prev_id))
      UTIL_SelectItem(pBot.pEdict, weapon_defs[prev_id].szClassname);
}


// Throws hand grenade after enemy that went out of sight, returns TRUE when bot is busy with it
qboolean BotThrowHandGrenade(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if (pBot.f_handgrenade_ready_time <= 0)
   {
      if (!BotIsGoodTimeForHandGrenade(pBot))
         return FALSE;

      pBot.f_handgrenade_ready_time = gpGlobals->time + HANDGRENADE_READY_TIME;
      pBot.f_handgrenade_give_up_time = gpGlobals->time + HANDGRENADE_GIVE_UP_TIME;
      pBot.f_handgrenade_release_time = 0;
      pBot.handgrenade_ammo = BotPrimaryAmmo(pBot, VALVE_WEAPON_HANDGRENADE);
      pBot.handgrenade_prev_weapon_id = pBot.current_weapon.iId;
      UTIL_SelectItem(pEdict, "weapon_handgrenade");
   }

   const int ammo = BotPrimaryAmmo(pBot, VALVE_WEAPON_HANDGRENADE);
   float hold_time = gpGlobals->time - pBot.f_handgrenade_ready_time;

   if (ammo < pBot.handgrenade_ammo)
   {
      // grenade of a player who died with the pin pulled is thrown by the game without asking
      if (pBot.f_handgrenade_release_time > 0)
         BotLearnHandGrenadeSpeed(pBot);

      // do not follow the grenade
      pBot.f_grenade_found_time = gpGlobals->time + 0.5f;
      BotStopThrowingHandGrenade(pBot, "thrown");
      return FALSE;
   }
   pBot.handgrenade_ammo = ammo;  // bot can pick up more

   const float enemy_distance = (pBot.pBotEnemy != NULL) ? (UTIL_GetOrigin(pBot.pBotEnemy) - pEdict->v.origin).Length() : 9999.0f;

   if (pBot.current_weapon.iId != VALVE_WEAPON_HANDGRENADE && pBot.f_handgrenade_release_time <= 0 &&
       hold_time >= HANDGRENADE_SELECT_TIME - HANDGRENADE_READY_TIME)
   {
      pBot.f_handgrenade_ready_time = gpGlobals->time + HANDGRENADE_READY_TIME;
      hold_time = -HANDGRENADE_READY_TIME;
      UTIL_SelectItem(pEdict, "weapon_handgrenade");
   }

   // pin is not pulled yet, other weapons are better when enemy is near
   if (hold_time < 0 && (enemy_distance < HANDGRENADE_NEAR_ENEMY || pBot.f_handgrenade_give_up_time <= gpGlobals->time))
   {
      BotStopThrowingHandGrenade(pBot, "interrupted");
      return FALSE;
   }

   if (hold_time > HANDGRENADE_FUSE_TIME || !BotIsCarryingWeapon(pBot, VALVE_WEAPON_HANDGRENADE))
   {
      BotStopThrowingHandGrenade(pBot, "failed");
      return FALSE;
   }

   // throw at the enemy that came back, unless explosion would reach the bot
   if (pBot.pBotEnemy != NULL && enemy_distance > HANDGRENADE_MIN_DISTANCE)
      pBot.v_handgrenade_target = UTIL_GetOrigin(pBot.pBotEnemy) - Vector(0, 0, 36);

   const Vector v_angles = UTIL_VecToAngles(pBot.v_handgrenade_target + Vector(0, 0, 36) - GetGunPosition(pEdict));
   pEdict->v.idealpitch = UTIL_WrapAngle(-v_angles.x);
   pEdict->v.ideal_yaw = UTIL_WrapAngle(v_angles.y);

   pBot.f_move_speed = 0;
   pBot.f_pause_time = gpGlobals->time + 0.1f;
   pBot.f_waypoint_time = gpGlobals->time;

   if (hold_time < 0)
      return TRUE;

   if (pBot.f_handgrenade_release_time <= 0)
   {
      const qboolean is_aimed = fabs(UTIL_WrapAngle(pEdict->v.v_angle.y - pEdict->v.ideal_yaw)) < skill_settings[pBot.bot_skill].shootcone_minangle / 2;

      if (hold_time < HANDGRENADE_HOLD_TIME || (!is_aimed && hold_time < HANDGRENADE_MAX_HOLD_TIME))
         pEdict->v.button |= IN_ATTACK;
      else
      {
         pBot.f_handgrenade_release_time = gpGlobals->time;
         BotAimHandGrenade(pBot, pBot.v_handgrenade_target, pEdict->v.v_angle.y, pEdict->v.velocity, pBot.f_handgrenade_pitch);
      }
   }

   // view does not have to follow the arc
   if (pBot.f_handgrenade_release_time > 0)
   {
      pBot.b_set_special_shoot_angle = TRUE;
      pBot.f_special_shoot_angle = pBot.f_handgrenade_pitch;
   }

   return TRUE;
}


static qboolean BotOwnTripmineExists(const own_tripmine_t &mine)
{
   // edict can be reused for other mine and time restarts at map change
   return !FNullEnt(mine.pEdict) && mine.f_time <= gpGlobals->time &&
          FIsClassname(mine.pEdict, "monster_tripmine") && mine.pEdict->v.origin == mine.v_origin;
}


// Mines placed by the bot itself or by other bots in its team. Start with index 0, returns NULL when there are no more.
// Mines of human players are not included, as there may be no room for ducking under them.
static const own_tripmine_t *BotNextTeamTripmine(bot_t &pBot, int &index)
{
   const int count = is_team_play ? 33 * MAX_OWN_TRIPMINES : MAX_OWN_TRIPMINES;

   while (index < count)
   {
      const bot_t &owner = (index < MAX_OWN_TRIPMINES) ? pBot : bots[index / MAX_OWN_TRIPMINES - 1];
      const own_tripmine_t &mine = owner.own_tripmines[index % MAX_OWN_TRIPMINES];
      const qboolean is_own = index < MAX_OWN_TRIPMINES;

      index++;

      if (BotOwnTripmineExists(mine) &&
          (is_own || (&owner != &pBot && owner.is_used && AreTeamMates(owner.pEdict, pBot.pEdict))))
         return &mine;
   }

   return NULL;
}


// Owner of the mine is changed to the wall after placing, bots need to remember their mines
qboolean BotIsTeamTripmine(bot_t &pBot, const edict_t *pMine)
{
   const own_tripmine_t *mine;
   int index = 0;

   while ((mine = BotNextTeamTripmine(pBot, index)) != NULL)
      if (mine->pEdict == pMine)
         return TRUE;

   return FALSE;
}


// Mine goes off when leaf of the door turns into its beam, bot that opens the door dies then
static qboolean IsBeamInReachOfDoor(const Vector &v_origin, const Vector &v_end)
{
   const Vector v_beam = v_end - v_origin;
   edict_t *pDoor = NULL;

   while ((pDoor = UTIL_FindEntityByClassname(pDoor, "func_door_rotating")) != NULL)
   {
      const Vector &v_hinge = pDoor->v.origin, &v_mins = pDoor->v.mins, &v_maxs = pDoor->v.maxs;
      const float along = fmaxf(0.0f, fminf(1.0f, DotProduct(v_hinge - v_origin, v_beam) / DotProduct(v_beam, v_beam)));
      Vector v_offset = v_origin + v_beam * along - v_hinge;
      Vector v_corner(fmaxf(-v_mins.x, v_maxs.x), fmaxf(-v_mins.y, v_maxs.y), fmaxf(-v_mins.z, v_maxs.z));

      // yaw is second in angles, door that turns around it stays at the same height
      if (pDoor->v.movedir.y != 0.0f)
      {
         if (v_offset.z < v_mins.z || v_offset.z > v_maxs.z)
            continue;
         v_offset.z = v_corner.z = 0.0f;
      }

      if (v_offset.Length() < v_corner.Length())
         return TRUE;
   }

   return FALSE;
}


// Check if tripmine placed with this view angle would block a corridor or doorway with its beam
static qboolean BotGetTripmineBeam(bot_t &pBot, const Vector &v_src, const Vector &v_angle, Vector &v_origin, Vector &v_end)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_forward = UTIL_AnglesToForward(v_angle);
   TraceResult tr;

   // mine is placed on wall within 128 units
   UTIL_TraceLine(v_src, v_src + v_forward * 120.0f, dont_ignore_monsters, pEdict, &tr);

   // only on world, mine falls off when the entity moves
   if (tr.flFraction >= 1.0f || tr.fStartSolid || !FNullEnt(tr.pHit))
      return FALSE;

   Vector v_normal = tr.vecPlaneNormal;
   if (fabs(v_normal.z) > 0.01f || DotProduct(v_normal, v_forward) > -0.9f)
      return FALSE;

   v_origin = tr.vecEndPos + v_normal * 8.0f;

   UTIL_TraceLine(v_origin, v_origin + v_normal * 2048.0f, ignore_monsters, pEdict, &tr);
   v_end = tr.vecEndPos;

   float length = (v_end - v_origin).Length();
   if (length < 48.0f || length > 400.0f)
      return FALSE;

   // standing player must hit the beam and ducking bot must fit under it
   for (float distance = 24.0f; distance < length; distance += 32.0f)
   {
      Vector v_point = v_origin + v_normal * distance;

      UTIL_TraceLine(v_point, v_point - Vector(0, 0, 70), ignore_monsters, pEdict, &tr);

      if (tr.flFraction >= 1.0f || tr.flFraction * 70.0f < 48.0f)
         return FALSE;
   }

   return !IsBeamInReachOfDoor(v_origin, v_end);
}


static qboolean BotIsGoodTimeForTripmine(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if (!BotIsCarryingWeapon(pBot, VALVE_WEAPON_TRIPMINE) || pBot.pBotEnemy != NULL ||
       pBot.f_last_time_attacked > gpGlobals->time - 3.0f || pBot.pBotPickupItem != NULL ||
       pBot.f_pause_time > gpGlobals->time || pBot.f_satchel_detonate_time > 0 || BotIsDetonatingSatchel(pBot))
      return FALSE;

   if (!pBot.b_on_ground || pBot.b_on_ladder || pBot.b_in_water || pBot.b_ducking ||
       pBot.b_use_button || pBot.b_use_health_station || pBot.b_use_HEV_station)
      return FALSE;

   if (pBot.curr_waypoint_index == -1 || (waypoints[pBot.curr_waypoint_index].flags &
       (W_FL_LADDER | W_FL_CROUCH | W_FL_LIFT_START | W_FL_LIFT_END | W_FL_TELEPORT)))
      return FALSE;

   // walk away from the mine to direction where bot is already going to
   return pEdict->v.velocity.Make2D().Length() > 100.0f;
}


// Returns -1 when bot has already placed all mines it is allowed to
static int BotFindFreeTripmineSlot(bot_t &pBot)
{
   for (int i = 0; i < MAX_OWN_TRIPMINES; i++)
      if (!BotOwnTripmineExists(pBot.own_tripmines[i]))
         return i;

   return -1;
}


static qboolean BotHasTeamTripmineNear(bot_t &pBot, const Vector &v_origin)
{
   const own_tripmine_t *mine;
   int index = 0;

   while ((mine = BotNextTeamTripmine(pBot, index)) != NULL)
      if ((mine->v_origin - v_origin).Length() < 400.0f)
         return TRUE;

   return FALSE;
}


static void BotStopDeployingTripmine(bot_t &pBot, const char *reason)
{
   int prev_id = pBot.tripmine_prev_weapon_id;

   BotTrace(pBot, "tripmine: %s", reason);

   pBot.f_tripmine_deploy_end = 0;
   pBot.current_weapon_index = -1;

   if (prev_id > 0 && prev_id < MAX_WEAPONS && prev_id != VALVE_WEAPON_TRIPMINE && BotIsCarryingWeapon(pBot, prev_id))
      UTIL_SelectItem(pBot.pEdict, weapon_defs[prev_id].szClassname);
}


static qboolean BotRememberPlacedTripmine(bot_t &pBot)
{
   edict_t *pMine = NULL;

   while ((pMine = UTIL_FindEntityByClassname(pMine, "monster_tripmine")) != NULL)
   {
      int slot = BotFindFreeTripmineSlot(pBot);
      TraceResult tr;

      if (slot == -1 || pMine->v.owner != pBot.pEdict || BotIsTeamTripmine(pBot, pMine))
         continue;

      Vector v_dir = UTIL_AnglesToForward(pMine->v.angles);
      UTIL_TraceLine(pMine->v.origin, pMine->v.origin + v_dir * 2048.0f, ignore_monsters, pMine, &tr);

      own_tripmine_t &mine = pBot.own_tripmines[slot];
      mine.pEdict = pMine;
      mine.v_origin = pMine->v.origin;
      mine.v_end = tr.vecEndPos;
      mine.f_time = gpGlobals->time;
      return TRUE;
   }

   return FALSE;
}


// Place tripmine on wall beside the route when there is no enemy, returns TRUE when bot is busy with it
qboolean BotDeployTripmine(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_origin, v_end;

   if (pBot.f_tripmine_deploy_end <= 0)
   {
      if (pBot.f_tripmine_search_time > gpGlobals->time || !BotIsGoodTimeForTripmine(pBot))
         return FALSE;

      pBot.f_tripmine_search_time = gpGlobals->time + 0.2f;

      Vector v_angle(0, UTIL_VecToAngles(pEdict->v.velocity).y + (RANDOM_LONG2(0, 1) ? 90.0f : -90.0f), 0);

      // bot slides forward when stopping
      Vector v_stop = GetGunPosition(pEdict) + Vector(pEdict->v.velocity.x, pEdict->v.velocity.y, 0) * 0.2f;

      // explosion sets off other mines nearby
      if (!BotGetTripmineBeam(pBot, v_stop, v_angle, v_origin, v_end) ||
          BotFindFreeTripmineSlot(pBot) == -1 || BotHasTeamTripmineNear(pBot, v_origin))
         return FALSE;

      // straight towards the wall
      pEdict->v.ideal_yaw = UTIL_WrapAngle(UTIL_VecToAngles(v_origin - v_end).y);

      pBot.f_tripmine_deploy_end = gpGlobals->time + 3.0f;
      if (pBot.current_weapon.iId != VALVE_WEAPON_TRIPMINE)
         pBot.tripmine_prev_weapon_id = pBot.current_weapon.iId;
      UTIL_SelectItem(pEdict, "weapon_tripmine");
   }
   else if (BotRememberPlacedTripmine(pBot))
   {
      pBot.f_tripmine_search_time = gpGlobals->time + RANDOM_FLOAT2(10.0f, 20.0f);
      BotStopDeployingTripmine(pBot, "placed");
      return FALSE;
   }
   else if (pBot.f_tripmine_deploy_end <= gpGlobals->time || pBot.pBotEnemy != NULL ||
            pBot.f_last_time_attacked > gpGlobals->time - 1.0f || !BotIsCarryingWeapon(pBot, VALVE_WEAPON_TRIPMINE))
   {
      pBot.f_tripmine_search_time = gpGlobals->time + 5.0f;
      BotStopDeployingTripmine(pBot, pBot.f_tripmine_deploy_end <= gpGlobals->time ? "timeout" : "interrupted");
      return FALSE;
   }

   pEdict->v.idealpitch = 0;
   pBot.f_move_speed = 0;
   pBot.f_pause_time = gpGlobals->time + 0.1f;
   pBot.f_waypoint_time = gpGlobals->time;

   if (pBot.current_weapon.iId == VALVE_WEAPON_TRIPMINE && fabs(pEdict->v.v_angle.x) < 3.0f &&
       fabs(UTIL_WrapAngle(pEdict->v.v_angle.y - pEdict->v.ideal_yaw)) < 5.0f)
   {
      if (BotGetTripmineBeam(pBot, GetGunPosition(pEdict), pEdict->v.v_angle, v_origin, v_end))
         pEdict->v.button |= IN_ATTACK;
      else if (pEdict->v.velocity.Length() < 1.0f)
      {
         pBot.f_tripmine_search_time = gpGlobals->time + 1.0f;
         BotStopDeployingTripmine(pBot, "bad place");
         return FALSE;
      }
   }

   return TRUE;
}


// Combat code selects the weapon, but mine may have been placed just before
void BotInterruptTripmine(bot_t &pBot)
{
   if (pBot.f_tripmine_deploy_end <= 0)
      return;

   if (BotRememberPlacedTripmine(pBot))
      pBot.f_tripmine_search_time = gpGlobals->time + RANDOM_FLOAT2(10.0f, 20.0f);
   pBot.f_tripmine_deploy_end = 0;
}


// Is place so close to beam that bot has to duck there?
qboolean BotIsNearTeamTripmine(bot_t &pBot, const Vector &v_place, float margin, float min_age)
{
   const own_tripmine_t *next;
   int index = 0;

   while ((next = BotNextTeamTripmine(pBot, index)) != NULL)
   {
      const own_tripmine_t &mine = *next;

      if (mine.f_time + min_age > gpGlobals->time || fabs(mine.v_origin.z - v_place.z) > 100.0f)
         continue;

      Vector2D v_beam = (mine.v_end - mine.v_origin).Make2D();
      Vector2D v_bot = (v_place - mine.v_origin).Make2D();
      float length_square = DotProduct(v_beam, v_beam);
      float along = (length_square > 1.0f) ? DotProduct(v_bot, v_beam) / length_square : 0.0f;
      Vector2D v_away = v_bot - v_beam * (along < 0 ? 0 : (along > 1 ? 1 : along));

      // ducking takes 0.4 seconds, also when leaving as bot can turn back suddenly
      if (v_away.Length() < 180.0f + margin)
         return TRUE;
   }

   return FALSE;
}


// Tripmines are placed so that bots of the same team can pass them by ducking
void BotDuckUnderTeamTripmines(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // ducking does not help on ladder, and would change the jump
   if (pBot.b_on_ladder || pBot.jump_state == JUMP_FLYING)
      return;

   // mine is activated 2.5 seconds after placing
   if (!BotIsNearTeamTripmine(pBot, pEdict->v.origin, 0.0f, 1.5f))
      return;

   // jump is needed for climbing out of water
   if (!pBot.b_in_water)
      pEdict->v.button &= ~IN_JUMP;
   pEdict->v.button |= IN_DUCK;
}


qboolean BotShootTripmine( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;
   qboolean ret;

   if (!pBot.b_shoot_tripmine)
     return FALSE;
   if (FNullEnt(pBot.tripmine_edict))
     return FALSE;

   // Shoot tripmine only if bot does not have target
   if (pBot.pBotEnemy != NULL)
     return FALSE;

   // aim at the tripmine and fire the glock...
   Vector v_enemy = pBot.v_tripmine - GetGunPosition( pEdict );
   Vector enemy_angle = UTIL_VecToAngles(v_enemy);

   pEdict->v.idealpitch = UTIL_WrapAngle(-enemy_angle.x);
   pEdict->v.ideal_yaw = UTIL_WrapAngle(enemy_angle.y);

   //TODO: check if glock is available!!!!
   // if not try find another weapon which can do this (type: WEAPON_FIRE or FIRE_ZOOM).
   //TODO: or maybe throw grenade????
   pBot.pBotEnemy = pBot.tripmine_edict;
   ret = BotFireWeapon( v_enemy, pBot, VALVE_WEAPON_GLOCK );
   pBot.pBotEnemy = NULL;
   return ret;
}
