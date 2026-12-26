//
// JK_Botti - be more human!
//
// bot.cpp
//

#include <string.h>

#include <malloc.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "bot_func.h"
#include "waypoint.h"
#include "bot_weapons.h"
#include "bot_skill.h"
#include "bot_config_init.h"
#include "bot_name_sanitize.h"
#include "bot_trace.h"
#include "bot_stats.h"
#include "bot_jump.h"
#include "bot_camp.h"
#include "bot_lift.h"
#include "bot_teleport.h"

#include <sys/types.h>
#include <sys/stat.h>


extern WAYPOINT waypoints[MAX_WAYPOINTS];
extern int num_waypoints;  // number of waypoints currently in use
extern int default_bot_skill;
extern int bot_add_level_tag;
extern int bot_chat_percent;
extern int bot_taunt_percent;
extern int bot_whine_percent;
extern int bot_endgame_percent;
extern int bot_logo_percent;
extern int bot_chat_tag_percent;
extern int bot_chat_drop_percent;
extern int bot_chat_swap_percent;
extern int bot_chat_lower_percent;
extern qboolean b_random_color;
extern qboolean debug_minmax;

extern qboolean g_in_intermission;

extern bot_chat_t bot_chat[MAX_BOT_CHAT];
extern bot_chat_t bot_whine[MAX_BOT_CHAT];
extern int bot_chat_count;
extern int bot_whine_count;
extern int recent_bot_chat[];
extern int recent_bot_whine[];
extern qboolean checked_teamplay;
extern qboolean is_team_play;
extern float bot_think_spf;
extern int team_balancetype;
extern char *team_blockedlist;

extern char g_team_list[TEAMPLAY_TEAMLISTLENGTH];
extern char g_team_names[MAX_TEAMS][MAX_TEAMNAME_LENGTH];
extern int g_team_scores[MAX_TEAMS];
extern int g_num_teams;
extern qboolean g_team_limit;

extern int number_skins;
extern skin_t bot_skins[MAX_SKINS];

bot_t bots[32];   // max of 32 bots in a game
qboolean b_observer_mode = FALSE;
qboolean b_botdontshoot = FALSE;


//
static qboolean BotLowHealth( bot_t &pBot )
{
   return(pBot.pEdict->v.health + 0.8f * pBot.pEdict->v.armorvalue < VALVE_MAX_NORMAL_HEALTH * 0.5f);
}


//
void BotKick(bot_t &pBot)
{
   char cmd[64];

   if(pBot.userid <= 0)  // user id filled in yet?
      pBot.userid = GETPLAYERUSERID(pBot.pEdict);

   JKASSERT(pBot.is_used == FALSE);
   JKASSERT(FNullEnt(pBot.pEdict));
   JKASSERT(pBot.userid <= 0);

   safevoid_snprintf(cmd, sizeof(cmd), "kick # %d\n", pBot.userid);

   SERVER_COMMAND(cmd);  // kick the bot using 'kick # <userid>'
   SERVER_EXECUTE();
}


//
static void BotSpawnInit_TimersAndPhysics( bot_t &pBot )
{
   pBot.f_recoil = 0;

   pBot.v_prev_origin = Vector(9999.0, 9999.0, 9999.0);
   pBot.f_speed_check_time = gpGlobals->time;

   pBot.f_waypoint_time = 0.0;
   pBot.f_waypoint_heading_time = 0.0;
   pBot.curr_waypoint_index = -1;
   pBot.prev_waypoint_index[0] = -1;
   pBot.prev_waypoint_index[1] = -1;
   pBot.prev_waypoint_index[2] = -1;
   pBot.prev_waypoint_index[3] = -1;
   pBot.prev_waypoint_index[4] = -1;

   pBot.f_random_waypoint_time = gpGlobals->time;
   pBot.waypoint_goal = -1;
   pBot.wpt_goal_type = WPT_GOAL_NONE;
   pBot.trace_last_stuck_wpt = -2;
   pBot.stats.b_last_known = FALSE;
   pBot.stats.b_riding_lift = FALSE;
   pBot.b_narrow_path = FALSE;
   pBot.v_prev_waypoint_origin = Vector(0, 0, 0);
   pBot.f_waypoint_goal_time = 0.0;
   pBot.prev_waypoint_distance = 0.0;
   pBot.prev_distance_waypoint = -1;
   pBot.f_last_item_found = 0.0;
   pBot.f_item_heading_time = 0.0;
   pBot.pBotPickupItem = NULL;
   pBot.pIgnoredItem = NULL;
   pBot.f_ignore_item_time = 0.0;
   pBot.f_enemy_found_time = 0.0;

   pBot.pTrackSoundEdict = NULL;
   pBot.f_track_sound_time = 0.0;
   pBot.f_sound_goal_check_time = 0.0;
   pBot.last_sound_goal_waypoint = -1;
   pBot.f_last_sound_goal_time = 0.0;

   memset(pBot.exclude_points, -1, sizeof(pBot.exclude_points));

   pBot.b_on_ground = 0;
   pBot.b_on_ladder = 0;
   pBot.b_in_water = 0;
   pBot.b_ducking = 0;
   pBot.b_has_enough_ammo_for_good_weapon = 0;
   pBot.b_only_has_weak_weapons = 0;
   pBot.b_low_health = 0;

   pBot.f_frame_accumulator = bot_think_spf;
}


static void BotSpawnInit_CombatState( bot_t &pBot )
{
   pBot.f_last_time_attacked = -10.0f;  // map time starts near zero

   pBot.eagle_secondary_state = 0;

   pBot.pBotEnemy = NULL;
   pBot.f_bot_see_enemy_time = gpGlobals->time;
   pBot.v_bot_see_enemy_origin = Vector(-99999,-99999,-99999);
   pBot.f_next_find_visible_sound_enemy_time = 0.0f;

   pBot.f_duck_time = 0.0;

   pBot.f_random_jump_time = 0.0;
   pBot.f_random_jump_duck_time = 0.0;
   pBot.f_random_jump_duck_end = 0.0;
   pBot.f_random_duck_time = 0.0;
   pBot.prev_random_type = 0;

   pBot.f_sniper_aim_time = 0.0;
   pBot.camp_type = WPT_GOAL_NONE;
   pBot.f_next_camp_time = gpGlobals->time;

   pBot.lift_avoided = -1;
   pBot.f_lift_avoid_time = 0;
   pBot.f_lift_hold_start = 0;
   pBot.f_lift_hold_time = 0;
   pBot.f_lift_use_time = 0;
   pBot.lift_index = -1;
   pBot.v_last_origin = Vector(0, 0, 0);
   pBot.v_last_velocity = Vector(0, 0, 0);
   pBot.b_last_origin_known = FALSE;
   pBot.teleport_avoided = -1;
   pBot.f_teleport_avoid_time = 0;
   pBot.pLiftControl = NULL;

   pBot.f_shoot_time = gpGlobals->time;
   pBot.f_primary_charging = -1.0;
   pBot.f_secondary_charging = -1.0;
   pBot.f_satchel_throw_time = 0;
   pBot.satchel_throw_ammo = 0;
   pBot.f_satchel_detonate_time = 0;
   pBot.f_satchel_check_time = 0;
   pBot.b_satchel_detonating = FALSE;
   pBot.f_enemy_hidden_time = 0;
   pBot.f_handgrenade_ready_time = 0;
   pBot.charging_weapon_id = 0;
   pBot.f_tripmine_search_time = gpGlobals->time + 5.0f;
   pBot.f_tripmine_deploy_end = 0;
   pBot.tripmine_prev_weapon_id = 0;
   pBot.f_grenade_search_time = 0.0;
   pBot.f_grenade_found_time = 0.0;
   pBot.satchel_retreats = 0;
   pBot.current_weapon_index = -1;
   pBot.current_opt_distance = 99999.0;

   pBot.f_pause_time = 0.0;
   pBot.f_sound_update_time = 0.0;
}


static void BotSpawnInit_SpecialAbilities( bot_t &pBot )
{
   pBot.b_longjump_do_jump = FALSE;
   pBot.b_longjump = FALSE;
   pBot.f_combat_longjump = 0.0;
   pBot.f_longjump_time = 0.0;

   pBot.jump_state = JUMP_NONE;
   pBot.f_jump_retry_time = 0.0;
   pBot.jump_goal = -1;
   pBot.b_jump_for_goal = FALSE;
   pBot.jump_launch_waypoint = -1;
   pBot.b_gaussjump_for_goal = FALSE;
   pBot.b_drop_for_goal = FALSE;
   pBot.b_runjump_for_goal = FALSE;
   pBot.f_jump_health = 0.0;
   pBot.f_gauss_charge_start = 0.0;
   pBot.gauss_charge_ammo = 0;
   pBot.f_gauss_hold_time = 0.0;
   pBot.f_combat_gaussjump_time = 0.0;

   pBot.b_see_tripmine = FALSE;
   pBot.b_shoot_tripmine = FALSE;
   pBot.v_tripmine = Vector(0,0,0);
   pBot.tripmine_edict = NULL;

   pBot.b_use_health_station = FALSE;
   pBot.f_use_health_time = 0.0;
   pBot.b_use_HEV_station = FALSE;
   pBot.f_use_HEV_time = 0.0;

   pBot.b_use_button = FALSE;
   pBot.f_use_button_time = 0;
   pBot.b_lift_moving = FALSE;

   pBot.v_use_target = Vector(0,0,0);
}


static void BotSpawnInit_BehaviorAndInventory( bot_t &pBot )
{
   pBot.blinded_time = 0.0;
   pBot.f_max_speed = CVAR_GET_FLOAT("sv_maxspeed");
   pBot.f_prev_speed = 0.0;  // fake "paused" since bot is NOT stuck
   pBot.f_find_item = 0.0;
   pBot.b_not_maxspeed = FALSE;

   pBot.ladder_dir = LADDER_UNKNOWN;
   pBot.f_ladder_blocked_time = 0.0;
   pBot.f_ladder_wait_start = -1.0;
   pBot.f_ladder_wait_time = -1.0;
   pBot.f_ladder_progress_time = 0.0;
   pBot.f_ladder_progress_height = 0.0;
   pBot.f_end_use_ladder_time = 0.0;
   pBot.f_ladder_jump_time = -1.0;
   pBot.waypoint_top_of_ladder = FALSE;

   pBot.f_wall_check_time = 0.0;
   pBot.f_wall_on_right = 0.0;
   pBot.f_wall_on_left = 0.0;
   pBot.f_dont_avoid_wall_time = 0.0;
   pBot.f_look_for_waypoint_time = 0.0;
   pBot.f_jump_time = 0.0;
   pBot.f_drop_check_time = 0.0;

   // pick a wander direction (50% of the time to the left, 50% to the right)
   pBot.wander_dir = (RANDOM_LONG2(1, 100) <= 50) ? WANDER_LEFT : WANDER_RIGHT;

   pBot.f_move_direction = 1;
   pBot.f_strafe_direction = 0.0;  // not strafing
   pBot.f_strafe_time = 0.0;

   pBot.f_exit_water_time = 0.0;
   pBot.f_enter_water_time = 0.0;
   pBot.f_last_water_time = 0.0;
   pBot.f_leave_water_time = 0.0;
   pBot.f_leave_water_retry_time = 0.0;

   pBot.b_spray_logo = FALSE;

   pBot.f_reaction_target_time = 0.0;

   pBot.b_set_special_shoot_angle = FALSE;
   pBot.f_special_shoot_angle = 0.0;

   pBot.f_weaponchange_time = 0.0;

   pBot.f_pause_look_time = 0.0;

   pBot.f_current_hearing_sensitivity = -1;

   memset(&(pBot.current_weapon), 0, sizeof(pBot.current_weapon));
   memset(&(pBot.m_rgAmmo), 0, sizeof(pBot.m_rgAmmo));
}


static void BotSpawnInit( bot_t &pBot )
{
   BotSpawnInit_TimersAndPhysics(pBot);
   BotSpawnInit_CombatState(pBot);
   BotSpawnInit_SpecialAbilities(pBot);
   BotSpawnInit_BehaviorAndInventory(pBot);
}


static void BotPickLogo(bot_t &pBot)
{
   qboolean used;
   int logo_index;
   int check_count;
   int index;

   pBot.logo_name[0] = 0;

   if (num_logos == 0)
      return;

   logo_index = RANDOM_LONG2(1, num_logos) - 1;  // zero based

   // check make sure this name isn't used
   used = TRUE;
   check_count = 0;

   while ((used) && (check_count < MAX_BOT_LOGOS))
   {
      used = FALSE;

      for (index=0; index < 32; index++)
      {
         if (bots[index].is_used)
         {
            if (strcmp(bots[index].logo_name, bot_logos[logo_index]) == 0)
            {
               used = TRUE;
            }
         }
      }

      if (used)
         logo_index++;

      if (logo_index >= num_logos)
         logo_index = 0;

      check_count++;
   }

   safe_strcopy(pBot.logo_name, sizeof(pBot.logo_name), bot_logos[logo_index]);
}


static void BotSprayLogo(bot_t &pBot)
{
   edict_t * pEntity = pBot.pEdict;
   char *logo_name = pBot.logo_name;

   int index;
   TraceResult pTrace;
   Vector v_src, v_dest;

   v_src = pEntity->v.origin + pEntity->v.view_ofs;
   v_dest = v_src + UTIL_AnglesToForward(pEntity->v.v_angle) * 80;
   UTIL_TraceMove( v_src, v_dest, ignore_monsters, pEntity->v.pContainingEntity, &pTrace );

   index = DECAL_INDEX(logo_name);

   if (index < 0)
      return;

   if ((pTrace.pHit) && (pTrace.flFraction < 1.0f))
   {
      if (pTrace.pHit->v.solid != SOLID_BSP)
         return;

      MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );

      if (index > 255)
      {
         WRITE_BYTE( TE_WORLDDECALHIGH);
         index -= 256;
      }
      else
         WRITE_BYTE( TE_WORLDDECAL );

      WRITE_COORD( pTrace.vecEndPos.x );
      WRITE_COORD( pTrace.vecEndPos.y );
      WRITE_COORD( pTrace.vecEndPos.z );
      WRITE_BYTE( index );

      MESSAGE_END();

      EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "player/sprayer.wav", 1.0, ATTN_NORM, 0, 100);
   }
}


