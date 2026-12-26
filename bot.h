//
// JK_Botti - be more human!
//
// bot.h
//

#ifndef BOT_H
#define BOT_H

#include <ctype.h>
#include "safe_snprintf.h"

#include "compiler.h"


//
#define JKASSERT(_x_) \
    do { if (unlikely(!!(_x_))) UTIL_AssertConsolePrintf(__FILE__, #_x_, __LINE__); } while(0)


// stuff for Win32 vs. Linux builds

#ifdef __linux__
#define Sleep sleep
#define stricmp strcasecmp
#define strcmpi strcasecmp
#define strnicmp strncasecmp
typedef int BOOL;
#endif


// for detecting submods
#define SUBMOD_HLDM 0
#define SUBMOD_SEVS 1
#define SUBMOD_BUBBLEMOD 2
#define SUBMOD_XDM 3
#define SUBMOD_OP4 4
#define SUBMOD_ARENA 5


// global defines
#define PLAYER_SEARCH_RADIUS (64 - 4.0)


// define a new bit flag for bot identification
#define FL_THIRDPARTYBOT (1 << 27)


// teamplay_gamerules.h
#define MAX_TEAMNAME_LENGTH     16
#define MAX_TEAMS               32
#define TEAMPLAY_TEAMLISTLENGTH (MAX_TEAMS*MAX_TEAMNAME_LENGTH)


#define LADDER_UNKNOWN  0
#define LADDER_UP       1
#define LADDER_DOWN     2

#define WANDER_LEFT  1
#define WANDER_RIGHT 2

#define RESPAWN_IDLE             1
#define RESPAWN_NEED_TO_RESPAWN  2
#define RESPAWN_IS_RESPAWNING    3

// waypoint goal types
#define WPT_GOAL_NONE      0
#define WPT_GOAL_HEALTH    1
#define WPT_GOAL_ARMOR     2
#define WPT_GOAL_WEAPON    3
#define WPT_GOAL_AMMO      4
#define WPT_GOAL_ITEM      5
#define WPT_GOAL_LOCATION  8
#define WPT_GOAL_TRACK_SOUND  9
#define WPT_GOAL_ENEMY     10
#define WPT_GOAL_LEAVE_WATER 11
#define WPT_GOAL_SNIPE     12
#define WPT_GOAL_CAMP      13

#define BOT_MAX_WATER_TIME 10.0f  // seconds in water before bot looks for way out, also pause between tries
#define MAX_CLIMB_FROM_WATER 72.0f  // height of waypoint above surface: edge at top of the swimmer, player standing on it
#define BOT_LEAVE_WATER_TIME 30.0f  // seconds to try before giving up for a while

// instant damage (from cbase.h)
#define DMG_CRUSH       (1 << 0) // crushed by falling or moving object
#define DMG_BURN        (1 << 3) // heat burned
#define DMG_FREEZE         (1 << 4) // frozen
#define DMG_FALL        (1 << 5) // fell too far
#define DMG_SHOCK       (1 << 8) // electric shock
#define DMG_DROWN       (1 << 14)   // Drowning
#define DMG_NERVEGAS    (1 << 16)   // nerve toxins, very bad
#define DMG_RADIATION      (1 << 18)   // radiation exposure
#define DMG_DROWNRECOVER   (1 << 19)   // drowning recovery
#define DMG_ACID        (1 << 20)   // toxic chemicals or acid burns
#define DMG_SLOWBURN    (1 << 21)   // in an oven
#define DMG_SLOWFREEZE     (1 << 22)   // in a subzero freezer


#define BOT_SKIN_LEN 32
#define BOT_NAME_LEN 32

#define MAX_BOT_CHAT 100


typedef struct
{
   int    index;
   char * skin;
   char * name;
   int    skill;
   int    top_color;
   int    bottom_color;
} cfg_bot_record_t;

typedef struct breakable_list_s
{
   qboolean inuse;

   struct breakable_list_s * next;
   qboolean material_breakable;
   edict_t *pEdict;
} breakable_list_t;

typedef struct
{
   int  iId;     // weapon ID
   int  iClip;   // amount of ammo in the clip
   int  iAmmo1;  // amount of ammo in primary reserve
   int  iAmmo2;  // amount of ammo in secondary reserve
} bot_current_weapon_t;

#define MAX_OWN_TRIPMINES 3

typedef struct
{
   edict_t *pEdict;
   Vector v_origin;
   Vector v_end;  // where the beam ends
   float f_time;  // when placed
} own_tripmine_t;

// bot.jump_state
#define JUMP_NONE    0
#define JUMP_RUN_UP  1
#define JUMP_FLYING  2
#define JUMP_RUN     3  // straight to the edge, drop and normal jump

// jump_link_t.type
#define JUMP_LINK_LONGJUMP 0
#define JUMP_LINK_GAUSS    1
#define JUMP_LINK_DROP     2  // walking off a ledge
#define JUMP_LINK_RUNJUMP  3  // normal jump
#define JUMP_LINK_TYPES    4

typedef struct
{
   int type;
   int src;          // waypoints
   int dst;
   Vector v_launch;  // last safe place before the edge for drop
   Vector v_land;
   float f_charge;   // charge time of gauss, 0 for others
   float f_run;      // straight run before v_launch, 0 when not needed
   int fails;        // missed times after last landing
   float f_avoid_until;
   float f_avoid_time;   // next time, gets longer
} jump_link_t;

// jump_link_t.src for jumps in combat, no waypoints
#define JUMP_ATTACK  -1
#define JUMP_FLEE    -2
#define JUMP_DODGE   -3

// Counted since bot joined or map started
typedef struct
{
   float f_alive;                    // seconds
   float f_no_waypoint;              // without waypoint and enemy
   float f_enemy;
   float f_ladder;
   float f_water;
   float f_distance;                 // teleporting is not included
   int nav_timeouts;
   int stuck;
   int items;
   int jumps, jumps_failed;          // on route, with long jump and gauss
   // failed ones do not include interrupted
   int drops, drops_failed;          // walking off a ledge
   int runjumps, runjumps_failed;    // normal jump over a gap
   int combat_jumps;
   int lifts, lifts_failed;
   int teleports, teleports_failed;

   float f_nav_timeout_time;
   float f_stuck_time;
   float f_item_time;
   float f_last_time;
   Vector v_last_origin;
   qboolean b_last_known;            // FALSE after respawn and teleporting
   qboolean b_riding_lift;
   int ridden_lift;                  // valid when b_riding_lift
} bot_stats_t;

typedef struct
{
   qboolean is_used;
   int userid;

   int cfg_bot_index;

   edict_t *pEdict;
   qboolean need_to_initialize;

   char name[BOT_NAME_LEN];
   char skin[BOT_SKIN_LEN];
   int bot_skill;
   int weapon_skill;

   float f_recoil;

   float f_kick_time;
   float f_create_time;
   float f_frame_time;
   float f_bot_spawn_time;

   int chat_percent;
   int taunt_percent;
   int whine_percent;
   int endgame_percent;
   int chat_tag_percent;
   int chat_drop_percent;
   int chat_swap_percent;
   int chat_lower_percent;

   double connect_time;
   double stay_time;

   qboolean b_on_ground;
   qboolean b_on_ladder;
   qboolean b_in_water;
   qboolean b_ducking;
   qboolean b_has_enough_ammo_for_good_weapon;
   qboolean b_only_has_weak_weapons;
   qboolean b_low_health;

   int eagle_secondary_state;

   // things from pev in CBasePlayer...
   float idle_angle;
   float idle_angle_time;
   float blinded_time;

   float f_frame_accumulator;

   float msecval;

   float f_max_speed;
   float f_prev_speed;
   float f_speed_check_time;
   Vector v_prev_origin;

   float f_find_item;
   edict_t *pBotPickupItem;
   int pickup_item_serial;
   edict_t *pIgnoredItem;            // bot could not get this one
   int ignored_item_serial;          // entity slots are reused
   float f_ignore_item_time;

   float f_enemy_found_time;

   int ladder_dir;
   float f_ladder_blocked_time;  // keep ladder_dir until this time, way to the next waypoint is blocked
   float f_ladder_wait_start;    // when bot stopped to let others off the ladder
   float f_ladder_wait_time;     // when they were last seen on the way
   float f_ladder_progress_time;  // when bot was last seen getting up or down
   float f_ladder_progress_height;
   float f_end_use_ladder_time;
   float f_ladder_jump_time;
   qboolean  waypoint_top_of_ladder;

   float f_wall_check_time;
   float f_wall_on_right;
   float f_wall_on_left;
   float f_dont_avoid_wall_time;
   float f_look_for_waypoint_time;
   float f_jump_time;
   float f_drop_check_time;

   int wander_dir;
   qboolean b_not_maxspeed;
   float f_move_direction;
   float f_strafe_direction;  // 0 = none, negative = left, positive = right
   float f_strafe_time;
   float f_exit_water_time;
   float f_enter_water_time;         // when current swim started, 0 = not swimming
   float f_last_water_time;
   float f_leave_water_time;         // when bot started to leave water, 0 = not leaving
   float f_leave_water_retry_time;   // no new try before this

   float f_waypoint_time;
   float f_waypoint_heading_time;    // when bot was last heading to the waypoint
   int curr_waypoint_index;
   int prev_waypoint_index[5];
   float f_random_waypoint_time;
   int waypoint_goal;
   float f_waypoint_goal_time;
   float prev_waypoint_distance;
   int prev_distance_waypoint;       // waypoint that prev_waypoint_distance is for
   int wpt_goal_type;
   int trace_last_stuck_wpt;         // dedup: last wpt logged for stuck trace
   qboolean b_narrow_path;           // currently on narrow geometry (ramp, bridge, cliff)
   Vector v_prev_waypoint_origin;    // previous waypoint origin for path-following steering
   edict_t *pTrackSoundEdict;        // used when wpt_goal_type == WPT_GOAL_TRACK_SOUND
   float f_track_sound_time;         // how long we track sound?
   float f_sound_goal_check_time;    // throttle interrupting random wander for combat sounds
   int last_sound_goal_waypoint;     // avoid re-selecting a sound waypoint just reached
   float f_last_sound_goal_time;

#define EXCLUDE_POINTS_COUNT 10
   int exclude_points[EXCLUDE_POINTS_COUNT+1];  // ten item locations + 1 null

   float f_last_item_found;
   float f_item_heading_time;       // last time when bot was able to go to item

   edict_t *pBotEnemy;
   float f_bot_see_enemy_time;
   Vector v_bot_see_enemy_origin;
   float f_next_find_visible_sound_enemy_time;

   float f_last_time_attacked;

   edict_t *killer_edict;
   qboolean  b_bot_say;
   float f_bot_say;
   char  bot_say_msg[256];
   float f_bot_chat_time;
   qboolean b_bot_endgame;

   float f_duck_time;

   float f_random_jump_time;
   float f_random_jump_duck_time;
   float f_random_jump_duck_end;
   float f_random_duck_time;
   int prev_random_type;

   qboolean b_longjump;
   float f_combat_longjump;          // next time to consider longjump in combat
   float f_longjump_time;
   qboolean b_longjump_do_jump;

   int jump_state;                   // jump over a gap on the route
   jump_link_t jump_link;
   float f_jump_state_time;
   float f_jump_start_time;          // selected on the route
   Vector v_jump_move;               // velocity wanted before the jump
   float f_jump_retry_time;          // no jumps until this time, previous one failed
   int jump_goal;                    // waypoint goal for which b_jump_for_goal was decided
   qboolean b_jump_for_goal;         // use long jumps
   int jump_launch_waypoint;         // route continues from this waypoint with a jump
   qboolean b_gaussjump_for_goal;
   qboolean b_drop_for_goal;
   qboolean b_runjump_for_goal;
   float f_jump_health;              // before the jump

   float f_gauss_charge_start;       // 0 when not charging for a jump
   int gauss_charge_ammo;            // ammo before charging
   float f_gauss_hold_time;          // keep charged shot for enemy until this time
   Vector v_combat_jump_dir;
   float f_combat_gaussjump_time;    // next time to consider gauss jump in combat

   int lift_avoided;                 // index of lift that did not work, until f_lift_avoid_time
   float f_lift_avoid_time;
   float f_lift_hold_start;          // waiting for or riding a lift since this time
   float f_lift_hold_time;           // latest time when doing that
   float f_lift_use_time;
   int lift_index;                   // lift of latest waiting or riding
   edict_t *pLiftControl;            // button or trigger that bot is going to use
   Vector v_lift_control_place;      // place where to use it
   float f_lift_control_time;        // latest time when going there
   int lift_control_waypoint;        // current waypoint when control was selected
   qboolean b_lift_control_high;     // lift is wanted to its upper position

   Vector v_last_origin;             // place at previous frame, for noticing teleport
   Vector v_last_velocity;
   qboolean b_last_origin_known;
   int teleport_avoided;             // waypoint of teleport that did not work, until f_teleport_avoid_time
   float f_teleport_avoid_time;

   int camp_type;                    // WPT_GOAL_SNIPE or WPT_GOAL_CAMP when bot stays at camp_waypoint
   int camp_waypoint;                // current or previous one, -1 = none
   qboolean b_camp_in_place;         // stopped and ducked
   float f_camp_arrive_time;         // time to stop walking to the exact place
   float f_camp_end;
   float f_camp_look_time;           // next time to look elsewhere
   float f_next_camp_time;
   Vector v_camp_watch;              // weapon that enemies come for
   qboolean b_camper;                // likes to camp near strong weapons

   float f_sniper_aim_time;

   float f_shoot_time;
   float f_primary_charging;
   float f_secondary_charging;
   float f_satchel_throw_time;     // >0 = throwing satchel, value = give up time
   int   satchel_throw_ammo;       // satchels left before the throw
   float f_satchel_detonate_time;  // >0 = satchels deployed, value = deadline for force-detonate, or for giving up when b_satchel_detonating
   float f_satchel_check_time;     // throttle for proximity checks
   qboolean b_satchel_detonating;  // TRUE = committed to detonation, waiting for weapon switch
   qboolean b_satchel_retried;     // detonation has failed once since the last throw
   float f_enemy_hidden_time;        // >0 = enemy went out of sight, not yet decided whether to throw hand grenade
   float f_handgrenade_ready_time;   // >0 = throwing hand grenade, value = when weapon switch is over
   float f_handgrenade_give_up_time; // when to stop if the pin is not pulled by then
   float f_handgrenade_release_time; // >0 = attack has been released
   float f_handgrenade_pitch;        // view pitch for the throw
   Vector v_handgrenade_target;      // floor where enemy was seen
   int   handgrenade_ammo;           // grenades left before the throw
   int   handgrenade_prev_weapon_id; // weapon to switch back to
   int   charging_weapon_id;
   own_tripmine_t own_tripmines[MAX_OWN_TRIPMINES];  // not cleared on death, mines stay in the map
   float f_tripmine_search_time;   // next time to look for a place for tripmine
   float f_tripmine_deploy_end;    // >0 = placing tripmine, value = give up time
   int   tripmine_prev_weapon_id;  // weapon to switch back to
   float f_grenade_search_time;
   float f_grenade_found_time;
   float f_satchel_seen_time;
   float f_satchel_retreat_start;
   int   satchel_retreats;         // in a row
   int current_weapon_index;
   float current_opt_distance;

   float f_move_speed;
   float f_pause_time;
   float f_pause_look_time;
   float f_sound_update_time;

   qboolean  b_see_tripmine;
   qboolean  b_shoot_tripmine;
   Vector v_tripmine;
   edict_t *tripmine_edict;

   qboolean  b_use_health_station;
   float f_use_health_time;
   qboolean  b_use_HEV_station;
   float f_use_HEV_time;

   qboolean  b_use_button;
   float f_use_button_time;
   qboolean  b_lift_moving;

   Vector v_use_target;

   int   logo_percent;
   qboolean  b_spray_logo;
   float f_spray_logo_time;
   char  logo_name[16];
   int   top_color;
   int   bottom_color;

   float f_reaction_target_time;  // time when enemy targeting starts

   float f_weaponchange_time;

   float f_current_hearing_sensitivity;

   qboolean b_set_special_shoot_angle;
   float f_special_shoot_angle;

   bot_current_weapon_t current_weapon;  // one current weapon for each bot
   int m_rgAmmo[MAX_AMMO_SLOTS];  // total ammo amounts (1 array for each bot)

   bot_stats_t stats;
} bot_t;

#define MAX_TEAMS 32
#define MAX_TEAMNAME_LENGTH 16

#define MAX_FLAGS  5

typedef struct {
   edict_t *edict;
   int  team_no;
} FLAG_S;

#define MAX_BACKPACKS 100

typedef struct {
   edict_t *edict;
   int  armor;   // 0=none
   int  health;  // 0=none
   int  ammo;    // 0=none
   int  team;    // 0=all, 1=Blue, 2=Red, 3=Yellow, 4=Green
} BACKPACK_S;


#define MAX_SKINS 200

typedef struct
{
   qboolean skin_used;
   char model_name[BOT_SKIN_LEN];
   char bot_name[32];
} skin_t;

typedef struct
{
   qboolean can_modify;
   char text[81];
} bot_chat_t;

typedef struct
{
   char identification[4];    // should be WAD2 (or 2DAW) or WAD3 (or 3DAW)
   int  numlumps;
   int  infotableofs;
} wadinfo_t;

typedef struct
{
   int  filepos;
   int  disksize;
   int  size;              // uncompressed
   char type;
   char compression;
   char pad1, pad2;
   char name[16];          // must be null terminated
} lumpinfo_t;

extern bot_t bots[32];
extern int submod_id;
extern int m_spriteTexture;

//void UpdateClientData(const struct edict_s *ent, int sendweapons, struct clientdata_s *cd);

#include "util.h"
#include "bot_func.h"
#include "bot_inline_funcs.h"

#endif // BOT_H