static void BotPickName( char *name_buffer, int sizeof_name_buffer )
{
   int name_index, index;
   qboolean used;
   edict_t *pPlayer;
   int attempts = 0;

   if (number_names == 0)
   {
      safe_strcopy(name_buffer, sizeof_name_buffer, "Bot");
      return;
   }

   name_index = RANDOM_LONG2(1, number_names) - 1;  // zero based

   // check make sure this name isn't used
   used = TRUE;

   while (used)
   {
      used = FALSE;

      for (index = 1; index <= gpGlobals->maxClients; index++)
      {
         pPlayer = INDEXENT(index);

         if (pPlayer && !pPlayer->free && !FBitSet(pPlayer->v.flags, FL_PROXY))
         {
            const char * netname = STRING(pPlayer->v.netname);

            //check if bot name is [lvlX]name format...
            if (strncmp(netname, "[lvl", 4) == 0 && netname[4] >= '1' && netname[4] <= '5' && netname[5] == ']')
               netname += 6;

            if (strcmp(bot_names[name_index], netname) == 0)
            {
               used = TRUE;
               break;
            }
         }
      }

      if (used)
      {
         name_index++;

         if (name_index == number_names)
            name_index = 0;

         attempts++;

         if (attempts == number_names)
            used = FALSE;  // break out of loop even if already used
      }
   }

   safe_strcopy(name_buffer, sizeof_name_buffer, bot_names[name_index]);
}


//
static qboolean TeamInTeamBlockList(const char * teamname)
{
   if(!team_blockedlist)
      team_blockedlist = strdup("");

   // make a copy because strtok is destructive
   int slen = strlen(team_blockedlist);
   if (slen > 4096)
      slen = 4096;
   char * blocklist = (char*)alloca(slen+1);
   memcpy(blocklist, team_blockedlist, slen);
   blocklist[slen] = '\0';

   char *pName = strtok( blocklist, ";" );
   while ( pName != NULL && *pName)
   {
      if(!stricmp(teamname, pName))
      {
         //UTIL_ConsolePrintf("in block list: %s", pName);
         return(TRUE);
      }

      pName = strtok( NULL, ";" );
   }

   return(FALSE);
}


//
static int GetSpecificTeam_CountTeamMembers(int team_index, qboolean only_count_bots)
{
   int count = 0;
   char teamname[MAX_TEAMNAME_LENGTH];

   // collect player counts for team
   for(int j = 1; j <= gpGlobals->maxClients; j++)
   {
      edict_t * pClient = INDEXENT(j);

      // skip unactive clients
      if(!pClient || pClient->free || FNullEnt(pClient) || GETPLAYERUSERID(pClient) <= 0 || STRING(pClient->v.netname)[0] == 0)
         continue;

      // only count bots? skip non-bots
      if(only_count_bots && UTIL_GetBotIndex(pClient) == -1)
         continue;

      // match team
      if(!stricmp(UTIL_GetTeam(pClient, teamname, sizeof(teamname)), g_team_names[team_index]))
      {
         count++;
      }
   }

   return count;
}


//
static void GetSpecificTeam_CompareAndTrack(int count, int i, qboolean get_smallest, int &find_count, int &find_index)
{
   if(get_smallest)
   {
      // smaller?
      if(count < find_count)
      {
         find_count = count;
         find_index = i;
      }
   }
   else
   {
      // larger?
      if(count > find_count)
      {
         find_count = count;
         find_index = i;
      }
   }
}


//
char * GetSpecificTeam(char * teamstr, size_t slen, qboolean get_smallest, qboolean get_largest, qboolean only_count_bots)
{
   if(!!get_smallest + !!get_largest != 1)
      return(NULL);

   // get team
   int find_index = -1;
   int find_count = get_smallest ? 9999 : -1;

   for(int i = 0; i < g_num_teams; i++)
   {
      if(*g_team_names[i] && !TeamInTeamBlockList(g_team_names[i]))
      {
         int count = GetSpecificTeam_CountTeamMembers(i, only_count_bots);

         GetSpecificTeam_CompareAndTrack(count, i, get_smallest, find_count, find_index);
      }
   }

   // got it?
   if(find_index != -1)
   {
      if(get_largest && find_count == 0)
         return(NULL);

      safe_strcopy(teamstr, slen, g_team_names[find_index]);
      return(teamstr);
   }

   return(NULL);
}


//
static int GetTeamIndex( const char *pTeamName )
{
   if ( pTeamName && *pTeamName != 0 )
   {
      // try to find existing team
      for ( int tm = 0; tm < g_num_teams; tm++ )
      {
         if ( !stricmp( g_team_names[tm], pTeamName ) )
            return tm;
      }
   }

   return -1;   // No match
}


//
static void RecountTeams(void)
{
   if(!is_team_play)
      return;

   // Construct teams list
   char teamlist[TEAMPLAY_TEAMLISTLENGTH];
   char *pName;

   // loop through all teams, recounting everything
   g_num_teams = 0;

   // Copy all of the teams from the teamlist
   // make a copy because strtok is destructive
   safe_strcopy(teamlist, sizeof(teamlist), g_team_list);

   pName = teamlist;
   pName = strtok( pName, ";" );
   while ( pName != NULL && *pName )
   {
      if ( GetTeamIndex( pName ) < 0 )
      {
         safe_strcopy(g_team_names[g_num_teams], sizeof(g_team_names[g_num_teams]), pName);
         g_num_teams++;

         if(g_num_teams == MAX_TEAMS)
            break;
      }

      pName = strtok( NULL, ";" );
   }

   if ( g_num_teams < 2 )
   {
      g_num_teams = 0;
      g_team_limit = FALSE;
   }

   // Sanity check
   memset( g_team_scores, 0, sizeof(g_team_scores) );

   // loop through all clients
   for ( int i = 1; i <= gpGlobals->maxClients; i++ )
   {
      edict_t * plr = INDEXENT(i);

      if(!plr || plr->free || FNullEnt(plr) || GETPLAYERUSERID(plr) <= 0 || STRING(plr->v.netname)[0] == 0)
         continue;

      char teamname[MAX_TEAMNAME_LENGTH];
      const char *pTeamName;

      pTeamName = UTIL_GetTeam(plr, teamname, sizeof(teamname));

      // try add to existing team
      int tm = GetTeamIndex( pTeamName );

      if ( tm < 0 ) // no team match found
      {
         if ( !g_team_limit && g_num_teams < MAX_TEAMS)
         {
            // add to new team
            tm = g_num_teams;
            g_num_teams++;
            g_team_scores[tm] = 0;
            safe_strcopy(g_team_names[tm], sizeof(g_team_names[tm]), pTeamName);
         }
      }

      if ( tm >= 0 )
      {
         g_team_scores[tm] += (int)plr->v.frags;
      }
   }
}


//
void BotCheckTeamplay(void)
{
   float f_team_play = CVAR_GET_FLOAT("mp_teamplay");  // teamplay enabled?

   if (f_team_play > 0.0f)
      is_team_play = TRUE;
   else
      is_team_play = FALSE;

   checked_teamplay = TRUE;

   // get team list, exactly as in teamplay_gamerules.cpp
   if(is_team_play)
   {
      safe_strcopy(g_team_list, sizeof(g_team_list), CVAR_GET_STRING("mp_teamlist"));

      edict_t *pWorld = INDEXENT(0);
      if ( pWorld && pWorld->v.team )
      {
         if ( CVAR_GET_FLOAT("mp_teamoverride") != 0.0f )
         {
            const char *pTeamList = STRING(pWorld->v.team);
            if ( pTeamList && *pTeamList )
            {
               safe_strcopy(g_team_list, sizeof(g_team_list), pTeamList);
            }
         }
      }

      // Has the server set teams
      g_team_limit = ( *g_team_list != 0 );

      RecountTeams();
   }
   else
   {
      g_team_list[0] = 0;
      g_team_limit = FALSE;

      memset(g_team_names, 0, sizeof(g_team_names));
   }
}


static void BotCreate_SelectSkin(const char *skin, char *c_skin, int sizeof_c_skin)
{
   char balanceskin[MAX_TEAMNAME_LENGTH];
   int max_skin_index = number_skins;

   // balance teams, ignore input skin
   if(is_team_play && team_balancetype >= 1 && g_team_limit)
   {
      RecountTeams();

      // get smallest team
      if(GetSpecificTeam(balanceskin, sizeof(balanceskin), TRUE, FALSE, FALSE))
      {
         if (skin != NULL && skin[0] != '\0')
            UTIL_ConsolePrintf("[warning] Teambalance overriding input model '%s' with '%s'", skin, balanceskin);

         skin = balanceskin;
      }
   }

   if (skin == NULL || skin[0] == '\0')
   {
      int index = RANDOM_LONG2(0, number_skins-1);

      // check if this skin has already been used...
      while (bot_skins[index].skin_used == TRUE)
      {
         index++;

         if (index == max_skin_index)
            index = 0;
      }

      bot_skins[index].skin_used = TRUE;

      // check if all skins are now used...
      int i;
      for (i = 0; i < max_skin_index; i++)
      {
         if (bot_skins[i].skin_used == FALSE)
            break;
      }

      // if all skins are used, reset used to FALSE for next selection
      if (i == max_skin_index)
      {
         for (i = 0; i < max_skin_index; i++)
            bot_skins[i].skin_used = FALSE;
      }

      safe_strcopy(c_skin, sizeof_c_skin, bot_skins[index].model_name);
   }
   else
   {
      safe_strcopy(c_skin, sizeof_c_skin, skin);
   }

   for (int i = 0; c_skin[i] != 0; i++)
      c_skin[i] = tolower( (unsigned char)c_skin[i] );  // convert to all lowercase
}


static qboolean BotCreate_ValidateModelFile(const char *c_skin)
{
   // check existance of player model file only on listenserver, dedicated server doesn't _need_ model.
   if(!IS_DEDICATED_SERVER())
   {
      int max_skin_index = number_skins;
      qboolean found = FALSE;
      int index = 0;

      while ((!found) && (index < max_skin_index))
      {
         if (strcmp(c_skin, bot_skins[index].model_name) == 0)
            found = TRUE;
         else
            index++;
      }

      if (found == FALSE)
      {
         char dir_name[128];
         char filename[256];

         struct stat stat_str;

         GetGameDir(dir_name);

         safevoid_snprintf(filename, sizeof(filename), "%s/models/player/%s", dir_name, c_skin);

         if (stat(filename, &stat_str) != 0)
         {
            safevoid_snprintf(filename, sizeof(filename), "valve/models/player/%s", c_skin);

            if (stat(filename, &stat_str) != 0)
            {
               UTIL_ConsolePrintf("model \"%s\" is unknown.\n", c_skin );
               UTIL_ConsolePrintf("use barney, gina, gman, gordon, helmet, hgrunt,\n");
               UTIL_ConsolePrintf("    recon, robo, scientist, or zombie\n");
               return FALSE;
            }
         }
      }
   }

   return TRUE;
}


static void BotCreate_SelectName(const char *name, const char *c_skin,
   char *c_name, int sizeof_c_name)
{
   if ((name != NULL) && (*name != 0))
   {
      safe_strcopy(c_name, sizeof_c_name, name);
   }
   else
   {
      if (number_names > 0)
         BotPickName( c_name, sizeof_c_name );
      else
      {
         // copy the name of the model to the bot's name...
         safe_strcopy(c_name, sizeof_c_name, c_skin);
      }
   }
}


static void BotCreate_ProcessSkillAndColors(int &skill, int &top_color,
   int &bottom_color, qboolean &got_skill_arg, char *c_topcolor,
   int sizeof_topcolor, char *c_bottomcolor, int sizeof_bottomcolor)
{
   if (skill >= 1 && skill <= 5)
   {
      got_skill_arg = TRUE;
   }
   if (skill < 1 || skill > 5)
   {
      skill = default_bot_skill;
      got_skill_arg = FALSE;
   }

   if ((top_color < 0) || (top_color > 255))
      top_color = RANDOM_LONG2(0, 255);
   if ((bottom_color < 0) || (bottom_color > 255))
      bottom_color = RANDOM_LONG2(0, 255);

   safevoid_snprintf(c_topcolor, sizeof_topcolor, "%d", top_color);
   safevoid_snprintf(c_bottomcolor, sizeof_bottomcolor, "%d", bottom_color);
}


static void BotCreate_SanitizeNameAndTags(char *c_name, int sizeof_c_name,
   int &skill, qboolean got_skill_arg)
{
   // remove any illegal characters from name...
   bot_name_sanitize(c_name);

   // Bug fix: remove "(1)" tags from name, HLDS adds "(1)" on duplicated names (and "(2), (3), ...")
   bot_name_strip_hlds_tag(c_name);

   // Bug fix: remove [lvlX] tags always
   {
      int tag_skill = 0;
      bot_name_strip_skill_tag(c_name, got_skill_arg ? NULL : &tag_skill);
      if(tag_skill)
         skill = tag_skill;
   }

   //
   if(bot_add_level_tag)
   {
      char tmp[BOT_NAME_LEN];

      safevoid_snprintf(tmp, sizeof(tmp), "[lvl%d]%s", skill, c_name);
      tmp[sizeof(tmp)-1] = 0;  // make sure c_name is null terminated
      safe_strcopy(c_name, sizeof_c_name, tmp);
      c_name[sizeof_c_name-1] = 0;  // make sure c_name is null terminated
   }
}


static int BotCreate_CreateFakeClient(char *c_name, char *c_skin,
   char *c_topcolor, char *c_bottomcolor, int top_color,
   int bottom_color, edict_t *&BotEnt)
{
   if(UTIL_GetBotCount() < 32)
      BotEnt = (*g_engfuncs.pfnCreateFakeClient)( c_name );
   else
      BotEnt = NULL;

   if (FNullEnt( BotEnt ))
   {
      UTIL_ConsolePrintf("%s\n", "Max. Players reached. Can't create bot!");
      return -1;
   }

   char ptr[128];  // allocate space for message from ClientConnect
   char *infobuffer;
   int clientIndex;

   UTIL_ConsolePrintf("Creating bot...\n");

   int index = 0;
   while ((index < 32) && (bots[index].is_used))
      index++;

   if (index == 32)
   {
      UTIL_ConsolePrintf("Can't create bot!\n");
      return -1;
   }

   // create the player entity by calling MOD's player function
   // (from LINK_ENTITY_TO_CLASS for player object)

   CALL_GAME_ENTITY (PLID, "player", VARS(BotEnt));

   infobuffer = GET_INFOKEYBUFFER( BotEnt );
   clientIndex = ENTINDEX( BotEnt );

   // is this a MOD that supports model colors AND it's not teamplay?
   SET_CLIENT_KEYVALUE( clientIndex, infobuffer, "model", c_skin );

   if (top_color != -1)
      SET_CLIENT_KEYVALUE( clientIndex, infobuffer, "topcolor", c_topcolor );

   if (bottom_color != -1)
      SET_CLIENT_KEYVALUE( clientIndex, infobuffer, "bottomcolor", c_bottomcolor );

   // JK_Botti fix, call our own ClientConnect first.
   jkbotti_ClientConnect( BotEnt, c_name, "::::local:jk_botti", ptr );
   MDLL_ClientConnect( BotEnt, c_name, "127.0.0.1", ptr );

   // JK_Botti fix, call our own ClientPutInServer first.
   jkbotti_ClientPutInServer( BotEnt );
   MDLL_ClientPutInServer( BotEnt );

   BotEnt->v.flags |= FL_THIRDPARTYBOT | FL_FAKECLIENT;

   return index;
}


static void BotCreate_InitializeState(int index, edict_t *BotEnt,
   const char *c_skin, int top_color, int bottom_color, int cfg_bot_index,
   int skill)
{
   // initialize all the variables for this bot...

   bot_t &pBot = bots[index];
   memset(&pBot, 0, sizeof(pBot));

   pBot.is_used = TRUE;
   pBot.userid = 0;
   pBot.cfg_bot_index = cfg_bot_index;
   pBot.f_create_time = gpGlobals->time;
   pBot.name[0] = 0;  // name not set by server yet

   safe_strcopy(pBot.skin, sizeof(pBot.skin), c_skin);

   pBot.top_color = top_color;
   pBot.bottom_color = bottom_color;

   pBot.pEdict = BotEnt;

   BotPickLogo(pBot);

   BotSpawnInit(pBot);

   pBot.camp_waypoint = -1;
   pBot.b_camper = RANDOM_LONG2(1, 3) == 1;

   pBot.need_to_initialize = FALSE;  // don't need to initialize yet

   BotEnt->v.idealpitch = BotEnt->v.v_angle.x;
   BotEnt->v.ideal_yaw = BotEnt->v.v_angle.y;

   // these should REALLY be MOD dependant...
   BotEnt->v.pitch_speed = 270;  // slightly faster than HLDM of 225
   BotEnt->v.yaw_speed = 250; // slightly faster than HLDM of 210

   pBot.idle_angle = 0.0;
   pBot.idle_angle_time = 0.0;

   pBot.chat_percent = bot_chat_percent;
   pBot.taunt_percent = bot_taunt_percent;
   pBot.whine_percent = bot_whine_percent;
   pBot.endgame_percent = bot_endgame_percent;
   pBot.chat_tag_percent = bot_chat_tag_percent;
   pBot.chat_drop_percent = bot_chat_drop_percent;
   pBot.chat_swap_percent = bot_chat_swap_percent;
   pBot.chat_lower_percent = bot_chat_lower_percent;
   pBot.logo_percent = bot_logo_percent;

   pBot.bot_skill = skill - 1;  // 0 based for array indexes
   pBot.weapon_skill = skill;

   pBot.b_bot_say = FALSE;
   pBot.f_bot_say = 0.0;
   pBot.bot_say_msg[0] = 0;
   pBot.f_bot_chat_time = gpGlobals->time;
   pBot.b_bot_endgame = FALSE;

   // use system wide timer for connection times
   // bot will stay 30-160 minutes
   pBot.stay_time = 60 * (double)RANDOM_FLOAT2(30, 160);
   // bot has been already here for 10%-50% of the total stay time
   pBot.connect_time = UTIL_GetSecs() - pBot.stay_time * (double)RANDOM_FLOAT2(0.2, 0.8);
}


//
void BotCreate( const char *skin, const char *name, int skill, int top_color, int bottom_color, int cfg_bot_index )
{
   char c_skin[BOT_SKIN_LEN];
   char c_name[BOT_NAME_LEN];
   qboolean got_skill_arg = FALSE;
   char c_topcolor[4], c_bottomcolor[4];

   BotCreate_SelectSkin(skin, c_skin, sizeof(c_skin));

   if (!BotCreate_ValidateModelFile(c_skin))
      return;

   BotCreate_SelectName(name, c_skin, c_name, sizeof(c_name));

   BotCreate_ProcessSkillAndColors(skill, top_color, bottom_color, got_skill_arg,
      c_topcolor, sizeof(c_topcolor), c_bottomcolor, sizeof(c_bottomcolor));

   BotCreate_SanitizeNameAndTags(c_name, sizeof(c_name), skill, got_skill_arg);

   edict_t *BotEnt;
   int index = BotCreate_CreateFakeClient(c_name, c_skin, c_topcolor, c_bottomcolor,
      top_color, bottom_color, BotEnt);
   if (index < 0)
      return;

   BotCreate_InitializeState(index, BotEnt, c_skin, top_color, bottom_color, cfg_bot_index, skill);
}


//
void BotReplaceConnectionTime(const char * name, float * timeslot)
{
   for(int i = 0; i < 32; i++)
   {
      bot_t &pBot = bots[i];

      // find bot by name
      if(!pBot.is_used || strcmp(pBot.name, name) != 0)
         continue;

      double current_time = UTIL_GetSecs();

      // check if stay time has been exceeded
      if(current_time - pBot.connect_time > pBot.stay_time || current_time - pBot.connect_time <= 0)
      {
         // use system wide timer for connection times
         // bot will stay 30-160 minutes
         pBot.stay_time = 60 * (double)RANDOM_FLOAT2(30, 160);
         // bot has been already here for 20%-80% of the total stay time
         pBot.connect_time = current_time - pBot.stay_time * (double)RANDOM_FLOAT2(0.2, 0.8);
      }

      *timeslot = (float)(current_time - pBot.connect_time);

      break;
   }
}


//
static int BotInFieldOfView(bot_t &pBot, const Vector & dest)
{
   // find angles from source to destination...
   Vector entity_angles = UTIL_VecToAngles( dest );

   // make yaw angle 0 to 360 degrees if negative...
   if (entity_angles.y < 0)
      entity_angles.y += 360;

   // get bot's current view angle...
   float view_angle = pBot.pEdict->v.v_angle.y;

   // make view angle 0 to 360 degrees if negative...
   if (view_angle < 0)
      view_angle += 360;

   // return the absolute value of angle to destination entity
   // zero degrees means straight ahead,  45 degrees to the left or
   // 45 degrees to the right is the limit of the normal view angle

   // rsm - START angle bug fix
   int angle = abs((int)view_angle - (int)entity_angles.y);

   if (angle > 180)
      angle = 360 - angle;

   return angle;
   // rsm - END
}


static qboolean BotEntityIsVisible( bot_t &pBot, const Vector & dest )
{
   TraceResult tr;

   // trace a line from bot's eyes to destination...
   UTIL_TraceLine( pBot.pEdict->v.origin + pBot.pEdict->v.view_ofs,
                   dest, ignore_monsters,
                   pBot.pEdict->v.pContainingEntity, &tr );

   // check if line of sight to object is not blocked (i.e. visible)
   if (tr.flFraction > 0.999999f)
      return TRUE;
   else
      return FALSE;
}


static qboolean BotFindItemCheckFuncLadder(bot_t &pBot, edict_t *pent,
                                            Vector &entity_origin, const Vector &vecStart)
{
   edict_t *pEdict = pBot.pEdict;
   TraceResult tr;

   // force ladder origin to same z coordinate as bot since
   // the VecBModelOrigin is the center of the ladder.  For
   // LONG ladders, the center MAY be hundreds of units above
   // the bot.  Fake an origin at the same level as the bot...

   entity_origin.z = pEdict->v.origin.z;
   Vector vecEnd = entity_origin;

   // trace a line from bot's eyes to func_ladder entity...
   UTIL_TraceMove( vecStart, vecEnd, dont_ignore_monsters,
                   pEdict->v.pContainingEntity, &tr);

   // check if traced all the way up to the entity (didn't hit wall)
   if (tr.flFraction > 0.999999f)
   {
      // find distance to item for later use...
      float distance = (vecEnd - vecStart).Length( );

      // use the ladder about 100% of the time, if haven't
      // used a ladder in at least 5 seconds...
      if ((RANDOM_LONG2(1, 100) <= 100) &&
          ((pBot.f_end_use_ladder_time + 5.0) < gpGlobals->time))
      {
         // if close to ladder...
         if (distance < 100)
         {
            // don't avoid walls for a while
            pBot.f_dont_avoid_wall_time = gpGlobals->time + 5.0;
         }

         return TRUE;
      }
   }

   return FALSE;
}


// Stations and buttons share v_use_target
static qboolean BotIsUsingEntity(const bot_t &pBot)
{
   return pBot.b_use_health_station || pBot.b_use_HEV_station || pBot.b_use_button;
}


// Returns: 0=no match, 1=matched not usable, 2=can_pickup
static int BotFindItemCheckCharger(bot_t &pBot, edict_t *pent, const char *item_name,
                                    float distance, int angle_to_entity, qboolean is_health)
{
   edict_t *pEdict = pBot.pEdict;
   const char *charger_name = is_health ? "func_healthcharger" : "func_recharge";
   float stat = is_health ? pEdict->v.health : pEdict->v.armorvalue;
   float stat_max = is_health ? (float)VALVE_MAX_NORMAL_HEALTH : (float)VALVE_MAX_NORMAL_BATTERY;
   qboolean &b_use_station = is_health ? pBot.b_use_health_station : pBot.b_use_HEV_station;
   float &f_use_time = is_health ? pBot.f_use_health_time : pBot.f_use_HEV_time;

   if (strcmp(charger_name, item_name) != 0)
      return 0;

   if (!(stat < stat_max) || pent->v.frame != 0)
   {
      // don't need or can't use this item, but another station can be in use
      if (!(stat < stat_max) || pBot.v_use_target == UTIL_GetOriginWithExtent(pBot, pent))
         b_use_station = FALSE;
      return 0;
   }

   // check if flag not set...
   if (!b_use_station)
   {
      // check if close enough and facing it directly...
      if ((distance < PLAYER_SEARCH_RADIUS) &&
          (angle_to_entity <= 10) && !BotIsUsingEntity(pBot))
      {
         b_use_station = TRUE;
         f_use_time = gpGlobals->time;
         pBot.v_use_target = UTIL_GetOriginWithExtent(pBot, pent);
      }

      // if close to station...
      if (distance < 100)
      {
         // don't avoid walls for a while
         pBot.f_dont_avoid_wall_time = gpGlobals->time + 5.0;
      }

      return 2;  // can_pickup
   }

   return 1;  // matched not usable
}


static qboolean BotFindItemCheckFuncButton(bot_t &pBot, edict_t *pent, const char *item_name,
                                            TraceResult &tr, float distance, int angle_to_entity)
{
   // check if entity is a button...
   if (!(FIsClassname(item_name, tr.pHit) && strcmp("func_button", item_name) == 0))
      return FALSE;

   // pressed only when bot wants to use the lift
   if (LiftIsControl(pent))
      return FALSE;

   // use the button about 100% of the time, if haven't
   // used a button in at least 5 seconds...
   if ((RANDOM_LONG2(1, 100) <= 100) &&
       ((pBot.f_use_button_time + 5) < gpGlobals->time))
   {
      // check if flag not set and facing it...
      if (!pBot.b_use_button)
      {
         // check if close enough and facing it directly...
         if ((distance < PLAYER_SEARCH_RADIUS) &&
             (angle_to_entity <= 10) && !BotIsUsingEntity(pBot))
         {
            pBot.b_use_button = TRUE;
            pBot.b_lift_moving = FALSE;
            pBot.v_use_target = UTIL_GetOriginWithExtent(pBot, pent);
            pBot.f_use_button_time = gpGlobals->time;
         }

         // if close to button...
         if (distance < 100)
         {
            // don't avoid walls for a while
            pBot.f_dont_avoid_wall_time = gpGlobals->time + 5.0;
         }

         return TRUE;
      }

      return FALSE;
   }
   else
   {
      // don't need or can't use this item, but another button might have been selected just now
      if (pBot.f_use_button_time < gpGlobals->time)
         pBot.b_use_button = FALSE;
      return FALSE;
   }
}


static qboolean BotFindItemCheckWeapon(bot_t &pBot, edict_t *pent, int itemflag)
{
   if (pent->v.effects & EF_NODRAW)
   {
      // someone owns this weapon or it hasn't respawned yet
      return FALSE;
   }

   edict_t *pEdict = pBot.pEdict;
   bot_weapon_select_t *pSelect = &weapon_select[0];

   // check if player has already
   int select_index = -1;
   qboolean found = FALSE;
   while(pSelect[++select_index].iId)
   {
      if((itemflag & pSelect[select_index].waypoint_flag) == 0)
         continue;

      found = TRUE;
      break;
   }

   if(found)
   {
      //does player have this weapon
      if(pEdict->v.weapons & (1u<<pSelect[select_index].iId))
      {
         // is ammo low?
         if(BotPrimaryAmmoLow(pBot, pSelect[select_index]) == AMMO_LOW)
         {
            return TRUE;
         }
      }
      else
      {
         // don't have this weapon, pick it up
         return TRUE;
      }
   }
   else
   {
      return TRUE;
   }

   return FALSE;
}


static qboolean BotFindItemCheckAmmo(bot_t &pBot, edict_t *pent, int itemflag)
{
   if (pent->v.effects & EF_NODRAW)
   {
      // someone owns this weapon or it hasn't respawned yet
      return FALSE;
   }

   bot_weapon_select_t *pSelect = &weapon_select[0];
   qboolean can_pickup = FALSE;

   // check if player is running out of this ammo on any weapon
   int select_index = -1;
   while(pSelect[++select_index].iId)
   {
      if(itemflag & pSelect[select_index].ammo1_waypoint_flag)
      {
         if(BotPrimaryAmmoLow(pBot, pSelect[select_index]) == AMMO_LOW)
            can_pickup = TRUE;
      }
      else if(itemflag & pSelect[select_index].ammo2_waypoint_flag)
      {
         if(BotSecondaryAmmoLow(pBot, pSelect[select_index]) == AMMO_LOW)
            can_pickup = TRUE;
      }

      if(can_pickup)
      {
         break;
      }
   }

   return can_pickup;
}


static void BotFindItemCheckTripmine(bot_t &pBot, edict_t *pent)
{
   if (BotIsTeamTripmine(pBot, pent))
      return;

   edict_t *pEdict = pBot.pEdict;
   float distance = (pent->v.origin - pEdict->v.origin).Length( );

   if (pBot.b_see_tripmine)
   {
      // see if this tripmine is closer to bot...
      if (distance < (pBot.v_tripmine - pEdict->v.origin).Length())
      {
         pBot.tripmine_edict = pent;
         pBot.v_tripmine = pent->v.origin;
         pBot.b_shoot_tripmine = FALSE;

         // see if bot is far enough to shoot the tripmine...
         if (distance >= 375)
         {
            pBot.b_shoot_tripmine = TRUE;
         }
      }
   }
   else
   {
      pBot.b_see_tripmine = TRUE;
      pBot.tripmine_edict = pent;
      pBot.v_tripmine = pent->v.origin;
      pBot.b_shoot_tripmine = FALSE;

      // see if bot is far enough to shoot the tripmine...
      if (distance >= 375)  // 375 is damage radius
      {
         pBot.b_shoot_tripmine = TRUE;
      }
   }
}


static qboolean BotFindItem_ProcessFuncEntity(bot_t &pBot, edict_t *pent,
   const char *item_name, Vector &entity_origin, const Vector &vecStart)
{
   edict_t *pEdict = pBot.pEdict;
   Vector vecEnd = entity_origin;

   int angle_to_entity = BotInFieldOfView( pBot, vecEnd - vecStart );

   // check if entity is outside field of view (+/- 45 degrees)
   if (angle_to_entity > 45)
      return FALSE;  // skip this item if bot can't "see" it

   // check if entity is a ladder (ladders are a special case)
   // DON'T search for ladders if there are waypoints in this level...
   if ((strcmp("func_ladder", item_name) == 0) && (num_waypoints == 0))
   {
      return BotFindItemCheckFuncLadder(pBot, pent, entity_origin, vecStart);
   }
   else
   {
      // trace a line from bot's eyes to func_ entity...
      TraceResult tr;
      UTIL_TraceMove( vecStart, vecEnd, dont_ignore_monsters,
                      pEdict->v.pContainingEntity, &tr);

      // find distance to item for later use...
      float distance = (vecEnd - vecStart).Length( );

      int charger_result = BotFindItemCheckCharger(pBot, pent, item_name, distance, angle_to_entity, TRUE);
      if (charger_result == 2)
      {
         return TRUE;
      }
      else
      {
         charger_result = BotFindItemCheckCharger(pBot, pent, item_name, distance, angle_to_entity, FALSE);
         if (charger_result == 2)
         {
            return TRUE;
         }
         else if (charger_result == 0)
         {
            return BotFindItemCheckFuncButton(pBot, pent, item_name, tr, distance, angle_to_entity);
         }
      }
   }

   return FALSE;
}


static void BotFindItem_CheckSpecialEntity(bot_t &pBot, edict_t *pent,
   const char *item_name)
{
   // check if entity is the spot from RPG laser
   if (strcmp("laser_spot", item_name) == 0)
   {
   }

   // check if entity is an armed tripmine
   else if (strcmp("monster_tripmine", item_name) == 0)
   {
      BotFindItemCheckTripmine(pBot, pent);
   }

   // check if entity is an armed satchel charge
   else if (strcmp("monster_satchel", item_name) == 0)
   {
   }

   // check if entity is a snark (squeak grenade)
   else if (strcmp("monster_snark", item_name) == 0)
   {
   }

   // check if entity is a penguin (OP4 snark reskin)
   else if (strcmp("monster_penguin", item_name) == 0)
   {
   }
}


static qboolean BotFindItem_CheckHealthArmorItems(bot_t &pBot, edict_t *pent,
   edict_t *pEdict, const char *item_name)
{
   // pick up longjump
   if (strcmp("item_longjump", item_name) == 0)
   {
      if (pent->v.effects & EF_NODRAW)
      {
         // someone owns this weapon or it hasn't respawned yet
         return FALSE;
      }

      // check if the bot can use this item...
      if (!pBot.b_longjump && skill_settings[pBot.bot_skill].can_longjump)
      {
         return TRUE;
      }
   }

   // check if entity is a battery...
   else if (strcmp("item_battery", item_name) == 0)
   {
      // check if the item is not visible (i.e. has not respawned)
      if (pent->v.effects & EF_NODRAW)
         return FALSE;

      // check if the bot can use this item...
      if (pEdict->v.armorvalue < VALVE_MAX_NORMAL_BATTERY)
      {
         return TRUE;
      }
   }

   // check if entity is a healthkit...
   else if (strcmp("item_healthkit", item_name) == 0)
   {
      // check if the item is not visible (i.e. has not respawned)
      if (pent->v.effects & EF_NODRAW)
         return FALSE;

      // check if the bot can use this item...
      if (pEdict->v.health < VALVE_MAX_NORMAL_HEALTH)
      {
         return TRUE;
      }
   }

   // check if entity is a packed up weapons box...
   else if (strcmp("weaponbox", item_name) == 0)
   {
      return TRUE;
   }

   return FALSE;
}


static qboolean BotFindItem_CanUse(bot_t &pBot, edict_t *pent, const char *item_name)
{
   int itemflag;

   // check if entity is a weapon...
   if ((itemflag = GetWeaponItemFlag(item_name)) != 0)
      return BotFindItemCheckWeapon(pBot, pent, itemflag);

   // tripmine is not in weapon select list as it isn't used against visible enemy
   if (strcmp("weapon_tripmine", item_name) == 0)
      return !(pent->v.effects & EF_NODRAW) && !BotIsCarryingWeapon(pBot, VALVE_WEAPON_TRIPMINE);

   // pick up ammo
   if ((itemflag = GetAmmoItemFlag(item_name)) != 0)
      return BotFindItemCheckAmmo(pBot, pent, itemflag);

   return BotFindItem_CheckHealthArmorItems(pBot, pent, pBot.pEdict, item_name);
}


qboolean BotIsIgnoringItem(const bot_t &pBot, const edict_t *pItem)
{
   return pItem != NULL && pItem == pBot.pIgnoredItem && pItem->serialnumber == pBot.ignored_item_serial &&
          pBot.f_ignore_item_time > gpGlobals->time;
}


// Taken weaponbox is removed, others are hidden until they respawn.
static qboolean BotFindItem_IsTaken(const bot_t &pBot)
{
   const edict_t *pItem = pBot.pBotPickupItem;

   return FNullEnt(pItem) || pItem->free || pItem->serialnumber != pBot.pickup_item_serial || (pItem->v.effects & EF_NODRAW);
}


// Is bot still going to the item that it found?
static qboolean BotFindItem_IsStillWanted(bot_t &pBot)
{
   edict_t *pItem = pBot.pBotPickupItem;

   if (BotFindItem_IsTaken(pBot) ||
       // chargers, buttons and ladders are not kept, but searched again
       !BotFindItem_CanUse(pBot, pItem, STRING(pItem->v.classname)))
      return FALSE;

   return BotEntityIsVisible(pBot, UTIL_GetOriginWithExtent(pBot, pItem));
}


// Called on every frame that bot could go to its item, also when stuck.
static void BotFindItem_CheckTimeout(bot_t &pBot)
{
   float last_time = pBot.f_item_heading_time;

   pBot.f_item_heading_time = gpGlobals->time;

   if (pBot.pBotPickupItem == NULL || pBot.f_last_item_found <= 0)
      return;

   if (BotFindItem_IsTaken(pBot))
   {
      pBot.f_last_item_found = -1;
      pBot.pBotPickupItem = NULL;
      return;
   }

   // time spent on other things, such as fighting, is not taken from the item
   if (gpGlobals->time - last_time >= 0.2f)
      pBot.f_last_item_found = fminf(pBot.f_last_item_found + gpGlobals->time - last_time, gpGlobals->time);

   // forget about our item if it's been five seconds
   if (pBot.f_last_item_found + 5.0 < gpGlobals->time)
   {
      if (BotFindItem_IsStillWanted(pBot))
      {
         pBot.f_find_item = gpGlobals->time + 2.0;
         pBot.pIgnoredItem = pBot.pBotPickupItem;
         pBot.ignored_item_serial = pBot.pBotPickupItem->serialnumber;
         pBot.f_ignore_item_time = gpGlobals->time + 30.0f;
      }

      pBot.f_last_item_found = -1;
      pBot.pBotPickupItem = NULL;
   }
}


static qboolean BotFindItemCheckCurrent(bot_t &pBot)
{
   if (pBot.pBotPickupItem && !BotFindItem_IsStillWanted(pBot))
   {
      pBot.f_last_item_found = -1;
      pBot.pBotPickupItem = NULL;
   }

   // keep going to the item
   if (pBot.pBotPickupItem)
   {
      BotTurnToItem(pBot);
      return TRUE;
   }

   // halt the rest of the function
   if (pBot.f_find_item > gpGlobals->time)
      return TRUE;

   return FALSE;
}


static void BotFindItem_SetPickupTarget(bot_t &pBot, edict_t *pPickupEntity)
{
   pBot.pBotPickupItem = pPickupEntity;  // save the item bot is trying to get
   pBot.pickup_item_serial = pPickupEntity->serialnumber;
   pBot.f_last_item_found = gpGlobals->time;

   // turning needs to continue on next frame, but func_ items need a new search
   if (strncmp("func_", STRING(pPickupEntity->v.classname), 5) != 0)
      pBot.f_find_item = gpGlobals->time;

   // let's head off toward that item...
   BotTurnToItem(pBot);
}


static void BotFindItem( bot_t &pBot )
{
   edict_t *pent = NULL;
   edict_t *pPickupEntity = NULL;
   Vector entity_origin;
   float radius = 500;
   qboolean can_pickup;
   float min_distance;
   char item_name[40];
   Vector vecStart;
   Vector vecEnd;
   edict_t *pEdict = pBot.pEdict;

   if (BotFindItemCheckCurrent(pBot))
      return;

   // try find again after 0.1sec
   pBot.f_find_item = gpGlobals->time + 0.1;

   // use a smaller search radius when waypoints are available
   if ((num_waypoints > 0) && (pBot.curr_waypoint_index != -1))
      radius = 320.0;
   else
      radius = 520.0;

   min_distance = radius + 1.0;

   while ((pent = UTIL_FindEntityInSphere( pent, pEdict->v.origin, radius )) != NULL)
   {
      can_pickup = FALSE;  // assume can't use it until known otherwise

      safe_strcopy(item_name, sizeof(item_name), STRING(pent->v.classname));

      // see if this is a "func_" type of entity (func_button, etc.)...
      if (strncmp("func_", item_name, 5) == 0)
      {
         // BModels have 0,0,0 for origin so must use VecBModelOrigin...
         entity_origin = VecBModelOrigin(pent);

         vecStart = pEdict->v.origin + pEdict->v.view_ofs;

         can_pickup = BotFindItem_ProcessFuncEntity(pBot, pent, item_name, entity_origin, vecStart);
      }
      else  // everything else...
      {
         entity_origin = pent->v.origin;

         vecStart = pEdict->v.origin + pEdict->v.view_ofs;
         vecEnd = entity_origin;

         // find angles from bot origin to entity...
         int angle_to_entity = BotInFieldOfView( pBot, vecEnd - vecStart );

         // check if entity is outside field of view (+/- 45 degrees)
         if (angle_to_entity > 45)
            continue;  // skip this item if bot can't "see" it

         // check if line of sight to object is not blocked (i.e. visible)
         if (BotEntityIsVisible( pBot, vecEnd ))
         {
            can_pickup = BotFindItem_CanUse(pBot, pent, item_name) && !BotIsIgnoringItem(pBot, pent);

            if (!can_pickup)
               BotFindItem_CheckSpecialEntity(pBot, pent, item_name);
         }  // end if object is visible
      }  // end else not "func_" entity

      if (can_pickup) // if the bot found something it can pickup...
      {
         float distance = (entity_origin - pEdict->v.origin).Length( );

         // see if it's the closest item so far...
         if (distance < min_distance)
         {
            min_distance = distance;        // update the minimum distance
            pPickupEntity = pent;        // remember this entity
         }
      }
   }  // end while loop

   if (pPickupEntity != NULL)
   {
      BotFindItem_SetPickupTarget(pBot, pPickupEntity);
   }
}


// Satchel can stay there for minutes, so bot has to go past it when it comes back to it again and again.
static qboolean BotHasRetreatedFromSatchel(bot_t &pBot)
{
   if (pBot.f_satchel_seen_time + 8.0f <= gpGlobals->time)
      pBot.satchel_retreats = 0;

   if (pBot.satchel_retreats == 0 || pBot.f_satchel_seen_time + 1.0f < gpGlobals->time)
   {
      pBot.satchel_retreats++;
      pBot.f_satchel_retreat_start = gpGlobals->time;
   }
   pBot.f_satchel_seen_time = gpGlobals->time;

   return pBot.satchel_retreats >= 3 || pBot.f_satchel_retreat_start + 3.0f <= gpGlobals->time;
}


static qboolean BotLookForGrenades( bot_t &pBot )
{
   static const char * grenade_names[] = {
      "grenade", "monster_satchel", /*"monster_snark",*/ "rpg_rocket", "hvr_rocket",
      NULL,
   };

   // not run in corners when have enemy, but do not stay in one place either
   if(pBot.pBotEnemy && !BotIsHoldingCampPlace(pBot))
      return(FALSE);

   edict_t *pent;
   Vector entity_origin;
   float radius = 500;
   edict_t *pEdict = pBot.pEdict;

   pent = NULL;
   while ((pent = UTIL_FindEntityInSphere( pent, pEdict->v.origin, radius )) != NULL)
   {
      entity_origin = UTIL_GetOriginWithExtent(pBot, pent);

      if (FInViewCone( entity_origin, pEdict ) && FVisible( entity_origin, pEdict, pent ))
      {
         const char ** p_grna = grenade_names;

         while(*p_grna) {
            if (FIsClassname(*p_grna, pent) &&
                !(FIsClassname("monster_satchel", pent) && BotHasRetreatedFromSatchel(pBot)))
               return TRUE;
            p_grna++;
         }
      }
   }

   return FALSE;  // no grenades were found
}


static void HandleWallOnLeft( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   // if there was a wall on the left over 1/2 a second ago then
   // 20% of the time randomly turn between 45 and 60 degrees

   if ((pBot.f_wall_on_left != 0) &&
       (pBot.f_wall_on_left <= gpGlobals->time - 0.5) &&
       (RANDOM_LONG2(1, 100) <= 20))
   {
      pEdict->v.ideal_yaw += RANDOM_LONG2(45, 60);

      BotFixIdealYaw(pEdict);

      //pBot.f_move_speed /= 3;  // move slowly while turning
      pBot.f_dont_avoid_wall_time = gpGlobals->time + 1.0;
   }

   pBot.f_wall_on_left = 0;  // reset wall detect time
}


static void HandleWallOnRight( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   // if there was a wall on the right over 1/2 a second ago then
   // 20% of the time randomly turn between 45 and 60 degrees

   if ((pBot.f_wall_on_right != 0) &&
       (pBot.f_wall_on_right <= gpGlobals->time - 0.5) &&
       (RANDOM_LONG2(1, 100) <= 20))
   {
      pEdict->v.ideal_yaw -= RANDOM_LONG2(45, 60);

      BotFixIdealYaw(pEdict);

      //pBot.f_move_speed /= 3;  // move slowly while turning
      pBot.f_dont_avoid_wall_time = gpGlobals->time + 1.0;
   }

   pBot.f_wall_on_right = 0;  // reset wall detect time
}


//
static qboolean BotCheckLogoSpraying_TraceWallDirection(edict_t *pEdict, const Vector &v_src, const Vector &v_direction, float distance)
{
   TraceResult tr;
   Vector v_dest = v_src + v_direction * distance;

   UTIL_TraceMove( v_src, v_dest, dont_ignore_monsters,
                   pEdict->v.pContainingEntity, &tr);

   if (tr.flFraction < 1.0f)
   {
      Vector bot_angles = UTIL_VecToAngles(v_dest - v_src);

      pEdict->v.ideal_yaw = bot_angles.y;

      BotFixIdealYaw(pEdict);

      pEdict->v.idealpitch = RANDOM_FLOAT2(0.0, 30.0) - 15.0;

      return TRUE;
   }

   return FALSE;
}


static void BotCheckLogoSpraying_ExecuteSpray(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   TraceResult tr;

   // is there a wall close to us?

   Vector v_src = pEdict->v.origin + pEdict->v.view_ofs;
   Vector v_dest = v_src + UTIL_AnglesToForward(pEdict->v.v_angle) * 80;

   UTIL_TraceMove( v_src, v_dest, dont_ignore_monsters,
                   pEdict->v.pContainingEntity, &tr);

   if (tr.flFraction < 1.0f)
   {
      BotSprayLogo(pBot);

      pBot.b_spray_logo = FALSE;

      pEdict->v.idealpitch = 0.0f;
   }
}


static void BotCheckLogoSpraying(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // took too long trying to spray logo?...
   if ((pBot.b_spray_logo) &&
       ((pBot.f_spray_logo_time + 3.0) < gpGlobals->time))
   {
      pBot.b_spray_logo = FALSE;
      pEdict->v.idealpitch = 0.0f;
   }

   if (pBot.b_spray_logo)  // trying to spray a logo?
   {
      Vector v_src, v_dest, angle;
      Vector v_forward, v_right, v_up;
      TraceResult tr;

      // find the nearest wall to spray logo on (or floor)...

      angle = pEdict->v.v_angle;
      angle.x = 0;  // pitch is level horizontally
      UTIL_MakeVectorsPrivate(angle, v_forward, v_right, v_up);

      v_src = pEdict->v.origin + pEdict->v.view_ofs;
      v_dest = v_src + v_forward * 100;

      UTIL_TraceMove( v_src, v_dest, dont_ignore_monsters,
                      pEdict->v.pContainingEntity, &tr);

      if (tr.flFraction < 1.0f)
      {
         // already facing the correct yaw, just set pitch...
         pEdict->v.idealpitch = RANDOM_FLOAT2(0.0, 30.0) - 15.0;
      }
      else if (!BotCheckLogoSpraying_TraceWallDirection(pEdict, v_src, v_right, 100))  // to the right
      {
         if (!BotCheckLogoSpraying_TraceWallDirection(pEdict, v_src, v_right * -1, 100))  // to the left
         {
            if (!BotCheckLogoSpraying_TraceWallDirection(pEdict, v_src, v_forward * -1, 100))  // behind
            {
               // on the ground...

               angle = pEdict->v.v_angle;
               angle.x = 85.0f;  // 85 degrees is downward

               v_src = pEdict->v.origin + pEdict->v.view_ofs;
               v_dest = v_src + UTIL_AnglesToForward(angle) * 80;

               UTIL_TraceMove( v_src, v_dest, dont_ignore_monsters,
                               pEdict->v.pContainingEntity, &tr);

               if (tr.flFraction < 1.0f)
               {
                  // set the pitch...

                  pEdict->v.idealpitch = 85.0f;

                  BotFixIdealPitch(pEdict);
               }
            }
         }
      }

      pBot.f_dont_avoid_wall_time = gpGlobals->time + 5.0;

      BotCheckLogoSpraying_ExecuteSpray(pBot);
   }

   if (!pBot.b_in_water &&   // is bot NOT under water?
       !pBot.b_spray_logo) // AND not trying to spray a logo
   {
      // reset pitch to 0 (level horizontally)
      pEdict->v.idealpitch = 0;
      pEdict->v.v_angle.x = 0;
   }
}


static void BotWanderHandleStation(bot_t &pBot, qboolean &b_use_station, float f_use_time)
{
   edict_t *pEdict = pBot.pEdict;

   if ((f_use_time + 10.0) > gpGlobals->time)
   {
      pBot.f_move_speed = 0;  // don't move while using station

      // block strafing before using station
      pBot.f_strafe_time = gpGlobals->time + 1.0f;
      pBot.f_strafe_direction = 0.0f;

      // aim at the button..
      Vector v_target = pBot.v_use_target - GetGunPosition( pEdict );
      Vector target_angle = UTIL_VecToAngles(v_target);

      pEdict->v.idealpitch = UTIL_WrapAngle(-target_angle.x);
      pEdict->v.ideal_yaw = UTIL_WrapAngle(target_angle.y);

      pBot.f_move_speed = pBot.f_max_speed;

      pEdict->v.button = IN_USE;
   }
   else
   {
      // bot is stuck trying to "use" a station...

      b_use_station = FALSE;

      // don't look for items for a while since the bot
      // could be stuck trying to get to an item
      pBot.f_find_item = gpGlobals->time + 0.5;
   }
}


static void BotWanderCheckWalls(bot_t &pBot, float &moved_distance)
{
   edict_t *pEdict = pBot.pEdict;
   TraceResult tr;

   // check if we should be avoiding walls
   if (pBot.f_dont_avoid_wall_time <= gpGlobals->time)
   {
      // let's just randomly wander around
      if (BotStuckInCorner( pBot ))
      {
         pEdict->v.ideal_yaw += 180;  // turn 180 degrees

         BotFixIdealYaw(pEdict);

         pBot.f_move_speed /= 3;  // move slowly while turning
         pBot.b_not_maxspeed = TRUE;

         pBot.f_dont_avoid_wall_time = gpGlobals->time + 1.0;

         moved_distance = 2.0;  // dont use bot stuck code
      }
      else
      {
         Vector v_forward = UTIL_AnglesToForward(pEdict->v.v_angle);

         if(RANDOM_LONG2(0,1))
         {
            // check if there is a wall on the left first...
            if (BotCheckWallOnLeft( pBot ) || BotEdgeLeft(pBot, v_forward))
            {
               HandleWallOnLeft(pBot);
            }
            else if (BotCheckWallOnRight( pBot ) || BotEdgeRight(pBot, v_forward))
            {
               HandleWallOnRight(pBot);
            }
         }
         else
         {
            // check if there is a wall on the right first...
            if (BotCheckWallOnRight( pBot ) || BotEdgeRight(pBot, v_forward))
            {
               HandleWallOnRight(pBot);
            }
            else if (BotCheckWallOnLeft( pBot ) || BotEdgeLeft(pBot, v_forward))
            {
               HandleWallOnLeft(pBot);
            }
         }
      }
   }

   // check if bot is about to hit a wall.  TraceResult gets returned
   if ((pBot.f_dont_avoid_wall_time <= gpGlobals->time) &&
       BotCantMoveForward( pBot, &tr ))
   {
      // ADD LATER
      // need to check if bot can jump up or duck under here...
      // ADD LATER

      BotTurnAtWall( pBot, &tr, TRUE );
   }
}


static void BotWanderHandleStuck(bot_t &pBot, float moved_distance)
{
   edict_t *pEdict = pBot.pEdict;

   // check if the bot hasn't moved much since the last location
   // and IS UNDERWATER
   if ((moved_distance <= 1.0f) && (pBot.f_prev_speed >= 1.0f) && pBot.b_in_water)
   {
      // the bot must be stuck!

      pBot.f_dont_avoid_wall_time = gpGlobals->time + 1.0;

      // jumping, usually out of water: ducked player gets only over lower edges, and bot has to keep going
      if (pEdict->v.button & IN_JUMP)
         return;

      // time spent with an item is not taken from the waypoint
      if (pBot.pBotPickupItem == NULL)
         pBot.f_look_for_waypoint_time = gpGlobals->time + 1.0;

      // try duck
      pEdict->v.button |= IN_DUCK;  // duck down and move forward
   }
   // check if the bot hasn't moved much since the last location
   // (and NOT on a ladder since ladder stuck handled elsewhere)
   else if ((moved_distance <= 1.0f) && (pBot.f_prev_speed >= 1.0f) && !pBot.b_on_ladder)
   {
      qboolean bCrouchJump = FALSE;

      // the bot must be stuck!
      if (pBot.trace_last_stuck_wpt != pBot.curr_waypoint_index)
      {
         BotTrace(pBot, "stuck: wpt=%d goal=%d", pBot.curr_waypoint_index, pBot.waypoint_goal);
         pBot.trace_last_stuck_wpt = pBot.curr_waypoint_index;
      }
      BotStatsStuck(pBot);

      pBot.f_dont_avoid_wall_time = gpGlobals->time + 1.0;

      // time spent with an item is not taken from the waypoint
      if (pBot.pBotPickupItem == NULL)
         pBot.f_look_for_waypoint_time = gpGlobals->time + 1.0;

      if (BotCanJumpUp( pBot, &bCrouchJump ))  // can the bot jump onto something?
      {
         if ((pBot.f_jump_time + 2.0) <= gpGlobals->time)
         {
            pBot.f_jump_time = gpGlobals->time;
            pEdict->v.button |= IN_JUMP;  // jump up and move forward

            if (bCrouchJump)
               pEdict->v.button |= IN_DUCK;  // also need to duck
         }
         else
         {
            // bot already tried jumping less than two seconds ago, just turn
            BotRandomTurn(pBot);
         }
      }
      else if (BotCanDuckUnder( pBot ))  // can the bot duck under something?
      {
         pEdict->v.button |= IN_DUCK;  // duck down and move forward
      }
      else
      {
         BotRandomTurn(pBot);
      }

      // is the bot trying to get to an item?...
      if (pBot.pBotPickupItem != NULL)
      {
         // don't look for items for a while since the bot
         // could be stuck trying to get to an item
         pBot.f_find_item = gpGlobals->time + 0.5;
      }
   }
}


static void BotWanderFreeRoam(bot_t &pBot, float moved_distance)
{
   if (pBot.b_in_water)  // check if the bot is underwater...
   {
      BotUnderWater( pBot );
   }

   qboolean found_waypoint = FALSE;

   // if the bot is not trying to get to something AND
   // it is time to look for a waypoint AND
   // there are waypoints in this level...

   if ((pBot.pBotPickupItem == NULL) &&
       (pBot.f_look_for_waypoint_time <= gpGlobals->time) &&
       (num_waypoints != 0))
   {
      found_waypoint = BotHeadTowardWaypoint(pBot);
   }

   if (pBot.b_on_ladder)
      BotOnLadder(pBot, moved_distance);
   else
      BotOffLadder(pBot);

   // if the bot isn't headed toward a waypoint...
   if (found_waypoint == FALSE)
   {
      BotWanderCheckWalls(pBot, moved_distance);
   }

   BotWanderHandleStuck(pBot, moved_distance);

   // should the bot pause for a while here?
   // (don't pause on ladders or while being "used"...
   if (!pBot.b_on_ladder && (RANDOM_LONG2(1, 1000) <= skill_settings[pBot.bot_skill].pause_frequency))
   {
      // set the time that the bot will stop "pausing"
      pBot.f_pause_time = gpGlobals->time +
         RANDOM_FLOAT2(skill_settings[pBot.bot_skill].pause_time_min,
                      skill_settings[pBot.bot_skill].pause_time_max);
   }
}


//
static qboolean BotJustWander_HandleTripmines(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // check if bot sees a tripmine...
   if (pBot.b_see_tripmine && !FNullEnt(pBot.tripmine_edict))
   {
      // satchel stays in hand, wait and look at the tripmine
      if (pBot.b_shoot_tripmine && pBot.pBotEnemy == NULL && BotIsDetonatingSatchel(pBot))
      {
         pEdict->v.ideal_yaw = UTIL_VecToAngles(pBot.v_tripmine - pEdict->v.origin).y;
         BotFixIdealYaw(pEdict);
         pBot.f_move_speed = 0;
         return TRUE;
      }

      // check if bot can shoot the tripmine...
      if ((pBot.b_shoot_tripmine) && BotShootTripmine( pBot ))
      {
         // shot at tripmine, may or may not have hit it, clear
         // flags anyway, next BotFindItem will see it again if
         // it is still there...

         pBot.b_shoot_tripmine = FALSE;
         pBot.b_see_tripmine = FALSE;

         // pause for a while to allow tripmine to explode...
         pBot.f_pause_time = gpGlobals->time + 0.5;
      }
      else  // run away!!!
      {
         // face away from the tripmine
         pEdict->v.ideal_yaw = UTIL_VecToAngles( pEdict->v.origin - pBot.v_tripmine ).y;

         BotFixIdealYaw(pEdict);

         pBot.b_see_tripmine = FALSE;

         pBot.f_move_speed = 0;  // don't run while turning
      }

      return TRUE;
   }

   return FALSE;
}


static void BotJustWander_HandleStationsAndLifts(bot_t &pBot, float moved_distance)
{
   // check if should use wall mounted health station...
   if (pBot.b_use_health_station)
   {
      BotWanderHandleStation(pBot, pBot.b_use_health_station, pBot.f_use_health_time);
   }

   // check if should use wall mounted HEV station...
   else if (pBot.b_use_HEV_station)
   {
      BotWanderHandleStation(pBot, pBot.b_use_HEV_station, pBot.f_use_HEV_time);
   }

   else if (pBot.b_use_button)
   {
      pBot.f_move_speed = 0;  // don't move while using elevator

      // block strafing before using lift
      pBot.f_strafe_time = gpGlobals->time + 2.0f;
      pBot.f_strafe_direction = 0.0f;

      BotUseLift( pBot, moved_distance );
   }

   else
   {
      BotWanderFreeRoam(pBot, moved_distance);
   }
}


// Way to the place where bot wants to go
static Vector BotWay(const bot_t &pBot)
{
   if (pBot.pBotPickupItem != NULL)
      return UTIL_GetOrigin(pBot.pBotPickupItem) - pBot.pEdict->v.origin;

   if (pBot.curr_waypoint_index != -1)
      return waypoints[pBot.curr_waypoint_index].origin - pBot.pEdict->v.origin;

   return pBot.pEdict->v.velocity;
}


static qboolean BotIsOnItsWay(const bot_t &pBot, const Vector &v_velocity)
{
   return DotProduct(BotWay(pBot).Make2D().Normalize(), v_velocity.Make2D().Normalize()) > 0.8f;
}


static qboolean BotIsAtSpecialWaypoint(const bot_t &pBot)
{
   return pBot.curr_waypoint_index != -1 &&
      (waypoints[pBot.curr_waypoint_index].flags & (W_FL_LADDER | W_FL_LIFT_START | W_FL_LIFT_END | W_FL_TELEPORT)) != 0;
}


static qboolean BotJumpHurts(const bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   Vector v_velocity = pEdict->v.velocity;

   v_velocity.z = JUMP_UP_SPEED;

   return JumpFallHurts(pEdict->v.origin + Vector(0, 0, 1), v_velocity, FBitSet(pEdict->v.flags, FL_DUCKING) ? head_hull : human_hull, pEdict);
}


static void BotJustWanderAround(bot_t &pBot, float moved_distance)
{
   edict_t *pEdict = pBot.pEdict;

   // no enemy, let's just wander around...

   // logo spraying...
   BotCheckLogoSpraying(pBot);

   BotFindItem_CheckTimeout(pBot);

   // Check if walking to edge.. jump for it!
   if(!FBitSet(pEdict->v.button, IN_DUCK) && !FBitSet(pEdict->v.button, IN_JUMP) && pBot.b_on_ground && !pBot.b_on_ladder &&
       !BotIsAtSpecialWaypoint(pBot) && !BotIsGoingToJumpLaunch(pBot) &&
       pEdict->v.velocity.Length() > 50 && BotIsOnItsWay(pBot, pEdict->v.velocity) &&
       BotEdgeForward(pBot, pEdict->v.velocity) && BotEdgeForward(pBot, BotWay(pBot)) &&
       !BotJumpHurtsAtEdge(pBot, pEdict->v.velocity) &&
       (pBot.pBotPickupItem == NULL || !BotJumpHurts(pBot)))
   {
      pEdict->v.button |= IN_JUMP;
   }

   // check if bot should look for items now or not...
   if (!BotIsLeavingWater(pBot) && pBot.f_find_item <= gpGlobals->time)
   {
      BotFindItem( pBot );  // see if there are any visible items
   }

   if (!BotJustWander_HandleTripmines(pBot))
   {
      BotJustWander_HandleStationsAndLifts(pBot, moved_distance);
   }
}


static void BotDoStrafeCombat_SelectDirection(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   bool isMelee = pBot.current_weapon_index >= 0 &&
                  (weapon_select[pBot.current_weapon_index].type & WEAPON_MELEE);

   // don't go too close to enemy
   // strafe instead
   if(RANDOM_LONG2(1, 100) <= skill_settings[pBot.bot_skill].battle_strafe && !isMelee)
   {
      if(pBot.f_strafe_time <= gpGlobals->time)
      {
         pBot.f_strafe_time = gpGlobals->time + RANDOM_FLOAT2(0.5, 1.2);
         pBot.f_strafe_direction = (RANDOM_LONG2(1, 100) <= 50) ? 1.0 : -1.0;
         pBot.f_move_direction = (RANDOM_LONG2(1, 100) <= 50) ? 1.0 : -1.0;
      }

      pBot.f_move_speed = 1.0;
   }
   else
   {
      if(pBot.f_strafe_time <= gpGlobals->time)
      {
         pBot.f_strafe_time = gpGlobals->time + RANDOM_FLOAT2(0.5, 1.2);
         pBot.f_strafe_direction = RANDOM_FLOAT(-0.3, 0.3);

         if(RANDOM_LONG2(1, 100) <= skill_settings[pBot.bot_skill].keep_optimal_dist || isMelee)
         {
            if((UTIL_GetOriginWithExtent(pBot, pBot.pBotEnemy) - pEdict->v.origin).Length() < pBot.current_opt_distance)
               pBot.f_move_direction = -1;
            else
               pBot.f_move_direction = 1;
         }
         else
            pBot.f_move_direction = (RANDOM_LONG2(1, 100) <= 50) ? 1.0 : -1.0;
      }

      pBot.f_move_speed = 32.0;
   }
}


static void BotDoStrafeCombat_WallCollisionCheck(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   if(pBot.f_dont_avoid_wall_time <= gpGlobals->time)
   {
      Vector v_forward = UTIL_AnglesToForward(pEdict->v.v_angle);

      // check for walls, left and right
      if(pBot.f_strafe_direction > 0.0f)
      {
         if(BotCheckWallOnRight(pBot) || BotEdgeRight(pBot, v_forward))
            pBot.f_strafe_direction = -pBot.f_strafe_direction;
      }
      else if(pBot.f_strafe_direction < 0.0f)
      {
         if(BotCheckWallOnLeft(pBot) || BotEdgeLeft(pBot, v_forward))
            pBot.f_strafe_direction = -pBot.f_strafe_direction;
      }

      // check for walls, back and forward
      if(pBot.f_move_direction > 0.0f)
      {
         if(BotCheckWallOnForward(pBot))
            pBot.f_move_direction = -pBot.f_move_direction;
      }
      else if(pBot.f_move_direction < 0.0f)
      {
         if(BotCheckWallOnBack(pBot) || BotEdgeForward(pBot, v_forward * -pBot.f_max_speed))
            pBot.f_move_direction = -pBot.f_move_direction;
      }
   }
}


static void BotDoStrafeCombat(bot_t &pBot)
{
   BotDoStrafeCombat_SelectDirection(pBot);

   BotDoStrafeCombat_WallCollisionCheck(pBot);

   // set move direction
   pBot.f_move_speed *= pBot.f_move_direction;
}


static void BotDoStrafeNormal(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   pBot.f_strafe_time = gpGlobals->time + RANDOM_FLOAT2(0.1, 1.0);

   // suppress strafing on narrow paths to prevent falling off
   if (pBot.b_narrow_path)
   {
      pBot.f_strafe_direction = 0.0;
      return;
   }

   if (RANDOM_LONG2(1, 100) <= skill_settings[pBot.bot_skill].normal_strafe)
   {
      if (RANDOM_LONG2(1, 100) <= 50)
         pBot.f_strafe_direction = -1.0;
      else
         pBot.f_strafe_direction = 1.0;
   }
   else
      pBot.f_strafe_direction = 0.0 + RANDOM_FLOAT2(-0.005, 0.005);

   if(pBot.f_dont_avoid_wall_time <= gpGlobals->time)
   {
      Vector v_forward = UTIL_AnglesToForward(pEdict->v.v_angle);

      // check for walls, left and right
      if(pBot.f_strafe_direction > 0.0f)
      {
         if(BotCheckWallOnRight(pBot) || BotEdgeRight(pBot, v_forward))
            pBot.f_strafe_direction = -pBot.f_strafe_direction;
      }
      else if(pBot.f_strafe_direction < 0.0f)
      {
         if(BotCheckWallOnLeft(pBot) || BotEdgeLeft(pBot, v_forward))
            pBot.f_strafe_direction = -pBot.f_strafe_direction;
      }
   }
}


static void BotDoStrafe(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // ladder movement is controlled with buttons, speed only tells whether bot tries to move
   if (pBot.b_on_ladder)
   {
      pBot.f_strafe_direction = 0.0;
      pBot.f_move_direction = 1.0;
      // speed towards the ladder would slow down jump off from it
      pBot.f_move_speed = ((pEdict->v.button & (IN_FORWARD | IN_JUMP)) == IN_FORWARD) ? 150.0f : 0.0f;
      pBot.b_not_maxspeed = TRUE;
   }
   // combat strafe
   else if(pBot.pBotEnemy != NULL && FInViewCone(UTIL_GetOriginWithExtent(pBot, pBot.pBotEnemy), pEdict) && FVisibleEnemy( UTIL_GetOriginWithExtent(pBot, pBot.pBotEnemy), pEdict, pBot.pBotEnemy ))
   {
      BotDoStrafeCombat(pBot);
   }
   // normal strafe - time to strafe yet?
   else if (pBot.f_strafe_time < gpGlobals->time)
   {
      BotDoStrafeNormal(pBot);
   }
}


static qboolean BotRandomMovementHandlePending(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // fix bot animation on longjumping
   if (pBot.b_longjump_do_jump)
   {
      pBot.b_longjump_do_jump = FALSE;
      pEdict->v.button |= IN_DUCK;
      pEdict->v.button |= IN_JUMP;

      pBot.f_duck_time = gpGlobals->time + RANDOM_FLOAT2(0.3, 0.5); //stay duck for some time to fix animation

      return TRUE;
   }

   // duck in mid-air after random jump!
   if (pBot.f_random_jump_duck_time > 0.0f && pBot.f_random_jump_duck_time <= gpGlobals->time)
   {
       pEdict->v.button |= IN_DUCK;  // need to duck (random duckjump)

       if(pBot.f_random_jump_duck_end > 0.0f && pBot.f_random_jump_duck_end <= gpGlobals->time)
       {
          pBot.f_random_jump_duck_time = 0.0;
          pBot.f_random_jump_duck_end = 0.0;
          pBot.f_random_jump_time = gpGlobals->time + RANDOM_FLOAT2(0.2, 0.4);
       }

       return TRUE;
   }

   return FALSE;
}


static qboolean BotRandomMovementCanStart(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // random jump or duck?
   if (pBot.jump_state != JUMP_NONE || BotIsGoingToJumpLaunch(pBot) ||
       pBot.f_random_jump_time > gpGlobals->time ||
       pBot.f_random_duck_time > gpGlobals->time)
   {
      return FALSE;
   }

   // Already jumping or ducking, or not on ground, or on ladder
   if(FBitSet(pEdict->v.button, IN_DUCK) || FBitSet(pEdict->v.button, IN_JUMP) ||
       !pBot.b_on_ground || pBot.b_on_ladder || pBot.b_in_water)
   {
      return FALSE;
   }

   // don't jump if trying to pick up item.
   if(pBot.pBotEnemy == NULL && !FNullEnt(pBot.pBotPickupItem) && !(pBot.pBotPickupItem->v.effects & EF_NODRAW) && !(pBot.pBotPickupItem->v.frame > 0))
      return FALSE;

   return TRUE;
}


static void BotDoRandomMovement_EvaluateConditions(bot_t &pBot, float moved_distance, qboolean &jump, qboolean &duck)
{
   // if in combat mode jump more
   jump = (pBot.prev_random_type != 1 && pBot.f_random_jump_time <= gpGlobals->time &&
           (!pBot.b_narrow_path || pBot.pBotEnemy != NULL) &&
           (moved_distance >= 10.0f || pBot.pBotEnemy != NULL) && pBot.f_move_speed > 1.0f &&
            RANDOM_LONG2(1, 100) <= skill_settings[pBot.bot_skill].random_jump_frequency);

   duck = (pBot.prev_random_type != 2 && pBot.f_random_duck_time <= gpGlobals->time &&
           pBot.pBotEnemy != NULL &&
           RANDOM_LONG2(1, 100) <= skill_settings[pBot.bot_skill].random_duck_frequency);
}


static qboolean BotDoRandomMovement_SelectAction(bot_t &pBot, qboolean &jump, qboolean &duck)
{
   // ofcourse if we get multiple matches here we need to select
   if(jump || duck)
   {
      if(jump && duck)
      {
         jump = RANDOM_FLOAT2(0, 100) <= 50.0f;
         duck = !jump;
      }
   }
   else
   {
      switch(pBot.prev_random_type)
      {
      case 1:
         pBot.f_random_jump_time = gpGlobals->time + RANDOM_FLOAT2(0.3,0.5);
         break;
      case 2:
         pBot.f_random_duck_time = gpGlobals->time + RANDOM_FLOAT2(0.3,0.5);
         break;
      default:
         break;
      }

      pBot.prev_random_type = 0;
      return TRUE;
   }

   return FALSE;
}


static void BotDoRandomMovement_ExecuteAction(bot_t &pBot, qboolean jump, qboolean duck)
{
   edict_t *pEdict = pBot.pEdict;

   // if in combat mode jump more
   if(jump)
   {
      pEdict->v.button |= IN_JUMP;

      pBot.prev_random_type = 1;
      //UTIL_ConsolePrintf("%s - Random jump\n", STRING(pEdict->v.netname));

      // duck mid-air?
      if(RANDOM_LONG2(1, 100) <= skill_settings[pBot.bot_skill].random_jump_duck_frequency)
      {
         //UTIL_ConsolePrintf("%s - Random duck-jump\n", STRING(pEdict->v.netname));
         pBot.f_random_jump_duck_time = gpGlobals->time + RANDOM_FLOAT2(0.15, 0.25);
         pBot.f_random_jump_duck_end = pBot.f_random_jump_duck_time + RANDOM_FLOAT2(0.3, 0.5);
         pBot.f_random_jump_time = pBot.f_random_jump_duck_end + RANDOM_FLOAT2(0.3, 0.6); // don't try too often
      }
      else
         pBot.f_random_jump_time = gpGlobals->time + RANDOM_FLOAT2(0.3, 0.6); // don't try too often

      return;
   }

   // combat mode random ducking
   if(duck)
   {
      pEdict->v.button |= IN_DUCK;

      pBot.prev_random_type = 2;
      //UTIL_ConsolePrintf("%s - Random duck\n", STRING(pEdict->v.netname));

      pBot.f_duck_time = gpGlobals->time + RANDOM_FLOAT2(0.3, 0.45);
      pBot.f_random_duck_time = pBot.f_duck_time + RANDOM_FLOAT2(0.3, 0.6); // don't try too often
   }
}


static void BotDoRandomJumpingAndDucking(bot_t &pBot, float moved_distance)
{
   //
   // PART1 -- handle actions that are not finished
   //
   if (BotRandomMovementHandlePending(pBot))
      return;

   //
   // PART2 -- return here if actions unfinished
   //
   if (!BotRandomMovementCanStart(pBot))
      return;

   //
   // PART3 -- start new actions, first check if contitions are right, then select, then act
   //

   qboolean jump, duck;

   BotDoRandomMovement_EvaluateConditions(pBot, moved_distance, jump, duck);

   if (BotDoRandomMovement_SelectAction(pBot, jump, duck))
      return;

   if (jump && BotJumpHurts(pBot))
   {
      pBot.f_random_jump_time = gpGlobals->time + RANDOM_FLOAT2(0.3, 0.5); // don't try too often
      return;
   }

   BotDoRandomMovement_ExecuteAction(pBot, jump, duck);
}


static void BotRunPlayerMove(bot_t &pBot, const float *viewangles, float forwardmove, float sidemove, float upmove, unsigned short buttons, byte impulse, byte msec)
{
   /*
      Calling sequence after calling g_engfuncs.pfnRunPlayerMove:

         1. CmdStart
         2. PlayerPreThink
         3. PM_Move
         4. PlayerPostThink
         5. CmdEnd
   */
   BotAimPre(pBot);
   g_engfuncs.pfnRunPlayerMove( pBot.pEdict, viewangles, forwardmove, sidemove, upmove, buttons, impulse, msec);
   BotAimPost(pBot);
}


static void BotThinkUpdateFrameTiming(bot_t &pBot)
{
   float frame_time = bot_think_spf;
   float msec = frame_time * 1000.0f;

   if (msec < 1.0f)
   {
      // msec too small for the engine, simulate 1ms, putting us ahead.
      pBot.f_frame_time = 0.001f; // 0.001s/frame = 1000 fps
      pBot.msecval = 1.0f;
      pBot.f_frame_accumulator += bot_think_spf - pBot.f_frame_time;
      return;
   }

   if (msec > 100.0f)
   {
      // msec too large for the engine, simulate 100ms, putting us less-behind.
      pBot.f_frame_time = 0.1f; // 0.1s/frame == 10fps
      pBot.msecval = 100.0f;
      pBot.f_frame_accumulator += bot_think_spf - pBot.f_frame_time;
      return;
   }

   // msec is just right for the engine, simulate trunc(msec), putting us where we should be.
   float ms_whole = truncf(msec);
   float ms_frac = msec - ms_whole;

   pBot.f_frame_time = frame_time;
   pBot.msecval = ms_whole;

   // Add any sub-millisecond time back to the accumulator so we don't lose it.
   pBot.f_frame_accumulator += ms_frac / 1000.0f;
}


static void BotThinkUpdatePhysicsState(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   pEdict->v.button = 0;
   pBot.f_move_speed = 0.0;

   // Get bot physics status
   pBot.b_on_ground = (pEdict->v.flags & FL_ONGROUND) == FL_ONGROUND;
   pBot.b_on_ladder = pEdict->v.movetype == MOVETYPE_FLY;
   pBot.b_in_water = pEdict->v.waterlevel == 2 || pEdict->v.waterlevel == 3;
   pBot.b_ducking = (pEdict->v.flags & FL_DUCKING) == FL_DUCKING;

   BotCheckWaterTime(pBot);

   pBot.b_low_health = BotLowHealth(pBot);

   BotUpdateHearingSensitivity(pBot);
}


static void BotThinkHandleEnemy_FindAndAim(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // remember enemy while looking elsewhere for a jump
   if(pBot.pBotEnemy != NULL && pBot.jump_state != JUMP_NONE && pBot.jump_link.src < 0 && IsAlive(pBot.pBotEnemy) &&
      (pBot.jump_state == JUMP_RUN_UP || pBot.f_jump_state_time + 0.5f > gpGlobals->time))
      return;

   if(BotWeaponCanAttack(pBot, FALSE) && BotLooksForEnemies(pBot))
   {
      // get enemy
      BotFindEnemy( pBot );

      if(pBot.pBotEnemy == NULL)
      {
         // if has zoom weapon and zooming, click off zoom
         if(pBot.current_weapon_index != -1 &&
            (weapon_select[pBot.current_weapon_index].type & WEAPON_FIRE_ZOOM) == WEAPON_FIRE_ZOOM &&
            pEdict->v.fov != 0 &&
            !(pEdict->v.button & (IN_ATTACK|IN_ATTACK2)))
         {
            pEdict->v.button |= IN_ATTACK2;
         }

         // if has aim spot weapon and have spot on, click spot off
         if(pBot.current_weapon_index != -1 &&
            weapon_select[pBot.current_weapon_index].iId == GEARBOX_WEAPON_EAGLE &&
            pBot.eagle_secondary_state != 0 &&
            !(pEdict->v.button & (IN_ATTACK|IN_ATTACK2)))
         {
            pEdict->v.button |= IN_ATTACK2;
            pBot.eagle_secondary_state = 0;
         }
      }
   }
}


static void BotThinkHandleEnemy_RunawayLogic(bot_t &pBot, edict_t *pAvoidEnemy)
{
   edict_t *pEdict = pBot.pEdict;

   //
   pBot.f_pause_time = 0;

   // don't have an enemy anymore so null out the pointer...
   char reason[64];
   BotTraceFormat(reason, sizeof(reason), "runaway h=%.0f a=%.0f",
      pEdict->v.health, pEdict->v.armorvalue);
   BotRemoveEnemy(pBot, FALSE, reason);

   int enemy_waypoint = WaypointFindNearest(pAvoidEnemy, 1024);
   int self_waypoint = WaypointFindNearest(pEdict, 1024);

   if(enemy_waypoint != -1 && self_waypoint != -1)
   {
      int runaway_waypoint = WaypointFindRunawayPath(self_waypoint, enemy_waypoint);

      //if(pBot.waypoint_goal != runaway_waypoint)
      //   UTIL_ConsolePrintf("[%s] Set runaway waypoint: %d -> %d", pBot.name, pBot.waypoint_goal, runaway_waypoint);

      pBot.wpt_goal_type = WPT_GOAL_LOCATION;
      pBot.waypoint_goal = runaway_waypoint;

      pBot.f_waypoint_goal_time = gpGlobals->time + 10.0f;
   }
}


static qboolean BotThinkHandleEnemy(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // Only need to check ammo, since ammo check for weapons includes weapons ;)
   pBot.b_has_enough_ammo_for_good_weapon = !BotAllWeaponsRunningOutOfAmmo(pBot, TRUE);
   pBot.b_only_has_weak_weapons = BotHasOnlyWeakWeapons(pBot);

   // fighting would keep bot in water
   if (!BotIsLeavingWater(pBot))
      BotThinkHandleEnemy_FindAndAim(pBot);

   if (BotThrowHandGrenade(pBot))
      return TRUE;

   BotDetonateSatchel(pBot);

   qboolean DidShootAtEnemy = FALSE;

   // does have an enemy?
   if (pBot.pBotEnemy != NULL)
   {
      if(BotCombatJump(pBot))
      {
         DidShootAtEnemy = TRUE;  // looks away from enemy
      }
      else if(BotWeaponCanAttack(pBot, FALSE) && (!pBot.b_low_health || pBot.f_last_time_attacked > gpGlobals->time - 3.0f))
      {
         // enemy might be forgotten when shooting
         const qboolean is_breakable = (UTIL_LookupBreakable(pBot.pBotEnemy) != NULL);

         BotShootAtEnemy( pBot );  // shoot at the enemy
         DidShootAtEnemy = (pBot.pBotEnemy != NULL);

         pBot.f_pause_time = 0;  // dont't pause if enemy exists

         // check if bot is on a ladder (stay there to shoot what blocks the way off)
         if (pBot.b_on_ladder && !is_breakable)
         {
            // bot is stuck on a ladder... jump off ladder
            BotJumpOffLadder(pBot);
         }
         // standing up in front of a duct would take it out of reach of crowbar
         else if (pBot.b_on_ladder && FBitSet(pEdict->v.flags, FL_DUCKING))
            pEdict->v.button |= IN_DUCK;
      }
      else
      {
         // need waypoint away from enemy?
         BotThinkHandleEnemy_RunawayLogic(pBot, pBot.pBotEnemy);
      }
   }

   return DidShootAtEnemy;
}


static void BotThinkHandleNavigation(bot_t &pBot, qboolean did_shoot, float moved_distance)
{
   edict_t *pEdict = pBot.pEdict;
   qboolean is_jumping = BotFollowJumpLink(pBot, did_shoot);
   qboolean is_camping = BotCamp(pBot, did_shoot);
   qboolean is_using_lift = !is_camping && BotUseLiftRoute(pBot, did_shoot);

   if(did_shoot)
   {
      BotInterruptTripmine(pBot);
   }
   else if (is_jumping)
   {
      pBot.f_pause_time = 0;
   }
   else if (is_camping)
   {
      // stay at the place
   }
   else if (is_using_lift)
   {
      // waiting, pressing button or riding
   }
   else if (BotDeployTripmine(pBot))
   {
      // stand still and face the wall
   }
   else if (pBot.f_pause_time > gpGlobals->time)  // is bot "paused"?
   {
      // you could make the bot look left then right, or look up
      // and down, to make it appear that the bot is hunting for
      // something (don't do anything right now)

      if(pBot.f_pause_look_time <= gpGlobals->time)
      {
         if(RANDOM_LONG2(1, 100) <= 50)
            pEdict->v.ideal_yaw += RANDOM_LONG2(30, 60);
         else
            pEdict->v.ideal_yaw -= RANDOM_LONG2(30, 60);

         if(pEdict->v.idealpitch > -30)
            pEdict->v.idealpitch -= RANDOM_LONG2(10, 30);
         else if(pEdict->v.idealpitch < 30)
            pEdict->v.idealpitch += RANDOM_LONG2(10, 30);

         BotFixIdealYaw(pEdict);
         BotFixIdealPitch(pEdict);

         pBot.f_pause_look_time = gpGlobals->time + RANDOM_FLOAT(0.5, 1.0);
      }
   }
   else
   {
      BotJustWanderAround(pBot, moved_distance);
   }
}


static void BotThinkAdjustSpeedForWaypoint(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;

   // does the bot have a waypoint?
   if (pBot.curr_waypoint_index != -1 && pBot.jump_state == JUMP_NONE)
   {
      // check if the next waypoint is a ladder waypoint... (item is taken first)
      if ((waypoints[pBot.curr_waypoint_index].flags & W_FL_LADDER) && pBot.pBotPickupItem == NULL && !BotWaitForLadder(pBot))
      {
         // check if the waypoint is at the top of a ladder AND
         // the bot isn't currenly on a ladder...
         if (pBot.waypoint_top_of_ladder && !pBot.b_on_ladder)
         {
            // is the bot on "ground" above the ladder?
            if (pBot.b_on_ground)
            {
               float waypoint_distance = (pEdict->v.origin - waypoints[pBot.curr_waypoint_index].origin).Length();

               if (waypoint_distance <= 20.0f)  // if VERY close...
                  pBot.f_move_speed = 20.0f;  // go VERY slow
               else if (waypoint_distance <= 100.0f)  // if fairly close...
                  pBot.f_move_speed = 50.0f;  // go fairly slow

               pBot.b_not_maxspeed = TRUE;

               pBot.ladder_dir = LADDER_DOWN;
            }
            else  // bot must be in mid-air, go to touch ladder without turning first...
            {
               // over the end of ladder the way down is where the waypoint is
               const Vector v_offset = BotIsAboveLadder(pBot) ? waypoints[pBot.curr_waypoint_index].origin - pEdict->v.origin : BotOffsetToLadder(pBot);

               if (DotProduct(v_offset, UTIL_AnglesToForward(Vector(0, pEdict->v.v_angle.y, 0))) <= 0.0f)
                  pBot.f_move_speed = -pBot.f_max_speed;
            }
         }
         else
         {
            // don't avoid walls for a while
            pBot.f_dont_avoid_wall_time = gpGlobals->time + 5.0;

            pBot.waypoint_top_of_ladder = FALSE;
         }
      }

      // check if the next waypoint is a crouch waypoint...
      if ((waypoints[pBot.curr_waypoint_index].flags & W_FL_CROUCH) && !pBot.b_on_ladder)
      {
         // this might be duck-jump waypoint.. check if waypoint is at lower height than current bot origin
         // (ducked player is not lifted from water over the edge)
         if((pBot.b_in_water && !(pEdict->v.button & IN_JUMP)) || waypoints[pBot.curr_waypoint_index].origin.z < pEdict->v.origin.z)
            pEdict->v.button |= IN_DUCK;  // duck down while moving forward
      }

      // narrow path: slow down for precision
      if (pBot.b_narrow_path && pBot.f_move_speed > 250.0f)
      {
         pBot.f_move_speed = 250.0f;
         pBot.b_not_maxspeed = TRUE;
      }
   }
}


// Bot is still facing the ladder right after jumping off, moving towards it would stop the jump.
static qboolean BotIsStoppingLadderJump(const bot_t &pBot)
{
   const edict_t *pEdict = pBot.pEdict;

   if (pBot.b_on_ladder || pBot.f_ladder_jump_time + 1.0f <= gpGlobals->time)
      return FALSE;

   return DotProduct(pEdict->v.velocity, UTIL_AnglesToForward(Vector(0, pEdict->v.v_angle.y, 0))) * pBot.f_move_speed < 0.0f;
}


// Next to a drop only the way that bot came along is safe to back up.
static qboolean BotCanBackAway(const bot_t &pBot)
{
   if (!pBot.b_narrow_path)
      return TRUE;

   if (pBot.curr_waypoint_index == -1 || pBot.v_prev_waypoint_origin.is_zero_vector())
      return FALSE;

   const edict_t *pEdict = pBot.pEdict;
   Vector v_path = waypoints[pBot.curr_waypoint_index].origin - pBot.v_prev_waypoint_origin;

   v_path.z = 0;
   v_path = v_path.Normalize();

   return DotProduct(v_path, UTIL_AnglesToForward(Vector(0, pEdict->v.v_angle.y, 0))) > 0.98f &&
          DotProduct(v_path, pEdict->v.origin - pBot.v_prev_waypoint_origin) > 48.0f;
}


// Velocity after this frame, with sv_friction 4 and sv_accelerate 10
static Vector BotNextVelocity(const bot_t &pBot, Vector v_wish)
{
   const edict_t *pEdict = pBot.pEdict;

   if (FBitSet(pEdict->v.flags, FL_DUCKING))
      v_wish = v_wish * 0.333f;

   const Vector v_dir = v_wish.Normalize();
   const Vector v_new = Vector(pEdict->v.velocity.x, pEdict->v.velocity.y, 0) * MAX(1.0f - 4.0f * pBot.f_frame_time, 0.0f);
   const float add_speed = MIN(v_wish.Length() - DotProduct(v_new, v_dir), 10.0f * v_wish.Length() * pBot.f_frame_time);

   return (add_speed > 0.0f) ? v_new + v_dir * add_speed : v_new;
}


// Would this movement take bot over an edge where the fall hurts? v_new is velocity after this frame.
static qboolean BotMovesOverEdge(const bot_t &pBot, const Vector &v_move, Vector &v_new)
{
   v_new = BotNextVelocity(pBot, v_move);

   // stopping takes about 0.1 seconds, and can start only on the next frame
   return v_new.Length() >= 1.0f && BotFallHurtsAhead(pBot, v_new * MAX(0.1f, 1.5f * pBot.f_frame_time), v_new);
}


// Turn back before an edge where the fall hurts.
static void BotStopAtEdge(bot_t &pBot, float &f_strafe_speed)
{
   const edict_t *pEdict = pBot.pEdict;

   if (!pBot.b_on_ground || pBot.b_on_ladder || pBot.b_in_water || FBitSet(pEdict->v.button, IN_JUMP) || BotIsUsingTeleport(pBot))
      return;

   // otherwise bot follows its path
   if (pBot.pBotEnemy == NULL && pBot.f_grenade_found_time + 1.0f <= gpGlobals->time)
      return;

   const Vector v_angle(0, pEdict->v.v_angle.y, 0);
   const Vector v_forward = UTIL_AnglesToForward(v_angle), v_right = UTIL_AnglesToRight(v_angle);
   Vector v_new, v_next;

   if (!BotMovesOverEdge(pBot, v_forward * pBot.f_move_speed + v_right * f_strafe_speed, v_new))
      return;

   Vector v_back = v_new.Normalize() * -pBot.f_max_speed;

   // in a corner this can lead over the other edge
   if (BotMovesOverEdge(pBot, v_back, v_next))
      v_back = Vector(pEdict->v.velocity.x, pEdict->v.velocity.y, 0).Normalize() * -pBot.f_max_speed;

   pBot.f_move_speed = DotProduct(v_back, v_forward);
   f_strafe_speed = DotProduct(v_back, v_right);
   pBot.f_move_direction = (pBot.f_move_speed < 0.0f) ? -1.0f : 1.0f;
   pBot.f_strafe_direction = copysignf(pBot.f_strafe_direction, f_strafe_speed);
}


// Bot turns in a circle that is wider than many walkways. Do not slide over an edge that is beside the way.
static void BotStayOnWay(bot_t &pBot, float &f_strafe_speed)
{
   const edict_t *pEdict = pBot.pEdict;

   // BotStopAtEdge() handles these
   if (pBot.pBotEnemy != NULL || pBot.f_grenade_found_time + 1.0f > gpGlobals->time)
      return;

   if (!pBot.b_on_ground || pBot.b_on_ladder || pBot.b_in_water || FBitSet(pEdict->v.button, IN_JUMP) ||
       (pBot.b_not_maxspeed && !pBot.b_narrow_path) || (pBot.pBotPickupItem == NULL && pBot.curr_waypoint_index == -1) || BotIsAtSpecialWaypoint(pBot))
      return;

   const Vector v_angle(0, pEdict->v.v_angle.y, 0);
   const Vector v_forward = UTIL_AnglesToForward(v_angle), v_right = UTIL_AnglesToRight(v_angle);
   const Vector v_new = BotNextVelocity(pBot, v_forward * pBot.f_move_speed + v_right * f_strafe_speed);
   Vector v_way = BotWay(pBot);

   // way goes down from the edge
   if (v_way.z < -100.0f)
      return;

   v_way.z = 0;
   v_way = v_way.Normalize();

   const float speed = v_new.Length(), way_speed = DotProduct(v_new, v_way);
   const float look_time = 0.15f;

   if (speed < 1.0f || (way_speed >= 0.0f && (v_new - v_way * way_speed).Length() < 50.0f) ||
       !BotFallHurtsAhead(pBot, v_new * look_time, v_new) || BotFallHurtsAhead(pBot, v_way * 64.0f, v_way * speed))
      return;

   const Vector v_wish = (v_way * MAX(way_speed, 0.0f) - v_new).Normalize() * pBot.f_max_speed;

   pBot.f_move_speed = DotProduct(v_wish, v_forward);
   f_strafe_speed = DotProduct(v_wish, v_right);
}


// Would moving there take bot over an edge where the fall hurts?
static qboolean BotRetreatHurts(const bot_t &pBot, const Vector &v_dir)
{
   edict_t *pEdict = pBot.pEdict;

   // in the air this stops a jump, but gives only a little speed to the new direction
   if (!pBot.b_on_ground && !pBot.b_on_ladder && !pBot.b_in_water)
   {
      const Vector v_velocity = pEdict->v.velocity + v_dir * MAX(30.0f - DotProduct(pEdict->v.velocity, v_dir), 0.0f);

      return JumpFallHurts(pEdict->v.origin, v_velocity, FBitSet(pEdict->v.flags, FL_DUCKING) ? head_hull : human_hull, pEdict);
   }

   // running bot needs about this much to turn
   return BotFallHurtsAhead(pBot, v_dir * 96.0f, v_dir * pBot.f_max_speed);
}


// Move backwards from a grenade, or sideways when there is an edge behind. Past the grenade is better than staying there.
static void BotBackAway(bot_t &pBot)
{
   const Vector v_angle(0, pBot.pEdict->v.v_angle.y, 0);
   const Vector v_forward = UTIL_AnglesToForward(v_angle), v_right = UTIL_AnglesToRight(v_angle);

   if (pBot.f_move_speed == 0.0f || !BotCanBackAway(pBot))
      return;

   if (!BotRetreatHurts(pBot, v_forward * copysignf(1.0f, -pBot.f_move_speed)))
   {
      pBot.f_move_speed = -pBot.f_move_speed;
      return;
   }

   if (!pBot.b_on_ground || pBot.b_narrow_path)
      return;

   float side = copysignf(1.0f, pBot.f_strafe_direction);

   for (int i = 0; i < 2; i++, side = -side)
   {
      if ((side > 0.0f ? BotCheckWallOnRight(pBot) : BotCheckWallOnLeft(pBot)) || BotRetreatHurts(pBot, v_right * side))
         continue;

      pBot.f_strafe_direction = side;
      pBot.f_move_speed = 1.0f;
      pBot.b_not_maxspeed = FALSE;
      return;
   }

   pBot.f_strafe_direction = 0.0f;
}


static void BotThinkFinalizeMovement(bot_t &pBot)
{
   edict_t *pEdict = pBot.pEdict;
   float f_strafe_speed;

   // jump is over
   if (!pBot.b_on_ladder && (pBot.b_on_ground || pBot.b_in_water))
      pBot.f_ladder_jump_time = -1.0f;

   if (BotIsStoppingLadderJump(pBot))
      pBot.f_move_speed = 0.0f;

   // save the previous speed (for checking if stuck)
   pBot.f_prev_speed = pBot.f_move_speed;

   // full strafe if bot isn't moving much else
   if(pBot.f_move_speed == 0.0f)
      f_strafe_speed = 0.0;
   else if(fabsf(pBot.f_move_speed) <= 20.0f)
      f_strafe_speed = pBot.f_strafe_direction * pBot.f_max_speed;
   else
      f_strafe_speed = pBot.f_strafe_direction * fabsf(pBot.f_move_speed);

   // direction of movement does not depend on view when getting ready to jump
   if(pBot.jump_state == JUMP_RUN_UP || pBot.jump_state == JUMP_RUN ||
      (pBot.jump_state == JUMP_FLYING && JumpHasStraightRun(pBot.jump_link)))
   {
      Vector v_angle(0, pEdict->v.v_angle.y, 0);

      f_strafe_speed = DotProduct(pBot.v_jump_move, UTIL_AnglesToRight(v_angle));
      pBot.f_move_speed = DotProduct(pBot.v_jump_move, UTIL_AnglesToForward(v_angle));
   }
   // normalize strafe and move to keep speed at normal level
   else if(f_strafe_speed != 0.0f || pBot.f_move_speed != 0.0f)
   {
      Vector2D calc;

      calc.x = f_strafe_speed;
      calc.y = pBot.f_move_speed;

      calc = calc.Normalize() * (pBot.b_on_ladder || pBot.b_not_maxspeed ? fabsf(pBot.f_move_speed) : pBot.f_max_speed);

      f_strafe_speed = calc.x;
      pBot.f_move_speed = calc.y;

      BotStopAtEdge(pBot, f_strafe_speed);
      BotStayOnWay(pBot, f_strafe_speed);

      if(0)
      {
         Vector v_angle = pEdict->v.v_angle;
         v_angle.x = 0;

         Vector v_right = UTIL_AnglesToRight(v_angle);
         Vector v_forward = UTIL_AnglesToForward(v_angle);

         Vector v_beam = v_forward * calc.y + v_right * calc.x;
         UTIL_DrawBeam(0, pEdict->v.origin, pEdict->v.origin + v_beam, 10, 2, 250, 50, 50, 200, 10);
      }
   }

   BotRunPlayerMove(pBot, pEdict->v.v_angle, pBot.f_move_speed,
                                f_strafe_speed, 0, pEdict->v.button, 0, (byte)pBot.msecval);
}


void BotThink( bot_t &pBot )
{
   edict_t *pEdict = pBot.pEdict;

   Vector v_diff;             // vector from previous to current location
   float moved_distance;      // length of v_diff vector (distance bot moved)

   pEdict->v.flags |= FL_THIRDPARTYBOT | FL_FAKECLIENT;

   if(pBot.name[0] == 0)  // name filled in yet?
      safe_strcopy(pBot.name, sizeof(pBot.name), STRING(pEdict->v.netname));
   if(pBot.userid <= 0)  // user id filled in yet?
      pBot.userid = GETPLAYERUSERID(pEdict);

   BotThinkUpdateFrameTiming(pBot);

   BotThinkUpdatePhysicsState(pBot);

   // does bot need to say a message and time to say a message?
   if ((pBot.b_bot_say) && (pBot.f_bot_say < gpGlobals->time))
   {
      pBot.b_bot_say = FALSE;

      UTIL_HostSay(pEdict, 0, pBot.bot_say_msg);
   }

   // in intermission.. don't do anything, freeze bot
   if(g_in_intermission)
   {
      // endgame chat..
      if(!pBot.b_bot_endgame)
      {
         pBot.b_bot_endgame = TRUE;
         BotChatEndGame(pBot);
      }

      BotRunPlayerMove(pBot, pEdict->v.v_angle, 0, 0, 0, 0, 0, (byte)pBot.msecval);
      return;
   }

   // if the bot is dead, randomly press fire to respawn...
   if ((pEdict->v.health < 1) || (pEdict->v.deadflag != DEAD_NO))
   {
      if (pBot.need_to_initialize)
      {
         BotDieInJump(pBot);
         BotSpawnInit(pBot);

         pBot.need_to_initialize = FALSE;

         // whine if killed
         BotChatWhine(pBot);
      }

      if (RANDOM_LONG2(1, 100) <= 50)
         pEdict->v.button = IN_ATTACK;

      BotRunPlayerMove(pBot, pEdict->v.v_angle, pBot.f_move_speed, 0, 0, pEdict->v.button, 0, (byte)pBot.msecval);

      return;
   }

   // random chatting
   BotChatTalk(pBot);

   // set this for the next time the bot dies so it will initialize stuff
   if (pBot.need_to_initialize == FALSE)
   {
      pBot.need_to_initialize = TRUE;
      pBot.f_bot_spawn_time = gpGlobals->time;
      pBot.killer_edict = NULL;  // not every death has a message
   }

   BotCheckTeleport(pBot);
   BotStatsThink(pBot);

   // don't do anything while blinded
   if (pBot.blinded_time > gpGlobals->time)
   {
      if (pBot.idle_angle_time <= gpGlobals->time)
      {
         pBot.idle_angle_time = gpGlobals->time + RANDOM_FLOAT2(0.5, 2.0);

         pEdict->v.ideal_yaw = pBot.idle_angle + RANDOM_FLOAT2(0.0, 60.0) - 30.0;

         BotFixIdealYaw(pEdict);
      }

      // turn towards ideal_yaw by yaw_speed degrees (slower than normal)
      BotChangeYaw( pBot, pEdict->v.yaw_speed / 2 );

      BotRunPlayerMove(pBot, pEdict->v.v_angle, pBot.f_move_speed, 0, 0, pEdict->v.button, 0, (byte)pBot.msecval);

      return;
   }
   else
   {
      pBot.idle_angle = pEdict->v.v_angle.y;
   }

   // set to max speed
   pBot.f_move_speed = pBot.f_max_speed;
   pBot.b_not_maxspeed = FALSE;

   if (pBot.f_speed_check_time <= gpGlobals->time)
   {
      // see how far bot has moved since the previous position...
      v_diff = pBot.v_prev_origin - pEdict->v.origin;
      moved_distance = v_diff.Length();

      // save current position as previous
      pBot.v_prev_origin = pEdict->v.origin;
      pBot.f_speed_check_time = gpGlobals->time + 0.2;
   }
   else
   {
      moved_distance = 2.0;
   }

   // if the bot is not underwater AND not in the air (or on ladder),
   // check if the bot is about to fall off high ledge or into water...
   if (!pBot.b_in_water && pBot.b_on_ground && !pBot.b_on_ladder && pBot.jump_state == JUMP_NONE &&
       (pBot.f_drop_check_time < gpGlobals->time))
   {
      pBot.f_drop_check_time = gpGlobals->time + 0.05;

      BotLookForDrop( pBot );
   }

   // reset pause time if being attacked
   if((gpGlobals->time - pBot.f_last_time_attacked) < 1.0f)
      pBot.f_pause_time = 0;

   // turn towards ideal_pitch by pitch_speed degrees
   BotChangePitch( pBot, pEdict->v.pitch_speed );

   // turn towards ideal_yaw by yaw_speed degrees
   BotChangeYaw( pBot, pEdict->v.yaw_speed );

   qboolean DidShootAtEnemy = BotThinkHandleEnemy(pBot);

   BotThinkHandleNavigation(pBot, DidShootAtEnemy, moved_distance);

   BotThinkAdjustSpeedForWaypoint(pBot);

   if (pBot.f_grenade_search_time <= gpGlobals->time)
   {
      pBot.f_grenade_search_time = gpGlobals->time + 0.1;

      // does the bot see any grenades laying/flying about?
      if (BotLookForGrenades( pBot ))
         pBot.f_grenade_found_time = gpGlobals->time;
   }

   if (pBot.f_grenade_found_time + 1.0 > gpGlobals->time && !BotIsHoldingForLift(pBot))
   {
      // move backwards for 1.0 second after seeing a grenade...
      pBot.f_strafe_direction = pBot.b_narrow_path ? 0.0f : RANDOM_FLOAT2(0, 1) * (pBot.f_strafe_direction>=0?1:-1);
      BotBackAway(pBot);

      // disable normal strafe code until we have cleared grenade, but not longer: this direction can lead off the path
      pBot.f_strafe_time = gpGlobals->time + 0.1f;
   }

   if (pBot.jump_state == JUMP_NONE && !BotIsHoldingForLift(pBot))
      BotDoStrafe(pBot);
   else
      pBot.f_strafe_direction = 0;

   if (pBot.f_duck_time > gpGlobals->time)
      pEdict->v.button |= IN_DUCK;  // need to duck (crowbar attack, and random combat ducking)

   // is the bot "paused"? or longjumping?
   if (pBot.f_pause_time > gpGlobals->time || pBot.f_longjump_time > gpGlobals->time)
      pBot.f_move_speed = pBot.f_strafe_direction = 0;  // don't move while pausing

   if (BotIsHoldingCampPlace(pBot))
   {
      pBot.f_move_speed = pBot.f_strafe_direction = 0;
      pEdict->v.button = (pEdict->v.button & ~IN_JUMP) | IN_DUCK;
   }
   else if (BotIsHoldingForLift(pBot))
   {
      pBot.f_strafe_direction = 0;
      pEdict->v.button &= ~IN_JUMP;
   }
   else
      BotDoRandomJumpingAndDucking(pBot, moved_distance);

   BotDuckUnderTeamTripmines(pBot);

   BotThinkFinalizeMovement(pBot);
}
