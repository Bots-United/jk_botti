//
// JK_Botti - be more human!
//
// waypoint.cpp
//

#include <string.h>

#ifndef __linux__
#include <io.h>
#endif

#include <fcntl.h>

#include <sys/stat.h>

#include <malloc.h>

#include <extdll.h>
#include <dllapi.h>
#include <h_export.h>
#include <meta_api.h>

#include "bot.h"
#include "waypoint.h"
#include "bot_weapons.h"
#include "player.h"
#include "bot_jump.h"
#include "bot_camp.h"
#include "bot_lift.h"
#include "bot_teleport.h"

#define Z_PREFIX
#include "zlib/zlib.h"


extern int m_spriteTexture;


// waypoints with information bits (flags)
WAYPOINT waypoints[MAX_WAYPOINTS];

// number of waypoints currently in use
int num_waypoints;

// declare the array of head pointers to the path structures...
PATH paths[MAX_WAYPOINTS];

// time that this waypoint was displayed (while editing)
float wp_display_time[MAX_WAYPOINTS];

// Collect max half of total waypoints
WAYPOINT spawnpoints[MAX_WAYPOINTS / 2];
int num_spawnpoints = 0;

// Has to change when distances are calculated in a new way, old files are then not used.
#define WAYPOINT_MATRIX_HEADER "jkbotti_matrixD\0"

// Added to length of path where bot gets hurt by falling. There can be no other way, so these paths are still used.
#define WAYPOINT_FALL_DISTANCE 500

// Added to length of path where train stands on the way. Train can leave, and there can be no other way.
#define WAYPOINT_TRAIN_DISTANCE 2000

// memory storage for matrix arrays
unsigned short waypoint_matrix_mem_array_shortest_path[MAX_WAYPOINT_MATRIX];
unsigned short waypoint_matrix_mem_array_from_to_array[MAX_WAYPOINT_MATRIX];

// debuging settings
qboolean g_waypoint_on = FALSE;
qboolean g_path_waypoint = FALSE;

//
static Vector block_list[MAX_WAYPOINTS];
static int block_list_endlist = 0;
static const int block_list_size = MAX_WAYPOINTS;

//
qboolean g_waypoint_paths = FALSE;  // have any paths been allocated?
qboolean g_auto_waypoint = TRUE;
qboolean g_path_waypoint_enable = TRUE;
qboolean g_waypoint_updated = FALSE;
qboolean g_waypoint_testing = FALSE;
float f_path_time = 0.0;
int g_lifts_added = 0;
static qboolean g_water_routes_checked = FALSE;
static qboolean g_ladders_checked = FALSE;
static qboolean g_teleports_checked = FALSE;

// Waypoints as they were before repairs at map start, for saving items found from the map
typedef struct
{
   WAYPOINT waypoint;
   PATH path;
} waypoint_backup_t;

static qboolean g_waypoint_repaired = FALSE;
static waypoint_backup_t *unrepaired_waypoints = NULL;
static int num_unrepaired_waypoints = 0;

unsigned int route_num_waypoints;
unsigned short *shortest_path = NULL;
unsigned short *from_to = NULL;
BOOL wp_matrix_initialized = FALSE;
BOOL wp_matrix_save_on_mapend = FALSE;

//
static qboolean WaypointReachable(const Vector &v_src, const Vector &v_dest, const int reachable_flags);
static qboolean WaypointConnectTeleports(void);
static void WaypointSlowFloydsStop(void);
static void WaypointRouteInit(qboolean ForceRebuild);
static edict_t *WaypointFindItemOfType(int wpt_index, int flags, int itemflags);


static void WaypointFreeBackup(void)
{
   free(unrepaired_waypoints);
   unrepaired_waypoints = NULL;
   num_unrepaired_waypoints = 0;
}


static waypoint_backup_t *WaypointCopyAll(void)
{
   waypoint_backup_t *copy = (waypoint_backup_t *)malloc(sizeof(waypoint_backup_t) * MAX(num_waypoints, 1));

   for (int i = 0; copy != NULL && i < num_waypoints; i++)
   {
      copy[i].waypoint = waypoints[i];
      copy[i].path = paths[i];
   }

   return copy;
}


//
static qboolean WaypointIsRouteValid(int src, int dest)
{
   if(unlikely(!wp_matrix_initialized) ||
      unlikely(from_to == NULL) ||
      unlikely(src < 0) ||
      unlikely(dest < 0) ||
      unlikely(src >= (int)route_num_waypoints) ||
      unlikely(dest >= (int)route_num_waypoints))
      return(FALSE);

   return(TRUE);
}


//
static void WaypointAddBlock(const Vector &origin)
{
   if(block_list_endlist == block_list_size)
   {
      return;
   }

   block_list[block_list_endlist++] = origin;
}

//
static qboolean WaypointInBlockRadius(const Vector &origin)
{
   TraceResult tr;

   for(int i = 0; i < block_list_endlist; i++)
   {
      // if distance is enough, don't block
      if((block_list[i] - origin).Length() > 800.0f)
         continue;

      // within block distance check if visible
      UTIL_TraceMove( block_list[i], origin, ignore_monsters, NULL, &tr );

      // block visible
      if(tr.fStartSolid || tr.fAllSolid || tr.flFraction > 0.999999f)
         return(TRUE);
   }

   return(FALSE);
}


#ifdef _DEBUG
static void WaypointDebug(void)
{
   int y = 1, x = 1;

   FILE *fp=fopen("jk_botti.txt","a");
   fprintf(fp,"WaypointDebug: LINKED LIST ERROR!!!\n");
   fclose(fp);

   x = x - 1;  // x is zero
   y = y / x;  // cause an divide by zero exception

   return;
}
#endif


// Lift end is in the air when lift is not there.
static qboolean WaypointIsMissingLift(int index)
{
   if (!(waypoints[index].flags & W_FL_LIFT_END))
      return FALSE;

   TraceResult tr;
   UTIL_TraceMove(waypoints[index].origin, waypoints[index].origin - Vector(0, 0, 50), ignore_monsters, NULL, &tr);

   return tr.flFraction > 0.999999f;
}


static inline int GetReachableFlags(int i1, int i2)
{
   return((waypoints[i1].flags | waypoints[i2].flags) & (W_FL_LADDER | W_FL_CROUCH));
}


static inline int GetReachableFlags(edict_t * pEntity, int i1)
{
   int flags = waypoints[i1].flags & (W_FL_LADDER | W_FL_CROUCH);

   if(FNullEnt(pEntity))
      return(flags);

   if(pEntity->v.flags & FL_DUCKING)
      flags |= W_FL_CROUCH;

   if(pEntity->v.movetype == MOVETYPE_FLY)
      flags |= W_FL_LADDER;

   return(flags);
}


static inline int GetReachableFlags(int i1, edict_t * pEntity)
{
   return(GetReachableFlags(pEntity, i1));
}


static inline int WaypointHull(int flags)
{
   return (flags & W_FL_CROUCH) ? head_hull : human_hull;
}


// Bots do not ride or move trains, so a standing one is in the way.
static qboolean WaypointIsTrainOnWay(const Vector &v_src, const Vector &v_dest, int hull)
{
   edict_t *pent = NULL;

   while (!FNullEnt(pent = UTIL_FindEntityByClassname(pent, "func_tracktrain")))
      if (pent->v.solid == SOLID_BSP && pent->v.velocity == Vector(0, 0, 0) && UTIL_IsOnWay(pent, v_src, v_dest, hull))
         return TRUE;

   return FALSE;
}


// Bot cannot get to the waypoint now.
static qboolean WaypointIsUnusable(int index)
{
   const Vector &v_origin = waypoints[index].origin;

   return WaypointIsMissingLift(index) || WaypointIsTrainOnWay(v_origin, v_origin, WaypointHull(waypoints[index].flags));
}


// free the linked list of waypoint path nodes...
static void WaypointFree(void)
{
   // no linked list anymore
   for(int i=0; i < MAX_WAYPOINTS; i++)
   {
      memset(&paths[i], 0, sizeof(paths[i]));
   }
}


// initialize the waypoint structures...
void WaypointInit(void)
{
   int i;

   // have any waypoint path nodes been allocated yet?
   if (g_waypoint_paths)
      WaypointFree();  // must free previously allocated path memory

   WaypointSlowFloydsStop();

   JumpLinksReset();
   CampSpotsReset();

   shortest_path = NULL;
   from_to = NULL;
   wp_matrix_initialized = FALSE;
   wp_matrix_save_on_mapend = FALSE;

   memset(waypoints, 0, sizeof(waypoints));

   for (i=0; i < MAX_WAYPOINTS; i++)
   {
      wp_display_time[i] = 0.0;
      memset(&paths[i], 0, sizeof(paths[i]));  // no paths allocated yet
   }

   f_path_time = 0.0;  // reset waypoint path display time

   num_waypoints = 0;

   for(i = 0; i < 32; i++)
   {
      players[i].last_waypoint = -1;
      players[i].f_ladder_check_time = -1.0;
   }

   memset(&spawnpoints, 0, sizeof(spawnpoints));
   num_spawnpoints = 0;

   memset(block_list, 0, sizeof(block_list));
   block_list_endlist = 0;

   g_lifts_added = 0;
   g_water_routes_checked = FALSE;
   g_ladders_checked = FALSE;
   g_teleports_checked = FALSE;
   g_waypoint_repaired = FALSE;
   WaypointFreeBackup();
}


// Returns TRUE when path was not there already.
static qboolean WaypointAddPath(short int add_index, short int path_index)
{
   int i, free_index = -1;

   if((waypoints[add_index].flags | waypoints[path_index].flags) & W_FL_DELETED)
   {
      UTIL_ConsolePrintf("%s", "Tried to add path to deleted waypoint!");
      return FALSE;
   }

   PATH &p = paths[add_index];

   for(i = 0; i < p.last_idx_used; i++)
   {
      if(p.index[i] == path_index)
         return FALSE;

      if(p.index[i] == -1 && free_index == -1)
         free_index = i;
   }

   if(free_index != -1)
   {
      p.index[free_index] = path_index;
      return TRUE;
   }

   if(i >= MAX_PATH_INDEX)
      return FALSE;

   p.index[p.last_idx_used++] = path_index;
   return TRUE;
}


static void WaypointDeletePath(short int path_index, short int del_index)
{
   int i;
   PATH &p = paths[path_index];

   for(i = 0; i < p.last_idx_used; i++)
   {
      if(p.index[i] == del_index)
         p.index[i] = -1;
   }
}


static void WaypointDeletePath(short int del_index)
{
   int i;

   // search all paths for this index...
   for (i=0; i < num_waypoints; i++)
      WaypointDeletePath(i, del_index);
}


// find a path from the current waypoint. (pPath MUST be NULL on the
// initial call. subsequent calls will return other paths if they exist.)
int WaypointFindPath(int &path_index, int waypoint_index)
{
   if (waypoint_index < 0 || waypoint_index >= MAX_WAYPOINTS)
      return -1;

   PATH &p = paths[waypoint_index];

   if (path_index < -1)
      path_index = -1;

   while(++path_index < p.last_idx_used && path_index < MAX_PATH_INDEX)
      if(p.index[path_index] != -1)
         return(p.index[path_index]);

   return -1;
}


// Calculate all the paths to this waypoint. Returns TRUE when paths were added.
static qboolean WaypointMakePathsWith(int index)
{
   qboolean added = FALSE;

   if(!g_path_waypoint_enable)
      return FALSE;

   for (int i=0; i < num_waypoints; i++)
   {
      if (i == index)
         continue;  // skip the waypoint that was just added

      if (waypoints[i].flags & (W_FL_DELETED | W_FL_AIMING))
         continue;  // skip any aiming waypoints

      // don't allow paths TO lift-end, or by walking FROM teleport
      if(!(waypoints[i].flags & W_FL_LIFT_END) && !(waypoints[index].flags & W_FL_TELEPORT))
      {
         // check if the waypoint is reachable from the new one (one-way)
         if ( WaypointReachable(waypoints[index].origin, waypoints[i].origin, GetReachableFlags(index, i)))
         {
            added |= WaypointAddPath(index, i);
         }
      }

      // don't allow paths TO lift-end, or by walking FROM teleport
      if(!(waypoints[index].flags & W_FL_LIFT_END) && !(waypoints[i].flags & W_FL_TELEPORT))
      {
         // check if the new one is reachable from the waypoint (other way)
         if ( WaypointReachable(waypoints[i].origin, waypoints[index].origin, GetReachableFlags(i, index)))
         {
            added |= WaypointAddPath(i, index);
         }
      }
   }

   return added;
}


// Find a free (deleted) waypoint slot, or use end of array. Returns -1 if full.
static int WaypointFindFreeSlot(int exclude_index = -1)
{
   int index = 0;

   while (index < num_waypoints)
   {
      if ((waypoints[index].flags & W_FL_DELETED) && index != exclude_index)
         break;

      index++;
   }

   if (index >= MAX_WAYPOINTS)
      return -1;

   return index;
}


// Trace item to ground, check standing room, set CROUCH flag if needed.
// Returns FALSE if stuck in world.
static qboolean CollectMapSpawnItemsCheckGround(edict_t *pSpawn, const Vector &EntOrigin, Vector &SpawnOrigin, int &flags)
{
   TraceResult tr;
   UTIL_TraceHull( EntOrigin + Vector(0, 0, 36 / 2), EntOrigin - Vector( 0, 0, 10240 ),
      ignore_monsters, head_hull, pSpawn->v.pContainingEntity, &tr );

   //stuck in world?
   if(tr.fStartSolid || tr.fAllSolid)
   {
      //UTIL_ConsolePrintf("stuck in world\n");
      return FALSE;
   }

   SpawnOrigin = tr.vecEndPos - Vector(0, 0, 36 / 2) + Vector(0, 0, 72 / 2);

   // Check if there is enough space to stand
   TraceResult tr2;
   UTIL_TraceHull( SpawnOrigin, SpawnOrigin + Vector(0, 0, 1),
      ignore_monsters, human_hull, pSpawn->v.pContainingEntity, &tr2 );

   if(tr2.fStartSolid || tr2.flFraction < 1.0f)
   {
      // Not enough space, make this duck waypoint
      SpawnOrigin = tr.vecEndPos;
      flags |= W_FL_CROUCH;

      //UTIL_ConsolePrintf("adding crouch waypoint\n");
   }

   return TRUE;
}


// Search existing spawnpoints within 50 units matching crouch status.
// Returns index or -1.
static int CollectMapSpawnItemsFindDuplicate(const Vector &SpawnOrigin, int flags)
{
   for(int i = 0; i < num_spawnpoints; i++)
   {
      if((flags & W_FL_CROUCH) != (spawnpoints[i].flags & W_FL_CROUCH))
         continue;

      if((spawnpoints[i].origin - SpawnOrigin).Length() < 50.0)
         return i;
   }

   return -1;
}


// Called when map-objects spawn
void CollectMapSpawnItems(edict_t *pSpawn)
{
   const char *classname = (const char *)STRING(pSpawn->v.classname);
   int flags = 0;
   Vector SpawnOrigin;
   int itemflag = 0;
   static Vector CheckOffset;
   static BOOL offset_set = FALSE;
   static const Vector offsets[8] = { Vector(60, 0, 0), Vector(0, 60, 0), Vector(-60, 0, 0), Vector(0, -60, 0), Vector(42, 42, 0), Vector(42, -42, 0), Vector(-42, 42, 0), Vector(-42, -42, 0) };

   if(num_spawnpoints >= MAX_WAYPOINTS / 2)
      return;

   Vector EntOrigin = pSpawn->v.origin;

   if (strncmp("item_health", classname, 11) == 0)
      flags |= W_FL_HEALTH;
   else if (strncmp("item_battery", classname, 12) == 0)
      flags |= W_FL_ARMOR;
   else if ((itemflag = GetAmmoItemFlag(classname)) != 0)
      flags |= W_FL_AMMO;
   else if ((itemflag = GetWeaponItemFlag(classname)) != 0 && (pSpawn->v.owner == NULL))
      flags |= W_FL_WEAPON;
   else if (strcmp("item_longjump", classname) == 0)
      flags |= W_FL_LONGJUMP;
   else
   {
      // check for func_recharge and func_healthcharger
      if(strncmp("func_recharge", classname, 13) == 0 || strncmp("func_healthcharger", classname, 18) == 0)
      {
         flags |= (classname[5] == 'r') ? W_FL_ARMOR : W_FL_HEALTH;

         if(offset_set)
         {
            // check if there is room around charger
            EntOrigin = VecBModelOrigin(pSpawn) + CheckOffset;
         }
         else
         {
            // check if there is room around charger
            for(int i = 0; i < 8; i++)
            {
               CheckOffset = offsets[i];
               offset_set = TRUE;
               CollectMapSpawnItems(pSpawn);
               offset_set = FALSE;
            }

            return;
         }
      }
      else
         return;
   }

   if(!CollectMapSpawnItemsCheckGround(pSpawn, EntOrigin, SpawnOrigin, flags))
      return;

   int dup = CollectMapSpawnItemsFindDuplicate(SpawnOrigin, flags);
   if(dup >= 0)
   {
      spawnpoints[dup].flags |= flags;
      spawnpoints[dup].itemflags |= itemflag;

      return;
   }

   // Add new
   spawnpoints[num_spawnpoints].origin = SpawnOrigin;
   spawnpoints[num_spawnpoints].flags = flags | W_FL_SPAWNADD;
   spawnpoints[num_spawnpoints].itemflags = itemflag;
   num_spawnpoints++;
}


//
// Swim search: connects water waypoints that have no route to land by flooding
// the water with crouching hull until a well connected waypoint is found.
//
#define SWIM_GRID         16.0f
#define SWIM_MAX_NODES    32768
#define SWIM_MAX_TOTAL    (SWIM_MAX_NODES * 2)  // no more searches after this, server is stopped during them
#define SWIM_HASH_SIZE    (SWIM_MAX_NODES * 2)
#define SWIM_TARGET_RANGE 128.0f
#define SWIM_MAX_ROUTE    64
#define SWIM_BANK_HEIGHT  32.0f  // highest ledge above surface that can be climbed from water
#define SWIM_SPACING      (REACHABLE_RANGE * 0.75f)

typedef struct
{
   short x, y, z;
   int parent;
} swim_node_t;

typedef struct
{
   swim_node_t *nodes;
   int *hash;           // node index + 1, 0 = empty
   int num_nodes;
   Vector v_origin;     // position of node 0
} swim_search_t;

typedef struct
{
   Vector origin[SWIM_MAX_ROUTE];
   int count;
   int target;          // existing waypoint at the end of route
   qboolean has_bank;   // last origin is on land next to water
} swim_route_t;

enum { ROUTE_UNKNOWN = 0, ROUTE_GOOD, ROUTE_TRAPPED };

static unsigned char wpt_route_state[MAX_WAYPOINTS];
static qboolean wpt_is_dry[MAX_WAYPOINTS];
static int wpt_min_dry_count;


static qboolean WaypointIsNavigable(int index)
{
   return !(waypoints[index].flags & (W_FL_DELETED | W_FL_AIMING));
}


// Follow paths from waypoint and mark visited. Returns number of dry waypoints found.
static int WaypointVisitRoutes(int index, qboolean *visited)
{
   static short int queue[MAX_WAYPOINTS];
   int head = 0, tail = 0, dry = 0;

   memset(visited, 0, sizeof(qboolean) * MAX_WAYPOINTS);
   visited[index] = TRUE;
   queue[tail++] = index;

   while (head < tail)
   {
      int current = queue[head++];
      int path_index = -1;
      int next;

      dry += wpt_is_dry[current] ? 1 : 0;

      while ((next = WaypointFindPath(path_index, current)) != -1)
      {
         if (next >= num_waypoints || visited[next] || !WaypointIsNavigable(next))
            continue;

         visited[next] = TRUE;
         queue[tail++] = next;
      }
   }

   return dry;
}


// Dry land on small disconnected ledge does not count as way out, so require
// routes to reasonable part of the map.
static qboolean WaypointHasRouteToLand(int index)
{
   static qboolean visited[MAX_WAYPOINTS];

   if (wpt_route_state[index] == ROUTE_UNKNOWN)
   {
      qboolean good = WaypointVisitRoutes(index, visited) >= wpt_min_dry_count;

      wpt_route_state[index] = good ? ROUTE_GOOD : ROUTE_TRAPPED;
   }

   return wpt_route_state[index] == ROUTE_GOOD;
}


static Vector SwimNodeOrigin(const swim_search_t &swim, int node)
{
   const swim_node_t &n = swim.nodes[node];

   return swim.v_origin + Vector(n.x * SWIM_GRID, n.y * SWIM_GRID, n.z * SWIM_GRID);
}


// Returns FALSE if position is already known or search is full.
static qboolean SwimAddNode(swim_search_t &swim, int x, int y, int z, int parent)
{
   unsigned int slot = ((unsigned int)x * 73856093u ^ (unsigned int)y * 19349663u ^ (unsigned int)z * 83492791u) % SWIM_HASH_SIZE;

   while (swim.hash[slot] != 0)
   {
      const swim_node_t &n = swim.nodes[swim.hash[slot] - 1];

      if (n.x == x && n.y == y && n.z == z)
         return FALSE;

      slot = (slot + 1) % SWIM_HASH_SIZE;
   }

   if (swim.num_nodes >= SWIM_MAX_NODES)
      return FALSE;

   swim_node_t &n = swim.nodes[swim.num_nodes++];
   n.x = x;
   n.y = y;
   n.z = z;
   n.parent = parent;
   swim.hash[slot] = swim.num_nodes;

   return TRUE;
}


static qboolean SwimHullClear(const Vector &v_src, const Vector &v_dest, int hull)
{
   TraceResult tr;

   UTIL_TraceHull(v_src, v_dest, ignore_monsters, hull, NULL, &tr);

   return !tr.fAllSolid && !tr.fStartSolid && tr.flFraction > 0.999999f;
}


static int SwimFindTarget(const Vector &v_src, int src_flags, float range)
{
   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i) || (waypoints[i].flags & W_FL_LIFT_END))
         continue;

      if ((waypoints[i].origin - v_src).Length() >= range || !WaypointHasRouteToLand(i))
         continue;

      if (WaypointReachable(v_src, waypoints[i].origin, src_flags | (waypoints[i].flags & W_FL_LADDER)))
         return i;
   }

   return -1;
}


// Look for ledge that can be climbed from water surface at v_src.
static int SwimFindBank(const Vector &v_src, Vector &v_bank)
{
   static const float dirs[8][2] = { {1,0}, {-1,0}, {0,1}, {0,-1}, {0.7f,0.7f}, {-0.7f,0.7f}, {0.7f,-0.7f}, {-0.7f,-0.7f} };
   const float half_height = 18.0f;
   Vector v_above = v_src + Vector(0, 0, SWIM_GRID + SWIM_BANK_HEIGHT + half_height);

   if (!SwimHullClear(v_src, v_above, head_hull))
      return -1;

   for (int i = 0; i < 8; i++)
   {
      TraceResult tr;
      Vector v_side = v_above + Vector(dirs[i][0], dirs[i][1], 0) * 48.0f;

      if (!SwimHullClear(v_above, v_side, head_hull))
         continue;

      UTIL_TraceHull(v_side, v_side - Vector(0, 0, SWIM_BANK_HEIGHT + half_height * 2), ignore_monsters, head_hull, NULL, &tr);

      if (tr.fAllSolid || tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal.z < 0.7f)
         continue;

      Vector v_feet = tr.vecEndPos - Vector(0, 0, half_height - 1);
      if (POINT_CONTENTS(v_feet) != CONTENTS_EMPTY)
         continue;

      // waypoints are at origin of standing player when there is room to stand
      v_bank = tr.vecEndPos;
      if (SwimHullClear(v_bank, v_bank + Vector(0, 0, half_height * 2 + 1), head_hull))
         v_bank.z += half_height;

      int target = SwimFindTarget(v_bank, 0, REACHABLE_RANGE);
      if (target != -1)
         return target;
   }

   return -1;
}


// Reduce chain of search nodes to as few waypoints as possible.
static qboolean SwimBuildRoute(const swim_search_t &swim, int last_node, swim_route_t &route)
{
   int *chain = (int *)malloc(sizeof(int) * swim.num_nodes);
   int length = 0;
   Vector v_bank = route.origin[0];
   qboolean ok = TRUE;

   if (!chain)
      return FALSE;

   for (int node = last_node; node != -1; node = swim.nodes[node].parent)
      chain[length++] = node;

   route.count = 0;

   // chain is from the last node to the first
   int current = length - 1;
   while (current > 0)
   {
      Vector v_src = SwimNodeOrigin(swim, chain[current]);
      int next = current - 1;

      for (int i = current - 2; i >= 0; i--)
      {
         Vector v_dest = SwimNodeOrigin(swim, chain[i]);

         if ((v_dest - v_src).Length() > SWIM_SPACING)
            break;

         if (SwimHullClear(v_src, v_dest, head_hull))
            next = i;
      }

      if (route.count >= SWIM_MAX_ROUTE - 1)
      {
         ok = FALSE;
         break;
      }

      route.origin[route.count++] = SwimNodeOrigin(swim, chain[next]);
      current = next;
   }

   if (route.has_bank)
      route.origin[route.count++] = v_bank;

   free(chain);
   return ok;
}


static qboolean SwimSearchRoute(swim_search_t &swim, int index, swim_route_t &route)
{
   static const int dirs[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };

   memset(swim.hash, 0, sizeof(int) * SWIM_HASH_SIZE);
   swim.num_nodes = 0;
   swim.v_origin = waypoints[index].origin;
   SwimAddNode(swim, 0, 0, 0, -1);

   for (int node = 0; node < swim.num_nodes; node++)
   {
      const swim_node_t current = swim.nodes[node];
      Vector v_src = SwimNodeOrigin(swim, node);

      route.has_bank = FALSE;
      route.target = SwimFindTarget(v_src, 0, SWIM_TARGET_RANGE);

      if (route.target == -1 && POINT_CONTENTS(v_src + Vector(0, 0, SWIM_GRID)) == CONTENTS_EMPTY)
      {
         route.target = SwimFindBank(v_src, route.origin[0]);
         route.has_bank = (route.target != -1);
      }

      if (route.target != -1)
         return SwimBuildRoute(swim, node, route);

      for (int i = 0; i < 6; i++)
      {
         Vector v_dest = v_src + Vector(dirs[i][0], dirs[i][1], dirs[i][2]) * SWIM_GRID;

         if (POINT_CONTENTS(v_dest) == CONTENTS_WATER && SwimHullClear(v_src, v_dest, head_hull))
            SwimAddNode(swim, current.x + dirs[i][0], current.y + dirs[i][1], current.z + dirs[i][2], node);
      }
   }

   return FALSE;
}


static int WaypointCountFreeSlots(void)
{
   int count = MAX_WAYPOINTS - num_waypoints;

   for (int i = 0; i < num_waypoints; i++)
      if (waypoints[i].flags & W_FL_DELETED)
         count++;

   return count;
}


// Caller has checked that there is room for whole route.
static int WaypointAddSwimRoute(int index, const swim_route_t &route)
{
   int previous = index;
   int added = 0;

   for (int i = 0; i < route.count; i++)
   {
      int current = WaypointFindFreeSlot();

      memset(&waypoints[current], 0, sizeof(waypoints[current]));
      waypoints[current].origin = route.origin[i];
      wp_display_time[current] = 0.0;
      paths[current].last_idx_used = 0;

      if (!SwimHullClear(route.origin[i], route.origin[i] + Vector(0, 0, 1), human_hull))
         waypoints[current].flags = W_FL_CROUCH;

      if (current == num_waypoints)
         num_waypoints++;

      wpt_is_dry[current] = POINT_CONTENTS(waypoints[current].origin) != CONTENTS_WATER;

      WaypointMakePathsWith(current);
      WaypointAddPath(previous, current);

      previous = current;
      added++;
   }

   WaypointAddPath(previous, route.target);

   return added;
}


#define LADDER_SPACING 64.0f
#define LADDER_REACH   80.0f

typedef struct
{
   edict_t *pEdict;
   Vector v_out;     // horizontal direction from ladder towards climber
   Vector v_normal;
   Vector v_hit;     // point on ladder surface
} ladder_side_t;


static qboolean WaypointTouchesLadder(const Vector &v_origin, float half_height, const edict_t *pLadder)
{
   return v_origin.x + 17.0f >= pLadder->v.absmin.x && v_origin.x - 17.0f <= pLadder->v.absmax.x &&
          v_origin.y + 17.0f >= pLadder->v.absmin.y && v_origin.y - 17.0f <= pLadder->v.absmax.y &&
          v_origin.z + half_height >= pLadder->v.absmin.z && v_origin.z - half_height <= pLadder->v.absmax.z;
}


// Origin of player who is climbing at given height.
static Vector LadderClimbOrigin(const ladder_side_t &side, float z)
{
   const Vector &n = side.v_normal;
   float slope = DotProduct(n, side.v_out);
   float out = (16.0f * (fabs(n.x) + fabs(n.y)) + 36.0f * fabs(n.z) - (z - side.v_hit.z) * n.z) / slope;
   Vector v_origin = side.v_hit + side.v_out * out;

   v_origin.z = z;
   return v_origin;
}


// Climbable side is the widest one that has room for player.
static qboolean LadderFindSide(edict_t *pLadder, ladder_side_t &best)
{
   static const float dirs[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
   const Vector v_center = VecBModelOrigin(pLadder);
   const Vector v_size = pLadder->v.absmax - pLadder->v.absmin;
   float best_score = 0.0f;

   for (int i = 0; i < 4; i++)
   {
      ladder_side_t side;
      TraceResult tr;

      side.pEdict = pLadder;
      side.v_out = Vector(dirs[i][0], dirs[i][1], 0);

      g_engfuncs.pfnTraceModel(v_center + side.v_out * (v_size.x + v_size.y + 16.0f), v_center, point_hull, pLadder, &tr);
      if (tr.flFraction >= 1.0f || tr.fStartSolid || DotProduct(tr.vecPlaneNormal, side.v_out) < 0.3f)
         continue;

      side.v_normal = tr.vecPlaneNormal;
      side.v_hit = tr.vecEndPos;

      int room = 0;
      for (int j = 1; j <= 7; j++)
      {
         Vector v_origin = LadderClimbOrigin(side, pLadder->v.absmin.z + v_size.z * j / 8.0f);

         if (SwimHullClear(v_origin, v_origin + Vector(0, 0, 1), human_hull))
            room++;
      }

      float score = (dirs[i][0] != 0.0f ? v_size.y : v_size.x) * room;
      if (room >= 4 && score > best_score)
      {
         best_score = score;
         best = side;
      }
   }

   return best_score > 0.0f;
}


// Look for floor beside the ladder, at most one waypoint spacing below climber.
static qboolean LadderFindLanding(const ladder_side_t &side, const Vector &v_climber, Vector &v_landing)
{
   const Vector v_side(-side.v_out.y, side.v_out.x, 0);
   const Vector dirs[4] = { -side.v_out, v_side, -v_side, side.v_out };

   for (int i = 0; i < 4; i++)
   {
      for (float distance = 40.0f; distance <= 72.0f; distance += 32.0f)
      {
         TraceResult tr;
         Vector v_dest = v_climber + dirs[i] * distance;

         if (!SwimHullClear(v_climber, v_dest, human_hull))
            break;

         UTIL_TraceHull(v_dest, v_dest - Vector(0, 0, LADDER_SPACING), ignore_monsters, human_hull, NULL, &tr);

         if (!tr.fAllSolid && !tr.fStartSolid && tr.flFraction < 1.0f && tr.vecPlaneNormal.z >= 0.7f)
         {
            v_landing = tr.vecEndPos;
            return TRUE;
         }
      }
   }

   return FALSE;
}


static int WaypointAddAt(const Vector &v_origin, int flags, int previous)
{
   int index = WaypointFindFreeSlot();
   if (index < 0)
      return -1;

   memset(&waypoints[index], 0, sizeof(waypoints[index]));
   waypoints[index].origin = v_origin;
   waypoints[index].flags = flags;
   wp_display_time[index] = 0.0;
   paths[index].last_idx_used = 0;

   if (index == num_waypoints)
      num_waypoints++;

   WaypointMakePathsWith(index);

   if (previous != -1)
   {
      WaypointAddPath(previous, index);
      WaypointAddPath(index, previous);
   }

   return index;
}


static int WaypointFindLadder(const Vector &v_origin, float range)
{
   int index = -1;

   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i) || !(waypoints[i].flags & W_FL_LADDER) || (waypoints[i].flags & W_FL_TELEPORT))
         continue;

      float distance = (waypoints[i].origin - v_origin).Length();

      if (distance < range)
      {
         range = distance;
         index = i;
      }
   }

   return index;
}


// Is some waypoint on this part of ladder already connected with floor at given height?
static qboolean WaypointLadderIsLinked(const Vector &v_ladder, const Vector &v_floor)
{
   const Vector2D v_side = (v_floor - v_ladder).Make2D();

   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i) || !(waypoints[i].flags & W_FL_LADDER) ||
          (waypoints[i].origin - v_ladder).Length() > LADDER_REACH)
         continue;

      for (int j = 0; j < paths[i].last_idx_used; j++)
      {
         int floor = paths[i].index[j];

         if (floor == -1 || !WaypointIsNavigable(floor) || (waypoints[floor].flags & W_FL_LADDER) ||
             fabs(waypoints[floor].origin.z - v_floor.z) > 40.0f)
            continue;

         // floor on the opposite side of the ladder can be a different place
         Vector2D v_other_side = (waypoints[floor].origin - v_ladder).Make2D();
         if (DotProduct(v_side, v_other_side) < -0.5f * v_side.Length() * v_other_side.Length() &&
             !WaypointReachable(v_floor, waypoints[floor].origin, waypoints[floor].flags & W_FL_CROUCH))
            continue;

         for (int k = 0; k < paths[floor].last_idx_used; k++)
            if (paths[floor].index[k] == i)
               return TRUE;
      }
   }

   return FALSE;
}


// Edge of the floor blocks normal reachability checks between ladder and floor next to it,
// so these paths need to be added separately. Returns TRUE if link was missing.
static qboolean WaypointLinkLadder(const Vector &v_ladder, const Vector &v_floor, int floor_flags)
{
   int floor = -1;
   float floor_distance = LADDER_SPACING;

   if (WaypointLadderIsLinked(v_ladder, v_floor))
      return FALSE;

   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i) || (waypoints[i].flags & (W_FL_LADDER | W_FL_LIFT_START | W_FL_LIFT_END | W_FL_TELEPORT)))
         continue;

      float distance = (waypoints[i].origin - v_floor).Length();

      if (distance < floor_distance && WaypointReachable(v_floor, waypoints[i].origin, floor_flags | (waypoints[i].flags & W_FL_CROUCH)))
      {
         floor_distance = distance;
         floor = i;
      }
   }

   int ladder = WaypointFindLadder(v_ladder, LADDER_REACH);

   if (ladder == -1)
      ladder = WaypointAddAt(v_ladder, W_FL_LADDER, -1);
   if (floor == -1)
      floor = WaypointAddAt(v_floor, floor_flags, -1);
   if (ladder == -1 || floor == -1)
      return FALSE;

   WaypointAddPath(ladder, floor);
   WaypointAddPath(floor, ladder);
   return TRUE;
}


static int WaypointAddLadder(const ladder_side_t &side)
{
   const edict_t *pLadder = side.pEdict;
   TraceResult tr;
   int added = 0;
   int previous = -1;

   // step on the floor when there is one below the ladder
   float bottom = pLadder->v.absmin.z + 38.0f;
   Vector v_bottom = LadderClimbOrigin(side, bottom);

   UTIL_TraceHull(v_bottom, v_bottom - Vector(0, 0, 72), ignore_monsters, human_hull, NULL, &tr);
   if (!tr.fAllSolid && !tr.fStartSolid && tr.flFraction < 1.0f)
      bottom = tr.vecEndPos.z;

   const float top = pLadder->v.absmax.z + 37.0f;
   const int steps = MAX((int)ceil((top - bottom) / LADDER_SPACING), 1);

   for (int i = 0; i <= steps; i++)
   {
      Vector v_origin = LadderClimbOrigin(side, bottom + (top - bottom) * i / steps);

      if (!SwimHullClear(v_origin, v_origin + Vector(0, 0, 0.5f), human_hull))
         continue;

      int index = WaypointAddAt(v_origin, W_FL_LADDER, previous);
      if (index == -1)
         break;

      previous = index;
      added++;
   }

   return added;
}


static int WaypointAddLandings(const ladder_side_t &side)
{
   const edict_t *pLadder = side.pEdict;
   float last_height = 99999.0f;
   int linked = 0;

   for (float z = pLadder->v.absmax.z + 37.0f; z > pLadder->v.absmin.z + 36.0f + LADDER_SPACING; z -= 16.0f)
   {
      Vector v_landing;
      Vector v_climber = LadderClimbOrigin(side, z);

      if (!SwimHullClear(v_climber, v_climber + Vector(0, 0, 0.5f), human_hull) || !LadderFindLanding(side, v_climber, v_landing))
         continue;

      // same floor was already found from above, floor below the ladder is not a landing
      if (last_height - v_landing.z < 16.0f || v_landing.z < pLadder->v.absmin.z + 36.0f + 18.0f)
         continue;

      last_height = v_landing.z;
      linked += WaypointLinkLadder(LadderClimbOrigin(side, v_landing.z), v_landing, 0);
   }

   return linked;
}


// Waypoint files can have ladders without waypoints or without connection to the floors beside them.
static qboolean WaypointConnectLadders(void)
{
   edict_t *pLadder = NULL;
   int flagged = 0, added = 0, linked = 0;

   if (g_ladders_checked)
      return FALSE;

   g_ladders_checked = TRUE;

   if (num_waypoints == 0)
      return FALSE;

   while (!FNullEnt(pLadder = UTIL_FindEntityByClassname(pLadder, "func_ladder")))
   {
      ladder_side_t side;
      qboolean found = FALSE;

      for (int i = 0; i < num_waypoints; i++)
      {
         float half_height = (waypoints[i].flags & W_FL_CROUCH) ? 18.0f : 36.0f;

         if (!WaypointIsNavigable(i) || (waypoints[i].flags & (W_FL_TELEPORT | W_FL_LIFT_START | W_FL_LIFT_END)) ||
             !WaypointTouchesLadder(waypoints[i].origin, half_height, pLadder))
            continue;

         if (!(waypoints[i].flags & W_FL_LADDER))
         {
            // waypoint on the floor next to ladder is fine as it is
            if (!SwimHullClear(waypoints[i].origin, waypoints[i].origin - Vector(0, 0, 12), (half_height < 36.0f) ? head_hull : human_hull))
               continue;

            waypoints[i].flags |= W_FL_LADDER;
            WaypointMakePathsWith(i);
            flagged++;
         }

         found = TRUE;
      }

      if (!LadderFindSide(pLadder, side))
         continue;

      if (!found)
         added += WaypointAddLadder(side);

      linked += WaypointAddLandings(side);
   }

   if (!flagged && !added && !linked)
      return FALSE;

   UTIL_ConsolePrintf("Ladders: added %d waypoints, connected %d landings, fixed flag of %d waypoints!\n", added, linked, flagged);
   return TRUE;
}


static qboolean WaypointConnectWater(void)
{
   static qboolean visited[MAX_WAYPOINTS];
   static qboolean given_up[MAX_WAYPOINTS];
   swim_search_t swim;
   swim_route_t route;
   int num_water = 0, num_dry = 0, added = 0, connected = 0, trapped = 0, searched = 0;
   const int num_original = num_waypoints;

   if (g_water_routes_checked)
      return FALSE;

   g_water_routes_checked = TRUE;

   for (int i = 0; i < num_waypoints; i++)
   {
      wpt_is_dry[i] = FALSE;

      if (!WaypointIsNavigable(i))
         continue;

      wpt_is_dry[i] = POINT_CONTENTS(waypoints[i].origin) != CONTENTS_WATER;

      if (wpt_is_dry[i])
         num_dry++;
      else
         num_water++;
   }

   if (num_water == 0 || num_dry == 0)
      return FALSE;

   wpt_min_dry_count = (num_dry + 9) / 10;
   memset(wpt_route_state, ROUTE_UNKNOWN, sizeof(wpt_route_state));
   memset(given_up, 0, sizeof(given_up));

   swim.nodes = (swim_node_t *)malloc(sizeof(swim_node_t) * SWIM_MAX_NODES);
   swim.hash = (int *)malloc(sizeof(int) * SWIM_HASH_SIZE);

   for (int i = 0; i < num_original && swim.nodes && swim.hash; i++)
   {
      if (!WaypointIsNavigable(i) || wpt_is_dry[i] || WaypointHasRouteToLand(i))
         continue;

      trapped++;

      if (given_up[i] || searched >= SWIM_MAX_TOTAL)
         continue;

      qboolean found = SwimSearchRoute(swim, i, route);
      searched += swim.num_nodes;

      if (found)
      {
         if (WaypointCountFreeSlots() < route.count)
            break;

         added += WaypointAddSwimRoute(i, route);
         connected++;

         memset(wpt_route_state, ROUTE_UNKNOWN, sizeof(wpt_route_state));
         continue;
      }

      // waypoints reached from here are in the same closed pool
      WaypointVisitRoutes(i, visited);
      for (int j = 0; j < num_waypoints; j++)
         given_up[j] |= visited[j];
   }

   free(swim.nodes);
   free(swim.hash);

   if (trapped)
      UTIL_ConsolePrintf("Water waypoints without route to land: found %d, added %d waypoints for %d routes!\n", trapped, added, connected);

   return connected > 0;
}


// Returns TRUE when route matrix has to be calculated again.
static qboolean WaypointAddSpawnItems(void)
{
   int index;
   int i,j;
   qboolean done;
   int count = 0;
   int flags_updated = 0;
   int itemflags_updated = 0;

   if (!g_auto_waypoint || num_spawnpoints == 0)
      return FALSE;

   for(i = 0; i < num_spawnpoints; i++)
   {
      done = FALSE;

      // Check if there is waypoint near already
      for(j = 0; j < num_waypoints; j++) {
         if (!(waypoints[j].flags & (W_FL_DELETED | W_FL_AIMING)))
         {
            if((waypoints[j].origin - spawnpoints[i].origin).Length() < 50.0)
            {
               // just add flags and return
               if((waypoints[j].flags | spawnpoints[i].flags) != waypoints[j].flags)
                  flags_updated++;
               if((waypoints[j].itemflags | spawnpoints[i].itemflags) != waypoints[j].itemflags)
                  itemflags_updated++;

               waypoints[j].flags |= spawnpoints[i].flags;
               waypoints[j].itemflags |= spawnpoints[i].itemflags;
               done = TRUE;
            }
         }
      }

      if(done)
         continue;

      index = WaypointFindFreeSlot();
      if (index < 0) // out of space
         break;

      waypoints[index].flags = spawnpoints[i].flags;
      waypoints[index].itemflags = spawnpoints[i].itemflags;

      // store the origin (location) of this waypoint
      waypoints[index].origin = spawnpoints[i].origin;

      // set the time that this waypoint was originally displayed...
      wp_display_time[index] = 0.0;

      // increment total number of waypoints if adding at end of array...
      if (index == num_waypoints)
         num_waypoints++;

      count++;

      // calculate all the paths to this new waypoint
      WaypointMakePathsWith(index);
   }

   if(count || flags_updated || itemflags_updated)
   {
      UTIL_ConsolePrintf("Added total %d map-object based waypoints and updated flags for %d!\n", count, flags_updated + itemflags_updated);

      // items cannot be saved without the repairs under them, they are found again on next map start
      if (count && !g_waypoint_repaired)
         g_waypoint_updated = TRUE;
   }

   num_spawnpoints = 0;
   memset(&spawnpoints, 0, sizeof(spawnpoints));

   return count > 0;
}


// Repairs are kept in memory, automatic saving does not write them to the waypoint file.
// Returns TRUE when route matrix has to be calculated again.
static qboolean WaypointRepair(void)
{
   const qboolean check_routes = g_auto_waypoint && !(g_ladders_checked && g_water_routes_checked);

   if (!g_path_waypoint_enable || (!check_routes && g_teleports_checked))
      return FALSE;

   // config file is read later and can turn automatic saving off, items cannot be saved here
   if (g_waypoint_updated && num_waypoints > 0)
   {
      WaypointFreeBackup();

      unrepaired_waypoints = WaypointCopyAll();
      if (unrepaired_waypoints == NULL)
         return FALSE;

      num_unrepaired_waypoints = num_waypoints;
   }

   // ladders and water need to know which waypoints are in teleports
   qboolean repaired = WaypointConnectTeleports();

   if (check_routes)
   {
      qboolean routes_added = WaypointConnectLadders();
      routes_added |= WaypointConnectWater();

      // new paths can cross teleports, or be the way forward from them
      if (routes_added)
      {
         WaypointConnectTeleports();
         repaired = TRUE;
      }
   }

   int num_teleport_waypoints = 0;
   for (int i = 0; i < num_waypoints; i++)
      if (WaypointIsNavigable(i) && (waypoints[i].flags & W_FL_TELEPORT))
         num_teleport_waypoints++;

   if (num_teleport_waypoints)
      UTIL_ConsolePrintf("Waypoints have routes through %d teleports.\n", num_teleport_waypoints);

   g_waypoint_repaired |= repaired;

   if (!g_waypoint_repaired)
      WaypointFreeBackup();
   else if (unrepaired_waypoints != NULL)
      g_waypoint_updated = FALSE;

   return repaired;
}


void WaypointAddSpawnObjects(void)
{
   qboolean changed = WaypointAddSpawnItems() || g_lifts_added > 0;

   g_lifts_added = 0;

   changed |= WaypointRepair();

   if (!changed)
      return;

   WaypointSlowFloydsStop();

   shortest_path = NULL;
   from_to = NULL;
   wp_matrix_initialized = FALSE;

   WaypointRouteInit(TRUE);
}


// Save changes at the end of the map.
void WaypointAutoSave(void)
{
   if (!g_waypoint_updated && unrepaired_waypoints != NULL)
   {
      num_waypoints = num_unrepaired_waypoints;
      for (int i = 0; i < num_waypoints; i++)
      {
         waypoints[i] = unrepaired_waypoints[i].waypoint;
         paths[i] = unrepaired_waypoints[i].path;
      }

      WaypointFreeBackup();
      g_waypoint_repaired = FALSE;
      g_waypoint_updated = TRUE;
   }

   if (g_waypoint_updated)
      WaypointSave();
}


static qboolean WaypointHasPath(int from, int to)
{
   int path_index = -1;

   for (int i = WaypointFindPath(path_index, from); i != -1; i = WaypointFindPath(path_index, from))
      if (to == -1 ? !(waypoints[i].flags & (W_FL_LIFT_START | W_FL_LIFT_END)) : i == to)
         return TRUE;

   return FALSE;
}


// Is there a way from the lift start to its surroundings and back?
static qboolean WaypointIsLiftStartConnected(int index_start)
{
   if (!WaypointHasPath(index_start, -1))
      return FALSE;

   for (int i = 0; i < num_waypoints; i++)
      if (i != index_start && !(waypoints[i].flags & (W_FL_DELETED | W_FL_LIFT_START | W_FL_LIFT_END)) && WaypointHasPath(i, index_start))
         return TRUE;

   return FALSE;
}


// Player at the place touches this teleport, and none that goes to some other place.
static qboolean TeleportIsPlaceUsable(const teleport_t &teleport, const Vector &v_place, int hull)
{
   if (!TeleportTouches(teleport, v_place, hull))
      return FALSE;

   const teleport_t *pOther;
   for (int i = 0; (pOther = TeleportGet(i)) != NULL; i++)
      if (pOther->v_dest != teleport.v_dest && TeleportTouches(*pOther, v_place, hull))
         return FALSE;

   return TRUE;
}


static qboolean WaypointIsTeleport(int index)
{
   return WaypointIsNavigable(index) && (waypoints[index].flags & W_FL_TELEPORT);
}


static qboolean WaypointIsInTeleport(int index, const teleport_t &teleport)
{
   return WaypointIsTeleport(index) && TeleportIsPlaceUsable(teleport, waypoints[index].origin, WaypointHull(waypoints[index].flags));
}


static int WaypointFindTeleport(const teleport_t &teleport)
{
   for (int i = 0; i < num_waypoints; i++)
      if (WaypointIsInTeleport(i, teleport))
         return i;

   return -1;
}


// Find place where player coming from the waypoint gets into the teleport.
static qboolean TeleportFindPlace(const teleport_t &teleport, int from, Vector &v_place)
{
   // middle of the player: well inside, in the center, at the surface, or in front of teleport that is on a wall
   static const float outside[4] = { -16.0f, -99999.0f, 0.0f, 15.0f };
   const entvars_t &v = teleport.pEdict->v;
   const Vector v_center = (v.absmin + v.absmax) * 0.5f;
   const Vector v_half = (v.absmax - v.absmin) * 0.5f;
   const float heights[3] = { v.absmin.z + 38.0f, v_center.z, v.absmax.z + 34.0f };

   for (int i = 0; i < 4; i++)
   {
      float half_x = fmaxf(0.0f, v_half.x + outside[i]);
      float half_y = fmaxf(0.0f, v_half.y + outside[i]);

      for (int j = 0; j < 3; j++)
      {
         TraceResult tr;
         Vector v_try(fmaxf(v_center.x - half_x, fminf(v_center.x + half_x, waypoints[from].origin.x)),
                      fmaxf(v_center.y - half_y, fminf(v_center.y + half_y, waypoints[from].origin.y)), heights[j]);

         UTIL_TraceHull(v_try, v_try - Vector(0, 0, 200), ignore_monsters, human_hull, NULL, &tr);
         if (tr.fStartSolid || tr.fAllSolid)
            continue;

         // on the floor, or in the air or water above it
         for (int k = 0; k < 2; k++)
         {
            v_place = (k == 0) ? Vector(tr.vecEndPos) : v_try;

            if (TeleportIsPlaceUsable(teleport, v_place, human_hull) &&
                WaypointReachable(waypoints[from].origin, v_place, waypoints[from].flags & (W_FL_LADDER | W_FL_CROUCH)))
               return TRUE;
         }
      }
   }

   return FALSE;
}


// Add waypoint to teleport if there is a way to it from some other waypoint.
static int WaypointAddTeleport(const teleport_t &teleport)
{
   static qboolean tried[MAX_WAYPOINTS];
   const Vector v_center = (teleport.pEdict->v.absmin + teleport.pEdict->v.absmax) * 0.5f;
   const float range = REACHABLE_RANGE + (teleport.pEdict->v.absmax - teleport.pEdict->v.absmin).Length() * 0.5f;

   memset(tried, 0, sizeof(tried));

   while (1)
   {
      int nearest = -1;
      float min_distance = range;

      for (int i = 0; i < num_waypoints; i++)
      {
         if (tried[i] || !WaypointIsNavigable(i) || (waypoints[i].flags & (W_FL_TELEPORT | W_FL_LIFT_END)))
            continue;

         float distance = (waypoints[i].origin - v_center).Length();

         if (distance < min_distance)
         {
            nearest = i;
            min_distance = distance;
         }
      }

      if (nearest == -1)
         return -1;

      tried[nearest] = TRUE;

      Vector v_place;
      if (TeleportFindPlace(teleport, nearest, v_place))
         return WaypointAddAt(v_place, W_FL_TELEPORT, -1);
   }
}


// Find or add waypoint at the place where player gets to.
static int WaypointFindTeleportArrival(const teleport_t &teleport, qboolean *is_new)
{
   TraceResult tr;
   Vector v_land = teleport.v_dest;

   if (POINT_CONTENTS(teleport.v_dest) != CONTENTS_WATER)
   {
      UTIL_TraceHull(teleport.v_dest, teleport.v_dest - Vector(0, 0, 4096), ignore_monsters, human_hull, NULL, &tr);
      if (!tr.fStartSolid && !tr.fAllSolid)
         v_land = tr.vecEndPos;
   }

   // to another teleport?
   const teleport_t *pOther, *pHighest = NULL;
   for (int i = 0; (pOther = TeleportGet(i)) != NULL; i++)
      if (TeleportIsOnWay(*pOther, teleport.v_dest, v_land, human_hull) &&
          (pHighest == NULL || pOther->pEdict->v.absmax.z > pHighest->pEdict->v.absmax.z))
         pHighest = pOther;

   if (pHighest != NULL)
      return WaypointFindTeleport(*pHighest);

   int nearest = -1;
   float min_distance = 50.0f;

   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i) || (waypoints[i].flags & (W_FL_TELEPORT | W_FL_LIFT_END)))
         continue;

      float distance = (waypoints[i].origin - v_land).Length();
      if (distance >= min_distance)
         continue;

      UTIL_TraceMove(v_land, waypoints[i].origin, ignore_monsters, NULL, &tr);
      if (tr.flFraction < 1.0f)
         continue;

      nearest = i;
      min_distance = distance;
   }

   if (nearest != -1)
      return nearest;

   int index = WaypointAddAt(v_land, 0, -1);
   if (index != -1)
      is_new[index] = TRUE;

   return index;
}


// Flag waypoints that are in teleports, and remove their paths. Teleports can be different from
// what they were when waypoints were saved.
static void WaypointMarkTeleports(void)
{
   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i))
         continue;

      const teleport_t *pTeleport;
      qboolean touches = FALSE;

      for (int j = 0; !touches && (pTeleport = TeleportGet(j)) != NULL; j++)
         touches = TeleportTouches(*pTeleport, waypoints[i].origin, WaypointHull(waypoints[i].flags));

      if (touches)
      {
         waypoints[i].flags |= W_FL_TELEPORT;
         paths[i].last_idx_used = 0;
      }
      else if (waypoints[i].flags & W_FL_TELEPORT)
      {
         waypoints[i].flags &= ~W_FL_TELEPORT;
         paths[i].last_idx_used = 0;
         WaypointMakePathsWith(i);
      }
   }
}


// Remove paths that go through teleports.
static void WaypointCutTeleportPaths(void)
{
   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i) || (waypoints[i].flags & W_FL_TELEPORT))
         continue;

      int path_index = -1;

      for (int j = WaypointFindPath(path_index, i); j != -1; j = WaypointFindPath(path_index, i))
         if (TeleportBlocksWay(waypoints[i].origin, waypoints[j].origin, WaypointHull(waypoints[i].flags | waypoints[j].flags)))
            paths[i].index[path_index] = -1;
   }
}


static void WaypointRemove(int index)
{
   WaypointDeletePath(index);

   memset(&waypoints[index], 0, sizeof(waypoints[index]));
   waypoints[index].flags = W_FL_DELETED;
   paths[index].last_idx_used = 0;
}


// Can bot get from here to reasonable part of the map?
static qboolean WaypointHasWayForward(int index)
{
   static qboolean visited[MAX_WAYPOINTS];
   int count = 0, total = 0;

   WaypointVisitRoutes(index, visited);

   for (int i = 0; i < num_waypoints; i++)
   {
      if (!WaypointIsNavigable(i) || (waypoints[i].flags & W_FL_TELEPORT))
         continue;

      total++;
      count += visited[i] ? 1 : 0;
   }

   return count >= MAX(2, (total + 9) / 10);
}


static qboolean WaypointIsTeleportArrival(int index)
{
   for (int i = 0; i < num_waypoints; i++)
      if (WaypointIsTeleport(i) && WaypointHasPath(i, index))
         return TRUE;

   return FALSE;
}


// Remove teleports that would take bot to a dead end, and waypoints that were added for them.
static void WaypointRemoveDeadEndTeleports(const qboolean *is_new_arrival)
{
   qboolean removed;

   // way forward can be through other teleport that gets removed
   do
   {
      removed = FALSE;

      for (int i = 0; i < num_waypoints; i++)
      {
         if (!WaypointIsNavigable(i))
            continue;

         if (waypoints[i].flags & W_FL_TELEPORT)
         {
            int path_index = -1;
            int arrival = WaypointFindPath(path_index, i);

            if (arrival != -1 && WaypointHasWayForward(arrival))
               continue;
         }
         else if (!is_new_arrival[i] || WaypointIsTeleportArrival(i))
            continue;

         WaypointRemove(i);
         removed = TRUE;
      }
   }
   while (removed);
}


static qboolean WaypointIsSame(int index, const waypoint_backup_t &old)
{
   const WAYPOINT &waypoint = waypoints[index];
   int count = 0;

   if ((waypoint.flags & W_FL_DELETED) && (old.waypoint.flags & W_FL_DELETED))
      return TRUE;

   if (waypoint.flags != old.waypoint.flags || waypoint.origin != old.waypoint.origin)
      return FALSE;

   for (int i = 0; i < old.path.last_idx_used; i++)
   {
      if (old.path.index[i] == -1)
         continue;

      if (!WaypointHasPath(index, old.path.index[i]))
         return FALSE;

      count++;
   }

   int path_index = -1;
   while (WaypointFindPath(path_index, index) != -1)
      count--;

   return count == 0;
}


// Connect teleports to their destinations. Returns TRUE when something was changed.
static qboolean WaypointConnectTeleports(void)
{
   static qboolean is_new_arrival[MAX_WAYPOINTS];
   const int old_num_waypoints = num_waypoints;
   const teleport_t *pTeleport;

   g_teleports_checked = TRUE;

   waypoint_backup_t *old = WaypointCopyAll();
   if (old == NULL)
      return FALSE;

   memset(is_new_arrival, 0, sizeof(is_new_arrival));

   TeleportsFind();
   WaypointMarkTeleports();
   WaypointCutTeleportPaths();

   // teleport can lead to another, so all need waypoints before connecting
   for (int i = 0; (pTeleport = TeleportGet(i)) != NULL; i++)
      if (WaypointFindTeleport(*pTeleport) == -1)
         WaypointAddTeleport(*pTeleport);

   for (int i = 0; (pTeleport = TeleportGet(i)) != NULL; i++)
   {
      if (WaypointFindTeleport(*pTeleport) == -1)
         continue;

      int arrival = WaypointFindTeleportArrival(*pTeleport, is_new_arrival);

      for (int j = 0; arrival != -1 && j < num_waypoints; j++)
         if (j != arrival && WaypointIsInTeleport(j, *pTeleport))
            WaypointAddPath(j, arrival);
   }

   WaypointRemoveDeadEndTeleports(is_new_arrival);

   // drop waypoints that were added and then removed
   while (num_waypoints > old_num_waypoints && (waypoints[num_waypoints - 1].flags & W_FL_DELETED))
      num_waypoints--;

   qboolean changed = num_waypoints != old_num_waypoints;

   for (int i = 0; i < num_waypoints && !changed; i++)
      changed = !WaypointIsSame(i, old[i]);

   free(old);

   return changed;
}


static int WaypointFindLift(const Vector &origin, int flag)
{
   for (int i = 0; i < num_waypoints; i++)
      if (!(waypoints[i].flags & W_FL_DELETED) && (waypoints[i].flags & flag) &&
          (origin - waypoints[i].origin).Length() < 100.0f)
         return i;

   return -1;
}


static int WaypointAddLiftPoint(const Vector &origin, int flag)
{
   int index = WaypointFindFreeSlot();
   if (index < 0) // out of space
      return -1;

   // increment total number of waypoints if adding at end of array...
   if (index == num_waypoints)
      num_waypoints++;

   waypoints[index].origin = origin;
   waypoints[index].flags = flag;
   waypoints[index].itemflags = 0;
   wp_display_time[index] = 0.0;

   return index;
}


// Add waypoints for lift, or what is missing from existing ones.
void WaypointAddLift(edict_t * pent, const Vector &start, const Vector &end)
{
   if(end.z - start.z < 16.0f)
      return;

   TraceResult tr;
   Vector spawn_origin = pent->v.origin;

   // some lifts wait at the upper position
   SET_ORIGIN(pent, start);

   Vector origin = VecBModelOrigin(pent);
   Vector stand_start = Vector(origin.x, origin.y, pent->v.absmax.z + 72/2);
   Vector stand_end = stand_start + (end - start);

   // test if this is trap
   UTIL_TraceDuck(stand_start, stand_end, ignore_monsters, NULL, &tr);

   if(tr.fAllSolid || tr.fStartSolid || tr.flFraction < 1.0f)
   {
      SET_ORIGIN(pent, spawn_origin);
      return;
   }

   LiftAdd(pent, start, end);

   int index_start = WaypointFindLift(stand_start, W_FL_LIFT_START);
   int index_end = WaypointFindLift(stand_end, W_FL_LIFT_END);
   qboolean new_start = index_start == -1, new_end = index_end == -1;
   qboolean changed = FALSE;

   if (new_start)
      index_start = WaypointAddLiftPoint(stand_start, W_FL_LIFT_START);
   if (new_end && index_start != -1)
      index_end = WaypointAddLiftPoint(stand_end, W_FL_LIFT_END);

   if (index_start != -1 && index_end != -1)
   {
      if (!WaypointHasPath(index_start, index_end))
      {
         WaypointAddPath(index_start, index_end);
         changed = TRUE;
      }

      if (new_start || !WaypointIsLiftStartConnected(index_start))
         changed |= WaypointMakePathsWith(index_start) || new_start;

      if (new_end || !WaypointHasPath(index_end, -1))
      {
         SET_ORIGIN(pent, end);
         changed |= WaypointMakePathsWith(index_end) || new_end;
      }

      if (!LiftCanRideDown(pent) && WaypointHasPath(index_end, index_start))
      {
         WaypointDeletePath(index_end, index_start);
         changed = TRUE;
      }
   }
   else if (new_start && index_start != -1)
      waypoints[index_start].flags = W_FL_DELETED;

   SET_ORIGIN(pent, spawn_origin);

   if (changed)
   {
      g_lifts_added++;
      g_waypoint_updated = TRUE;
   }
}


static int WaypointFindNearestWithout(int skip_flags, float max_height, const Vector &v_origin, const Vector &v_offset, edict_t *pEntity, float range, qboolean b_traceline)
{
   int index, min_index;
   float distance;
   float min_distance;
   TraceResult tr;

   if (num_waypoints < 1)
      return -1;

   // find the nearest waypoint...

   min_index = -1;
   min_distance = 99999.0;

   for (index=0; index < num_waypoints; index++)
   {
      if ((waypoints[index].flags & skip_flags) || waypoints[index].origin.z - v_origin.z > max_height)
         continue;

      distance = (waypoints[index].origin - v_origin).Length();

      if ((distance < min_distance) && (distance < range))
      {
         // if waypoint is visible from source position...
         if(b_traceline)
            UTIL_TraceLine( v_origin + v_offset, waypoints[index].origin, ignore_monsters, pEntity->v.pContainingEntity, &tr );
         else
            UTIL_TraceMove( v_origin + v_offset, waypoints[index].origin, ignore_monsters, pEntity->v.pContainingEntity, &tr );

         if (tr.flFraction > 0.999999f && !WaypointIsUnusable(index))
         {
            min_index = index;
            min_distance = distance;
         }
      }
   }

   return min_index;
}


// find the nearest waypoint to the source postition and return the index, bot cannot stay at teleport
int WaypointFindNearest(const Vector &v_origin, const Vector &v_offset, edict_t *pEntity, float range, qboolean b_traceline)
{
   return WaypointFindNearestWithout(W_FL_DELETED | W_FL_AIMING | W_FL_TELEPORT, range, v_origin, v_offset, pEntity, range, b_traceline);
}


// Nearest visible waypoint that bot gets to without climbing a ladder
int WaypointFindNearestOffLadder(edict_t *pEntity, float range)
{
   return WaypointFindNearestWithout(W_FL_DELETED | W_FL_AIMING | W_FL_TELEPORT | W_FL_LADDER, SAME_FLOOR_HEIGHT, pEntity->v.origin, pEntity->v.view_ofs, pEntity, range, FALSE);
}


//
int WaypointFindNearestGoal(edict_t *pEntity, int src, int flags, int itemflags, int exclude[], float range, const Vector *pv_src)
{
   int index, min_index;
   float distance, min_distance;

   if (num_waypoints < 1)
      return -1;

   // find the nearest waypoint with the matching flags...

   min_index = -1;

   if(pv_src != NULL)
   {
      JKASSERT(src != -1);
      min_distance = 99999;
   }
   else
      min_distance = WAYPOINT_UNREACHABLE;

   for (index=0; index < num_waypoints; index++)
   {
      if (index == src)
         continue;  // skip the source waypoint

      if (waypoints[index].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_TELEPORT))
         continue;  // skip any deleted && aiming waypoints

      if (flags && !(waypoints[index].flags & flags))
         continue;  // skip this waypoint if the flags don't match

      if (itemflags && !(waypoints[index].itemflags & itemflags))
          continue;  // skip this weapoint if no match for itemflags

      if (exclude != NULL)
      {
         int exclude_index = 0;
         while (exclude[exclude_index] != -1)
         {
            if (index == exclude[exclude_index])
               break;  // found a match, break out of while loop

            exclude_index++;
         }

         if (exclude[exclude_index] != -1 && index == exclude[exclude_index])
            continue;  // skip any index that matches exclude list
      }

      if (waypoints[index].flags & (W_FL_LONGJUMP | W_FL_HEALTH | W_FL_ARMOR | W_FL_AMMO | W_FL_WEAPON))
      {
         edict_t *wpt_item = WaypointFindItemOfType(index, flags, itemflags);
         if ((wpt_item == NULL) || (wpt_item->v.effects & EF_NODRAW) || (wpt_item->v.frame > 0))
            continue;
      }

      if (pv_src != NULL)
         distance = (waypoints[index].origin - *pv_src).Length();
      else if (WaypointIsRouteValid(src, index))
         distance = WaypointDistanceFromTo(src, index);
      else
         continue;  // distance is not known

      if (range > 0.0f && distance >= range)
         continue;

      if (distance < min_distance)
      {
         min_index = index;
         min_distance = distance;
      }
   }

   return min_index;
}


//
int WaypointFindRandomGoal(int *out_indexes, int max_indexes, edict_t *pEntity, int flags, int itemflags, int exclude[])
{
   int index;
   int * indexes;
   int count = 0;

   if (num_waypoints < 1 || max_indexes <= 0 || out_indexes == NULL)
      return 0;

   indexes = (int*)alloca(sizeof(int)*num_waypoints);

   // find all the waypoints with the matching flags...
   for (index=0; index < num_waypoints; index++)
   {
      if (waypoints[index].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_TELEPORT))
         continue;  // skip any deleted&aiming waypoints

      if (flags && !(waypoints[index].flags & flags))
         continue;  // skip this waypoint if the flags don't match

      if (itemflags && !(waypoints[index].itemflags & itemflags))
          continue;  // skip this weapoint if no match for itemflags

      if (exclude != NULL)
      {
         int exclude_index = 0;
         while (exclude[exclude_index] != -1)
         {
            if (index == exclude[exclude_index])
               break;  // found a match, break out of while loop

            exclude_index++;
         }

         if (exclude[exclude_index] != -1 && index == exclude[exclude_index])
            continue;  // skip any index that matches exclude list
      }

      if (waypoints[index].flags & (W_FL_LONGJUMP | W_FL_HEALTH | W_FL_ARMOR | W_FL_AMMO | W_FL_WEAPON))
      {
         edict_t *wpt_item = WaypointFindItemOfType(index, flags, itemflags);
         if ((wpt_item == NULL) || (wpt_item->v.effects & EF_NODRAW) || (wpt_item->v.frame > 0))
            continue;
      }

      if (count < num_waypoints)
      {
         indexes[count] = index;

         count++;
      }
   }

   if (count == 0)  // no matching waypoints found
      return 0;

   if (count <= max_indexes)
   {
      // simplest case, we just enough or less indexes to give
      for(int i = 0; i < count; i++)
         out_indexes[i] = indexes[i];

      return(count);
   }

   // we have extra.. take randomly
   for(int i = 0; i < max_indexes; i++)
      out_indexes[i] = indexes[RANDOM_LONG2(0, count - 1)];

   return max_indexes;
}


// find the nearest waypoint to the source postition and return the index
// find the waypoint on dry land that has the shortest route from src
int WaypointFindNearestLand(int src)
{
   int min_index = -1;
   float min_distance = WAYPOINT_MAX_DISTANCE;

   for (int index = 0; index < num_waypoints; index++)
   {
      if (waypoints[index].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_LADDER | W_FL_LIFT_END | W_FL_TELEPORT))
         continue;

      float distance = WaypointDistanceFromTo(src, index);
      if (distance >= min_distance)
         continue;

      // need floor right below the waypoint and no water at feet level
      TraceResult tr;
      Vector v_feet = waypoints[index].origin - Vector(0, 0, 40);

      UTIL_TraceMove(waypoints[index].origin, v_feet, ignore_monsters, NULL, &tr);
      if (tr.flFraction >= 1.0f || POINT_CONTENTS(tr.vecEndPos + Vector(0, 0, 1)) != CONTENTS_EMPTY)
         continue;

      min_index = index;
      min_distance = distance;
   }

   return min_index;
}


int WaypointFindRunawayPath(int runner, int enemy)
{
   int index, max_index;
   float runner_distance;
   float enemy_distance;
   float max_difference;
   float difference;
   TraceResult tr;

   if (num_waypoints < 1)
      return -1;

   // find the nearest waypoint...

   max_difference = 0.0;
   max_index = -1;

   for (index=0; index < num_waypoints; index++)
   {
      if (waypoints[index].flags & (W_FL_DELETED|W_FL_AIMING|W_FL_TELEPORT))
         continue;  // skip any deleted&aiming waypoints

      runner_distance = WaypointDistanceFromTo(runner, index);
      enemy_distance = WaypointDistanceFromTo(enemy, index);

      if(runner_distance >= WAYPOINT_MAX_DISTANCE)
         continue;

      difference = enemy_distance - runner_distance;
      if(difference > max_difference)
      {
         max_difference = difference;
         max_index = index;
      }
   }

   return max_index;
}


//
#if 0
static int WaypointFindNearestAiming(Vector v_origin)
{
   int index;
   int min_index = -1;
   float min_distance = 99999.0;
   float distance;

   if (num_waypoints < 1)
      return -1;

   // search for nearby aiming waypoint...
   for (index=0; index < num_waypoints; index++)
   {
      if (waypoints[index].flags & W_FL_DELETED)
         continue;  // skip any deleted waypoints

      if (!(waypoints[index].flags & W_FL_AIMING))
         continue;  // skip any NON aiming waypoints

      distance = (v_origin - waypoints[index].origin).Length();

      if ((distance < min_distance) && (distance < 40))
      {
         min_index = index;
         min_distance = distance;
      }
   }

   return min_index;
}
#endif


//
static void WaypointDrawBeam(edict_t *pEntity, const Vector &start, const Vector &end, int width,
        int noise, int red, int green, int blue, int brightness, int speed)
{
   // should waypoints be visible?
   if(!g_waypoint_on)
      return;

   MESSAGE_BEGIN(FNullEnt(pEntity)?MSG_ALL:MSG_ONE, SVC_TEMPENTITY, NULL, pEntity);
   WRITE_BYTE( TE_BEAMPOINTS);
   WRITE_COORD(start.x);
   WRITE_COORD(start.y);
   WRITE_COORD(start.z);
   WRITE_COORD(end.x);
   WRITE_COORD(end.y);
   WRITE_COORD(end.z);
   WRITE_SHORT( m_spriteTexture );
   WRITE_BYTE( 1 ); // framestart
   WRITE_BYTE( 10 ); // framerate
   WRITE_BYTE( 10 ); // life in 0.1's
   WRITE_BYTE( width ); // width
   WRITE_BYTE( noise );  // noise

   WRITE_BYTE( red );   // r, g, b
   WRITE_BYTE( green );   // r, g, b
   WRITE_BYTE( blue );   // r, g, b

   WRITE_BYTE( brightness );   // brightness
   WRITE_BYTE( speed );    // speed
   MESSAGE_END();
}


//
static void WaypointSearchItems(edict_t *pEntity, const Vector &v_origin, int wpt_index)
{
   edict_t *pent = NULL;
   float radius = 40;
   TraceResult tr;
   float distance;
   float min_distance;
   char item_name[64];
   char nearest_name[64];
   edict_t *nearest_pent;
   int itemflag;

   nearest_name[0] = 0;      // null out nearest_name string
   nearest_pent = NULL;

   min_distance = 99999.0;

   //********************************************************
   // look for the nearest health, armor, ammo, weapon, etc.
   //********************************************************

   while ((pent = UTIL_FindEntityInSphere( pent, v_origin, radius )) != NULL)
   {
      Vector v_item = UTIL_GetOrigin(pent);

      UTIL_TraceMove( v_origin, v_item, ignore_monsters,
                      pEntity ? pEntity->v.pContainingEntity : NULL, &tr );

      // make sure entity is visible, trace stops at the surface of chargers...
      if (tr.flFraction > 0.999999f || tr.pHit == pent)
      {
         safe_strcopy(item_name, sizeof(item_name), STRING(pent->v.classname));

         if ((strncmp("item_health", item_name, 11) == 0) || strncmp("func_healthcharger", item_name, 18) == 0 ||
             (strncmp("item_battery", item_name, 12) == 0) || strncmp("func_recharge", item_name, 13) == 0||
             (GetAmmoItemFlag(item_name) != 0) ||
             (strcmp("item_longjump", item_name) == 0) ||
             ((GetWeaponItemFlag(item_name) != 0) && (pent->v.owner == NULL)))
         {
            distance = (v_item - v_origin).Length();

            if (distance < min_distance)
            {
               safe_strcopy(nearest_name, sizeof(nearest_name), item_name);

               nearest_pent = pent;

               min_distance = distance;
            }
         }
      }
   }

   if (nearest_name[0])  // found an entity name
   {
      char buf[128];

      if (strncmp("item_health", nearest_name, 11) == 0 || strncmp("func_healthcharger", nearest_name, 18) == 0)
      {
         if (pEntity)
            ClientPrint(pEntity, HUD_PRINTCONSOLE, UTIL_VarArgs2(buf, sizeof(buf), "found a healthkit! (%s)\n", nearest_name));
         waypoints[wpt_index].flags |= W_FL_HEALTH;
      }

      if (strncmp("item_battery", nearest_name, 12) == 0 || strncmp("func_recharge", nearest_name, 13) == 0)
      {
         if (pEntity)
            ClientPrint(pEntity, HUD_PRINTCONSOLE, UTIL_VarArgs2(buf, sizeof(buf), "found some armor! (%s)\n", nearest_name));
         waypoints[wpt_index].flags |= W_FL_ARMOR;
      }

      if ((itemflag = GetAmmoItemFlag(nearest_name)) != 0)
      {
         if (pEntity)
            ClientPrint(pEntity, HUD_PRINTCONSOLE, UTIL_VarArgs2(buf, sizeof(buf), "found some ammo! (%s)\n", nearest_name));
         waypoints[wpt_index].flags |= W_FL_AMMO;
         waypoints[wpt_index].itemflags |= itemflag;
      }

      if ((itemflag = GetWeaponItemFlag(nearest_name)) != 0 && nearest_pent->v.owner == NULL)
      {
         if (pEntity)
            ClientPrint(pEntity, HUD_PRINTCONSOLE, UTIL_VarArgs2(buf, sizeof(buf), "found a weapon! (%s)\n", nearest_name));
         waypoints[wpt_index].flags |= W_FL_WEAPON;
         waypoints[wpt_index].itemflags |= itemflag;
      }

      if ((strcmp("item_longjump", nearest_name) == 0))
      {
         if (pEntity)
            ClientPrint(pEntity, HUD_PRINTCONSOLE, UTIL_VarArgs2(buf, sizeof(buf), "found a longjump! (%s)\n", nearest_name));
         waypoints[wpt_index].flags |= W_FL_LONGJUMP;
      }
   }
}


// Find available item at the waypoint. When goal flags are given, only item that matches with them.
static edict_t *WaypointFindItemOfType(int wpt_index, int flags, int itemflags)
{
   const int all_items = W_FL_LONGJUMP | W_FL_HEALTH | W_FL_ARMOR | W_FL_AMMO | W_FL_WEAPON;
   int wpt_flags = waypoints[wpt_index].flags & all_items;
   edict_t *pent = NULL;
   float radius = 40;
   TraceResult tr;
   float distance;
   float min_distance;
   char item_name[64];
   edict_t *nearest_pent = NULL;

   nearest_pent = NULL;

   min_distance = 99999.0;

   // waypoint can match with the goal also by something else than items
   if (wpt_flags & flags)
      wpt_flags &= flags;

   if (!itemflags)
      itemflags = ~0;

   Vector v_origin = waypoints[wpt_index].origin;
   //********************************************************
   // look for the nearest health, armor, ammo, weapon, etc.
   //********************************************************
   while ((pent = UTIL_FindEntityInSphere( pent, v_origin, radius )) != NULL)
   {
      Vector v_item = UTIL_GetOrigin(pent);

      UTIL_TraceMove( v_origin, v_item, ignore_monsters, NULL, &tr );

      // make sure entity is visible...
      if (((tr.flFraction > 0.999999f) || (tr.pHit == pent)) && !(pent->v.effects & EF_NODRAW) && !(pent->v.frame > 0))
      {
         safe_strcopy(item_name, sizeof(item_name), STRING(pent->v.classname));

         if(((wpt_flags & W_FL_HEALTH) && ((strncmp("item_health", item_name, 11) == 0) || strncmp("func_healthcharger", item_name, 18) == 0)) ||
            ((wpt_flags & W_FL_ARMOR) && ((strncmp("item_battery", item_name, 12) == 0) || strncmp("func_recharge", item_name, 13) == 0)) ||
            ((wpt_flags & W_FL_AMMO) && (GetAmmoItemFlag(item_name) & itemflags) != 0) ||
            ((wpt_flags & W_FL_LONGJUMP) && strcmp("item_longjump", item_name) == 0) ||
            ((wpt_flags & W_FL_WEAPON) && (GetWeaponItemFlag(item_name) & itemflags) != 0 && pent->v.owner == NULL))
         {
            distance = (v_item - v_origin).Length();

            if (distance < min_distance)
            {
               nearest_pent = pent;
               min_distance = distance;
            }
         }
      }
   }

   return nearest_pent;
}


edict_t *WaypointFindItem( int wpt_index )
{
   return WaypointFindItemOfType(wpt_index, 0, 0);
}


static void WaypointAdd(edict_t *pEntity)
{
   int index;
   int player_index = ENTINDEX(pEntity) - 1;

   index = WaypointFindFreeSlot();
   if (index < 0)
      return;

   // save on mapchange
   g_waypoint_updated = TRUE;

   // ladder check
   waypoints[index].flags = (pEntity->v.movetype == MOVETYPE_FLY) ? W_FL_LADDER : 0;

   waypoints[index].itemflags = 0;

   // store the origin (location) of this waypoint (use entity origin)
   waypoints[index].origin = pEntity->v.origin;

   // store the last used waypoint for the auto waypoint code...
   if(player_index >= 0 && player_index < gpGlobals->maxClients)
      players[player_index].last_waypoint = index;

   // set the time that this waypoint was originally displayed...
   wp_display_time[index] = gpGlobals->time;


   Vector start, end;

   start = pEntity->v.origin - Vector(0, 0, 34);
   end = start + Vector(0, 0, 68);

   if ((pEntity->v.flags & FL_DUCKING) == FL_DUCKING && (pEntity->v.flags & FL_ONGROUND) == FL_ONGROUND)
   {
      TraceResult tr;

      Vector v_src = waypoints[index].origin;
      Vector v_dest = waypoints[index].origin;

      /*
      ---
      | |
      |a| ---
      | | |b|
      --- ---
      a = player standing hull, height 72
      b = player ducking hull, height 72/2=36

      Trace ducking hull from ducking origin to top of standing hull + 1 extra unit.

      73 -         ---
      72 -  ^      |X|
            |      ---
      36 - ---  ->
      or.- |X|
       0 - ---
      */

      v_dest.z += 36 + 1;

      UTIL_TraceDuck(v_src, v_dest, ignore_monsters, NULL, &tr);

      // no room to stand up
      if (tr.fAllSolid || tr.fStartSolid || tr.flFraction < 1.0f)
      {
         waypoints[index].flags |= W_FL_CROUCH;  // crouching waypoint

         start = pEntity->v.origin - Vector(0, 0, 17);
         end = start + Vector(0, 0, 34);
      }
      else
      {
         waypoints[index].origin.z += 36/2;

         start = waypoints[index].origin - Vector(0, 0, 34);
         end = start + Vector(0, 0, 68);
      }
   }

   if (pEntity->v.movetype == MOVETYPE_FLY)
      waypoints[index].flags |= W_FL_LADDER;  // waypoint on a ladder


   // search the area near the waypoint for items (HEALTH, AMMO, WEAPON, etc.)
   WaypointSearchItems(pEntity, waypoints[index].origin, index);


   // draw a blue waypoint
   WaypointDrawBeam(pEntity, start, end, 30, 0, 0, 0, 255, 250, 5);

   if(g_waypoint_on)
      EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/xbow_hit1.wav", 1.0,
                   ATTN_NORM, 0, 100);

   // increment total number of waypoints if adding at end of array...
   if (index == num_waypoints)
      num_waypoints++;

   // calculate all the paths to this new waypoint
   WaypointMakePathsWith(index);
}


#if 0
static int WaypointAddTesting(const Vector &vecOrigin, int flags, int itemflags, qboolean MakePaths)
{
   int index = 0;

   // find the next available slot for the new waypoint...
   while (index < num_waypoints)
   {
      if (waypoints[index].flags & W_FL_DELETED)
         break;

      index++;
   }

   if (index >= MAX_WAYPOINTS)
      return(-1);

   // block saving test waypoints
   g_waypoint_testing = TRUE;

   // ladder check
   waypoints[index].flags = flags;

   waypoints[index].itemflags = itemflags;

   // store the origin (location) of this waypoint
   waypoints[index].origin = vecOrigin;

   // set the time that this waypoint was originally displayed...
   wp_display_time[index] = gpGlobals->time - 10.0f;

   // increment total number of waypoints if adding at end of array...
   if (index == num_waypoints)
      num_waypoints++;

   // calculate all the paths to this new waypoint
   if(MakePaths)
      WaypointMakePathsWith(index);

   return(index);
}


static void WaypointAddAiming(edict_t *pEntity)
{
   int index;

   index = 0;

   // find the next available slot for the new waypoint...
   while (index < num_waypoints)
   {
      if (waypoints[index].flags & W_FL_DELETED)
         break;

      index++;
   }

   if (index >= MAX_WAYPOINTS)
      return;

   // save on mapchange
   g_waypoint_updated = TRUE;

   //..
   waypoints[index].flags = W_FL_AIMING;  // aiming waypoint

   waypoints[index].itemflags = 0;

   Vector v_angle;

   v_angle.y = pEntity->v.v_angle.y;
   v_angle.x = 0;  // reset pitch to horizontal
   v_angle.z = 0;  // reset roll to level

   // store the origin (location) of this waypoint (use entity origin)
   waypoints[index].origin = pEntity->v.origin + UTIL_AnglesToForward(v_angle) * 25;

   // set the time that this waypoint was originally displayed...
   wp_display_time[index] = gpGlobals->time;


   Vector start, end;

   start = pEntity->v.origin - Vector(0, 0, 10);
   end = start + Vector(0, 0, 14);

   // draw a blue waypoint
   WaypointDrawBeam(pEntity, start, end, 30, 0, 0, 0, 255, 250, 5);

   if(g_waypoint_on)
      EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/xbow_hit1.wav", 1.0,
                   ATTN_NORM, 0, 100);

   // increment total number of waypoints if adding at end of array...
   if (index == num_waypoints)
      num_waypoints++;
}


static void WaypointDelete(edict_t *pEntity)
{
   int index;

   if (num_waypoints < 1)
      return;

   index = WaypointFindNearest(pEntity, 50.0);

   if (index == -1)
      return;

   //..

   if (/*waypoints[index].flags & W_FL_SNIPER ||*/ waypoints[index].flags & W_FL_JUMP)
   {
      int i;
      int min_index = -1;
      float min_distance = 99999.0;
      float distance;

      // search for nearby aiming waypoint and delete it also...
      for (i=0; i < num_waypoints; i++)
      {
         if (waypoints[i].flags & W_FL_DELETED)
            continue;  // skip any deleted waypoints

         if ((waypoints[i].flags & W_FL_AIMING) == 0)
            continue;  // skip any NON aiming waypoints

         distance = (waypoints[i].origin - waypoints[index].origin).Length();

         if ((distance < min_distance) && (distance < 40))
         {
            min_index = i;
            min_distance = distance;
         }
      }

      if (min_index != -1)
      {
         // save on mapchange
         g_waypoint_updated = TRUE;

         waypoints[min_index].flags = W_FL_DELETED;  // not being used
         waypoints[min_index].origin = Vector(0,0,0);
         waypoints[min_index].itemflags = 0;

         wp_display_time[min_index] = 0.0;
      }
   }

   // delete any paths that lead to this index...
   WaypointDeletePath(index);

   // free the path for this index...
   memset(&paths[index], 0, sizeof(paths[index]));

   // save on mapchange
   g_waypoint_updated = TRUE;

   waypoints[index].flags = W_FL_DELETED;  // not being used
   waypoints[index].origin = Vector(0,0,0);
   waypoints[index].itemflags = 0;

   wp_display_time[index] = 0.0;

   if(g_waypoint_on)
      EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/mine_activate.wav", 1.0, ATTN_NORM, 0, 100);
}


static void WaypointUpdate(edict_t *pEntity)
{
   int index;
   int mask;

   mask = W_FL_HEALTH | W_FL_ARMOR | W_FL_AMMO | W_FL_WEAPON | W_FL_LONGJUMP;

   for (index=0; index < num_waypoints; index++)
   {
      int oldflags = waypoints[index].flags;

      waypoints[index].flags &= ~mask;  // clear the mask bits

      WaypointSearchItems(NULL, waypoints[index].origin, index);

      // flags can be recheck on mapchange
      if(oldflags != waypoints[index].flags)
         g_waypoint_updated = TRUE;
   }
}


// allow player to manually create a path from one waypoint to another
static void WaypointCreatePath(edict_t *pEntity, int cmd)
{
   static int waypoint1 = -1;  // initialized to unassigned
   static int waypoint2 = -1;  // initialized to unassigned

   if (cmd == 1)  // assign source of path
   {
      waypoint1 = WaypointFindNearest(pEntity, 50.0);

      if (waypoint1 == -1)
      {
         // play "cancelled" sound...
         if(g_waypoint_on)
            EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_moveselect.wav", 1.0, ATTN_NORM, 0, 100);

         return;
      }

      // play "start" sound...
      if(g_waypoint_on)
          EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_hudoff.wav", 1.0, ATTN_NORM, 0, 100);

      return;
   }

   if (cmd == 2)  // assign dest of path and make path
   {
      waypoint2 = WaypointFindNearest(pEntity, 50.0);

      if ((waypoint1 == -1) || (waypoint2 == -1))
      {
         // play "error" sound...
         if(g_waypoint_on)
            EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_denyselect.wav", 1.0, ATTN_NORM, 0, 100);

         return;
      }

      g_waypoint_updated = TRUE;
      WaypointAddPath(waypoint1, waypoint2);

      // play "done" sound...
      if(g_waypoint_on)
          EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_hudon.wav", 1.0, ATTN_NORM, 0, 100);
   }
}


// allow player to manually remove a path from one waypoint to another
static void WaypointRemovePath(edict_t *pEntity, int cmd)
{
   static int waypoint1 = -1;  // initialized to unassigned
   static int waypoint2 = -1;  // initialized to unassigned

   if (cmd == 1)  // assign source of path
   {
      waypoint1 = WaypointFindNearest(pEntity, 50.0);

      if (waypoint1 == -1)
      {
         // play "cancelled" sound...
         if(g_waypoint_on)
            EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_moveselect.wav", 1.0, ATTN_NORM, 0, 100);

         return;
      }

      // play "start" sound...
      if(g_waypoint_on)
         EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_hudoff.wav", 1.0, ATTN_NORM, 0, 100);

      return;
   }

   if (cmd == 2)  // assign dest of path and make path
   {
      waypoint2 = WaypointFindNearest(pEntity, 50.0);

      if ((waypoint1 == -1) || (waypoint2 == -1))
      {
         // play "error" sound...
         if(g_waypoint_on)
            EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_denyselect.wav", 1.0, ATTN_NORM, 0, 100);

         return;
      }

      g_waypoint_updated = TRUE;
      WaypointDeletePath(waypoint1, waypoint2);

      // play "done" sound...
      if(g_waypoint_on)
         EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "common/wpn_hudon.wav", 1.0, ATTN_NORM, 0, 100);
   }
}
#endif


// Make crouch waypoints normal waypoints where there is room to stand
static int WaypointFixOldConvertCrouching(void)
{
   int count = 0;
   TraceResult tr;

   for(int k = 0; k < num_waypoints; k++)
   {
      if(waypoints[k].flags & W_FL_AIMING || waypoints[k].flags & W_FL_DELETED)
         continue;

      if(!(waypoints[k].flags & W_FL_CROUCH))
         continue;

      Vector v_src = waypoints[k].origin;
      Vector v_dest = waypoints[k].origin;

      v_dest.z += 36 + 1;

      UTIL_TraceDuck(v_src, v_dest, ignore_monsters, NULL, &tr);

      // check if we didn't hit anything, if not then there is room to stand up
      if (!tr.fAllSolid && !tr.fStartSolid && tr.flFraction > 0.999999f)
      {
         count++;

         waypoints[k].flags &= ~W_FL_CROUCH;
         waypoints[k].origin.z += 36/2;

         g_waypoint_updated = TRUE;
      }
   }

   return count;
}


// Remove waypoints floating in mid-air
static int WaypointFixOldRemoveMidAir(void)
{
   int count = 0;
   TraceResult tr;

   for(int k = 0; k < num_waypoints; k++)
   {
      if(waypoints[k].flags & W_FL_AIMING || waypoints[k].flags & W_FL_DELETED || waypoints[k].flags & W_FL_LADDER)
         continue;

      if(POINT_CONTENTS(waypoints[k].origin) == CONTENTS_WATER)
         continue;

      Vector v_src = waypoints[k].origin;
      Vector v_dest = waypoints[k].origin;

      if(waypoints[k].flags & W_FL_CROUCH)
      {
         v_dest.z -= 72/2 + 1;

         UTIL_TraceMove(v_src, v_dest, ignore_monsters, NULL, &tr);
      }
      else
      {
         v_dest.z -= 72/2 - 36/2 + 1;

         UTIL_TraceDuck(v_src, v_dest, ignore_monsters, NULL, &tr);
      }

      // check if we didn't hit anything, if not then it's in mid-air
      if (!tr.fAllSolid && !tr.fStartSolid && tr.flFraction > 0.999999f)
      {
         // delete any paths that lead to this index...
         WaypointDeletePath(k);

         // free the path for this index...
         memset(&paths[k], 0, sizeof(paths[k]));

         g_waypoint_updated = TRUE;

         waypoints[k].flags = W_FL_DELETED;  // not being used
         waypoints[k].origin = Vector(0,0,0);
         waypoints[k].itemflags = 0;

         count++;
      }
   }

   return count;
}


// Remove paths to deleted or unreachable destinations
static int WaypointFixOldRemoveInvalidPaths(void)
{
   int count = 0;

   for(int k = 0; k < num_waypoints; k++)
   {
      if(waypoints[k].flags & (W_FL_AIMING | W_FL_DELETED))
         continue;

      PATH &p = paths[k];
      qboolean Modified = FALSE;
      for(int i = 0; i < p.last_idx_used; i++)
      {
         if(p.index[i] == -1)
            continue;

         if(waypoints[p.index[i]].flags & W_FL_DELETED || p.index[i] == k ||
             !WaypointReachable(waypoints[k].origin, waypoints[p.index[i]].origin, GetReachableFlags(k, p.index[i])))
         {
            count++;

            // remove
            p.index[i] = -1;
            Modified = TRUE;
         }
      }

      if(Modified)
      {
          g_waypoint_updated = TRUE;
      }
   }

   return count;
}


static qboolean WaypointFixOldWaypoints(void)
{
   int crouch_to_normal_count = WaypointFixOldConvertCrouching();
   int midair_count = WaypointFixOldRemoveMidAir();
   int unreachable_path_count = WaypointFixOldRemoveInvalidPaths();

   qboolean Changed = (crouch_to_normal_count || midair_count || unreachable_path_count) ? TRUE : FALSE;

   if(Changed)
   {
      UTIL_ConsolePrintf("Detected pre-1.10 waypoint file, fixed buggy autowaypoints:");

      if(crouch_to_normal_count)
         UTIL_ConsolePrintf("- Convert %d crouch waypoints to normal waypoints.", crouch_to_normal_count);

      if(midair_count)
         UTIL_ConsolePrintf("- Removed %d mid-air waypoints.", midair_count);

      if(unreachable_path_count)
         UTIL_ConsolePrintf("- Removed %d broken waypoint paths.", unreachable_path_count);
   }

   return(Changed);
}


qboolean WaypointLoad(edict_t *pEntity)
{
   gzFile bfp;
   char mapname[64];
   char filename[256];
   WAYPOINT_HDR header;
   int index, i;
   short int num;
   short int path_index;
   qboolean Changed;

   g_waypoint_updated = FALSE;
   g_waypoint_testing = FALSE;

   safevoid_snprintf(mapname, sizeof(mapname), "%s.wpt", STRING(gpGlobals->mapname));

   UTIL_BuildFileName_N(filename, sizeof(filename), "addons/jk_botti/waypoints", mapname);

   UTIL_ConsolePrintf("Loading waypoint file: %s\n", filename);

   bfp = gzopen(filename, "rb");

   // if file exists, read the waypoint structure from it
   if (bfp != NULL)
   {
      if (gzread(bfp, &header, sizeof(header)) != (int)sizeof(header))
         header.filetype[0] = 0;

      header.filetype[7] = 0;
      if (strcmp(header.filetype, WAYPOINT_MAGIC) == 0)
      {
         if (header.waypoint_file_version != WAYPOINT_VERSION)
         {
            UTIL_ConsolePrintf("Incompatible jk_botti waypoint file version!\n");
            UTIL_ConsolePrintf("Waypoints not loaded!\n");

            gzclose(bfp);
            return FALSE;
         }

         header.mapname[31] = 0;

#ifdef WPT_MUST_MATCH_MAPNAME
         if (strcmp(header.mapname, STRING(gpGlobals->mapname)) == 0)
#endif
         {
            WaypointInit();  // remove any existing waypoints

            if (header.number_of_waypoints < 0 || header.number_of_waypoints > MAX_WAYPOINTS)
            {
               UTIL_ConsolePrintf("Waypoint file has bad number of waypoints (%d, max %d)!\n",
                  header.number_of_waypoints, MAX_WAYPOINTS);
               gzclose(bfp);
               return FALSE;
            }

            int count_wp = 0, count_paths = 0;
            qboolean is_complete = TRUE;

            for (i=0; i < header.number_of_waypoints && is_complete; i++)
            {
               is_complete = gzread(bfp, &waypoints[i], sizeof(waypoints[0])) == (int)sizeof(waypoints[0]);
               num_waypoints++;

               if(!(waypoints[i].flags & W_FL_DELETED))
                  count_wp++;
            }

            // read and add waypoint paths...
            for (index=0; index < num_waypoints && is_complete; index++)
            {
               // read the number of paths from this node...
               is_complete = gzread(bfp, &num, sizeof(num)) == (int)sizeof(num) && num >= 0;
               if (!is_complete)
                  break;

               count_paths += num;

               for (i=0; i < num && is_complete; i++)
               {
                  is_complete = gzread(bfp, &path_index, sizeof(path_index)) == (int)sizeof(path_index);

                  if (is_complete && path_index >= 0 && path_index < num_waypoints)
                     WaypointAddPath(index, path_index);
               }
            }

            if (!is_complete)
            {
               UTIL_ConsolePrintf("Waypoint file is corrupt! Waypoints not loaded!\n");

               WaypointInit();
               gzclose(bfp);
               return FALSE;
            }

            g_waypoint_paths = TRUE;  // keep track so path can be freed

            UTIL_ConsolePrintf("- loaded: %d waypoints, %d paths\n", count_wp, count_paths);
         }
#ifdef WPT_MUST_MATCH_MAPNAME
         else
         {
            UTIL_ConsolePrintf("%s jk_botti waypoints are not for this map!\n", filename);

            gzclose(bfp);
            return FALSE;
         }
#endif
      }
      else
      {
         UTIL_ConsolePrintf("%s is not a jk_botti waypoint file!\n", filename);

         gzclose(bfp);
         return FALSE;
      }

      gzclose(bfp);

      Changed = false;

      // very early pre-1.00 version waypoints(v0) had __reserved[4] and no itemflags
      if(header.waypoint_file_subversion < WPF_SUBVERSION_1_00)
      {
         for(int i = 0; i < num_waypoints; i++)
         {
            waypoints[i].itemflags = 0;
         }
      }

      // Check if this waypoint file is already fixed
      if(header.waypoint_file_subversion < WPF_SUBVERSION_1_10)
      {
         Changed = WaypointFixOldWaypoints();
      }

      // Reserved slots in waypoints are not used in WPF_SUBVERSION_1_00 and WPF_SUBVERSION_1_10
      // clean up
      if(header.waypoint_file_subversion <= WPF_SUBVERSION_1_10)
      {
         for(int i = 0; i < num_waypoints; i++)
         {
            waypoints[i].__reserved[0] = 0;
            waypoints[i].__reserved[1] = 0;
            waypoints[i].__reserved[2] = 0;
         }
      }

      WaypointRouteInit(Changed);
   }
   else
   {
      UTIL_ConsolePrintf("Waypoint file %s not found!\n", filename);

      return FALSE;
   }

   return TRUE;
}


static int WaypointNumberOfPaths(int index)
{
   // count the number of paths from this node...
   PATH &p = paths[index];
   int num = 0;

   for(int i = 0; i < p.last_idx_used; i++)
      if (p.index[i] != -1)
         num++;

   return(num);
}


static int WaypointIncomingPathsCount(int index, int exit_count)
{
   int num = 0;

   for(int k = 0; k < num_waypoints; k++)
   {
      PATH &p = paths[k];

      for(int i = 0; i < p.last_idx_used; i++)
      {
         if (p.index[i] == index)
         {
            num++;
            break;
         }
      }

      // exit early if we just want to know if specific number of path point to this waypoint
      if(exit_count > 0 && num >= exit_count)
         return(num);

      continue;
   }

   return(num);
}


// remove dummy waypoints, waypoints that have no paths in or out
static void WaypointTrim(void)
{
   int orphan_count = 0;

   for(int i = 0; i < num_waypoints; i++)
   {
      if(waypoints[i].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_SPAWNADD) )
         continue;

      // get number of paths out from wp
      if(WaypointNumberOfPaths(i) > 0)
         continue;

      // get number of paths to wp
      if(WaypointIncomingPathsCount(i, 1) > 0)
         continue;

      g_waypoint_updated = TRUE;

      waypoints[i].flags = W_FL_DELETED;  // not being used
      waypoints[i].origin = Vector(0,0,0);
      waypoints[i].itemflags = 0;

      orphan_count++;
   }

   if(orphan_count)
      UTIL_ConsolePrintf("Removed %d orphan waypoints.\n", orphan_count);
}


void WaypointSave(void)
{
   char filename[256];
   char mapname[64];
   WAYPOINT_HDR header;
   int index, i;
   short int num;

   if(g_waypoint_testing || (!g_waypoint_updated && !g_waypoint_repaired))
      return;

   //
   WaypointTrim();

   safe_strcopy(header.filetype, sizeof(header.filetype), WAYPOINT_MAGIC);

   header.waypoint_file_version = WAYPOINT_VERSION;
   header.waypoint_file_subversion = WPF_SUBVERSION_1_10;
   header.waypoint_file_flags = 0;

   header.number_of_waypoints = num_waypoints;

   memset(header.mapname, 0, sizeof(header.mapname));
   safe_strcopy(header.mapname, sizeof(header.mapname), STRING(gpGlobals->mapname));

   safevoid_snprintf(mapname, sizeof(mapname), "%s.wpt", STRING(gpGlobals->mapname));
   UTIL_BuildFileName_N(filename, sizeof(filename), "addons/jk_botti/waypoints", mapname);

   UTIL_ConsolePrintf("Saving waypoint file: %s\n", filename);

   gzFile bfp = gzopen(filename, "wb6");
   if (!bfp)
   {
      UTIL_ConsolePrintf("Error: could not open waypoint file for writing: %s\n", filename);
      return;
   }

   // write the waypoint header to the file...
   gzwrite(bfp, &header, sizeof(header));

   int count_wp=0, count_paths=0;

   // write the waypoint data to the file...
   for (index=0; index < num_waypoints; index++)
   {
      gzwrite(bfp, &waypoints[index], sizeof(waypoints[0]));

      if(!(waypoints[index].flags & W_FL_DELETED))
         count_wp++;
   }

   // save the waypoint paths...
   for (index=0; index < num_waypoints; index++)
   {
      // count the number of paths from this node...
      num = WaypointNumberOfPaths(index);
      count_paths += num;

      gzwrite(bfp, &num, sizeof(num));  // write the count

      // now write out each path index...
      PATH &p = paths[index];

      for(i = 0; i < p.last_idx_used; i++)
         if (p.index[i] != -1)  // save path node if it's used
            gzwrite(bfp, &p.index[i], sizeof(p.index[i]));
   }

   UTIL_ConsolePrintf("- saved: %d waypoints, %d paths\n", count_wp, count_paths);

   gzclose(bfp);

   // file has everything now
   g_waypoint_updated = FALSE;
   g_waypoint_repaired = FALSE;
   WaypointFreeBackup();
}


// Trace downward 1000 units from v_check, compute height adjusted for waterlevel.
// Returns FALSE if trace stuck.
static qboolean WaypointReachableTraceGround(const Vector &v_check, float waterlevel, float &height)
{
   TraceResult tr;
   Vector v_down = v_check;
   v_down.z = v_down.z - 1000.0;  // straight down 1000 units

   UTIL_TraceMove(v_check, v_down, ignore_monsters, NULL, &tr);

   if(tr.fAllSolid || tr.fStartSolid)
   {
      //BUG BUG! what should we do?
      return FALSE;
   }

   height = tr.flFraction * 1000.0;  // height from ground

   //check against waterlevel
   if(v_check.z - height < waterlevel)
   {
      height = v_check.z - waterlevel;
   }

   return TRUE;
}


// Handle ladder (2D dist), very close, underwater, mid-air special cases.
// Returns 1=reachable, 0=unreachable, -1=continue to ground check.
static int WaypointReachableCheckSpecialCases(const Vector &v_src, const Vector &v_dest, const int reachable_flags)
{
   TraceResult tr;

   // special ladder case, if both on same ladder -> ok
   if((reachable_flags & W_FL_LADDER) && (v_src.Make2D() - v_dest.Make2D()).Length() <= 32.0f)
   {
      return 1;
   }

   // very close..
   if((v_dest - v_src).Length() <= 32.0f)
      return 1;

   // check for special case of both waypoints being underwater...
   if ((POINT_CONTENTS( v_src ) == CONTENTS_WATER) &&
       (POINT_CONTENTS( v_dest ) == CONTENTS_WATER))
   {
      return 1;
   }

   // check for special case of waypoint being suspended in mid-air...

   // is dest waypoint higher than src? (45 is max jump height)
   if (v_dest.z > (v_src.z + 45.0))
   {
      Vector v_new_src = v_dest;
      Vector v_new_dest = v_dest;

      v_new_dest.z = v_new_dest.z - 50;  // straight down 50 units

      UTIL_TraceMove(v_new_src, v_new_dest, ignore_monsters, NULL, &tr);

      if(tr.fAllSolid || tr.fStartSolid)
      {
         //BUG BUG! what should we do?
         return 0;
      }

      // check if we didn't hit anything, if not then it's in mid-air
      if (tr.flFraction > 0.999999f)
      {
         return 0;  // can't reach this one
      }
   }

   return -1;  // continue to ground check
}


// Step 10 units at a time, trace ground height, check jump limit (45 units).
static qboolean WaypointReachableCheckGroundPath(const Vector &v_src, const Vector &v_dest, float waterlevel)
{
   float curr_height, last_height;

   Vector v_direction = (v_dest - v_src).Normalize();  // 1 unit long
   Vector v_check = v_src + v_direction * 16.0f;
   Vector v_check_dest = v_dest - v_direction * 16.0f;

   if(!WaypointReachableTraceGround(v_check, waterlevel, last_height))
      return FALSE;

   last_height += v_direction.z * 16.0f;  // we skipped 16 units, add height to calculations

   float distance = (v_check_dest - v_check).Length();  // distance from goal

   while (distance > 10.0f)
   {
      // move 10 units closer to the goal...
      v_check = v_check + (v_direction * 10.0f);

      if(!WaypointReachableTraceGround(v_check, waterlevel, curr_height))
         return FALSE;

      // is the difference in the last height and the current height
      // higher that the jump height?
      if ((last_height - curr_height) > 45.0f)
      {
         // can't get there from here...
         return FALSE;
      }

      last_height = curr_height;

      distance = (v_check_dest - v_check).Length();  // distance from goal
   }

   // we skipped last 16 units and there still is some distance left
   // NOTE: original code intentionally(?) omits waterlevel adjustment here
   {
      TraceResult tr;
      Vector v_down = v_dest;
      v_down.z = v_down.z - 1000.0;  // straight down 1000 units

      UTIL_TraceMove(v_dest, v_down, ignore_monsters, NULL, &tr);

      if(tr.fAllSolid || tr.fStartSolid)
      {
         //BUG BUG! what should we do?
         return FALSE;
      }

      curr_height = tr.flFraction * 1000.0;  // height from ground
   }

   // is the difference in the last height and the current height
   // higher that the jump height?
   if ((last_height - curr_height) > 45.0f)
   {
      // can't get there from here...
      return FALSE;
   }

   return TRUE;
}


static qboolean WaypointReachable(const Vector &v_src, const Vector &v_dest, const int reachable_flags)
{
   TraceResult tr;
   float waterlevel;

   float distance = (v_dest - v_src).Length();

   // is the destination close enough?
   if (distance < REACHABLE_RANGE && !TeleportBlocksWay(v_src, v_dest, WaypointHull(reachable_flags)))
   {
      // check if this waypoint is "visible"...
      if(reachable_flags & (W_FL_LADDER | W_FL_CROUCH))
         UTIL_TraceMove( v_src, v_dest, ignore_monsters, NULL, &tr );
      else
         UTIL_TraceHull( v_src, v_dest, ignore_monsters, head_hull, NULL, &tr );

      // if waypoint is visible from current position (even behind head)...
      if (!tr.fAllSolid && !tr.fStartSolid && tr.flFraction > 0.999999f)
      {
         int special = WaypointReachableCheckSpecialCases(v_src, v_dest, reachable_flags);
         if(special >= 0)
            return special ? TRUE : FALSE;

         // get source water level
         if(POINT_CONTENTS( v_src ) == CONTENTS_WATER)
         {
            waterlevel = -99999;

            Vector v_direction = (v_dest - v_src).Normalize();  // 1 unit long
            Vector v_check = v_src;

            if(v_direction.z > 0.0f)
            {
               // go upwards until get to air
               while((v_dest - v_check).Length() <= (v_dest - v_src).Length())
               {
                  // advance one unit upwards
                  v_check = v_check + v_direction * (1.0f / v_direction.z);

                  if(POINT_CONTENTS( v_check ) == CONTENTS_EMPTY)
                  {
                     waterlevel = round(v_check.z);
                     break;
                  }
               }
            }
         }
         else
         {
            // outside map area (lowest level on map is -4096)
            waterlevel = -99999;
         }

         return WaypointReachableCheckGroundPath(v_src, v_dest, waterlevel);
      }
   }

   return FALSE;
}


// Does bot get hurt when it falls on the way between these places?
static qboolean WaypointFallHurts(const Vector &v_src, const Vector &v_dest, int reachable_flags, float gravity)
{
   const int max_steps = (int)(REACHABLE_RANGE / 16.0f);
   const float speed = 320.0f;
   const int hull = WaypointHull(reachable_flags);
   const Vector v_way = v_dest - v_src;
   const float distance = v_way.Make2D().Length();
   const float step = MAX(16.0f, distance / max_steps);  // paths made by hand can be longer than the range
   const int num_steps = MIN((int)(distance / step), max_steps);
   struct { float distance, z; } floors[max_steps + 2];
   int num_floors = 0;

   if (reachable_flags & W_FL_LADDER)
      return FALSE;

   for (int i = 0; i <= num_steps + 1; i++)
   {
      TraceResult tr;
      const float check_distance = (i <= num_steps) ? i * step : distance;
      const Vector v_check = (i > num_steps) ? v_dest : (i == 0) ? v_src : v_src + v_way * (check_distance / distance);
      Vector v_start = v_check;

      // straight line goes through the floor before the edge, so check from the height of the previous floor
      if (num_floors > 0 && i <= num_steps)
         v_start.z = MAX(v_check.z, floors[num_floors - 1].z);

      UTIL_TraceHull(v_start, v_start - Vector(0, 0, 4096), ignore_monsters, hull, NULL, &tr);

      // floor goes up, or waypoint is nearer to the floor than center of the hull
      if (tr.fStartSolid || tr.fAllSolid)
         UTIL_TraceHull(v_start + Vector(0, 0, 18), v_start - Vector(0, 0, 4096), ignore_monsters, hull, NULL, &tr);

      // way goes down under something
      if ((tr.fStartSolid || tr.fAllSolid) && v_check.z < v_start.z)
         UTIL_TraceHull(v_check, v_check - Vector(0, 0, 4096), ignore_monsters, hull, NULL, &tr);

      const qboolean is_solid = tr.fStartSolid || tr.fAllSolid;

      // bot might fit to the waypoint only by crouching, so height of the waypoint is used then
      if (!is_solid || i > num_steps)
      {
         floors[num_floors].distance = check_distance;
         floors[num_floors++].z = is_solid ? v_dest.z : tr.vecEndPos.z;
      }
   }

   for (int edge = 0; edge + 1 < num_floors; edge++)
   {
      if (floors[edge].z - floors[edge + 1].z <= 45.0f)
         continue;

      // bot jumps, unless way goes down a high ledge (see BotJumpHurtsAtEdge)
      const float end_floor = floors[num_floors - 1].z;
      const float up_speed = (floors[edge].z - end_floor > JumpSafeHeight(gravity) && floors[edge + 1].z >= end_floor - 18.0f) ? 0.0f : JUMP_UP_SPEED;

      // it goes forward during the fall, and can land on something before the bottom or hit a wall
      int land = edge + 1;
      while (land + 1 < num_floors)
      {
         float time = (floors[land + 1].distance - floors[edge].distance) / speed;
         float height = floors[edge].z + up_speed * time - 0.5f * gravity * time * time;
         if (height <= floors[land].z || height < floors[land + 1].z - 18.0f)
            break;
         land++;
      }

      const float fall_height = floors[edge].z - floors[land].z;

      // bot does not touch the places that it goes over
      edge = land - 1;

      if (up_speed * up_speed + 2.0f * gravity * fall_height <= FALL_HURT_SPEED * FALL_HURT_SPEED)
         continue;

      Vector v_feet = v_src + v_way * (floors[land].distance / MAX(distance, 0.001f));
      v_feet.z = floors[land].z - ((hull == head_hull) ? 17.0f : 35.0f);
      if (POINT_CONTENTS(v_feet) != CONTENTS_WATER)
         return TRUE;
   }

   return FALSE;
}


// Does bot get hurt by falling on this path? Teleport stops the fall.
qboolean WaypointPathHurts(int src, int dst, float gravity)
{
   if ((waypoints[src].flags & W_FL_TELEPORT) || (waypoints[dst].flags & (W_FL_LIFT_END | W_FL_TELEPORT)))
      return FALSE;

   return WaypointFallHurts(waypoints[src].origin, waypoints[dst].origin, GetReachableFlags(src, dst), gravity);
}


// Does a standing train block this path?
qboolean WaypointPathIsBlocked(int src, int dst)
{
   if (waypoints[src].flags & W_FL_TELEPORT)
      return FALSE;

   return WaypointIsTrainOnWay(waypoints[src].origin, waypoints[dst].origin, WaypointHull(waypoints[src].flags | waypoints[dst].flags));
}


// find the nearest reachable waypoint, one where the fall hurts only when there are no others
int WaypointFindReachable(edict_t *pEntity, float range)
{
   int min_index = -1, min_hurting_index = -1;
   float min_distance = 99999.0f, min_hurting_distance = 99999.0f;
   const float gravity = MAX(CVAR_GET_FLOAT("sv_gravity"), 1.0f);

   for (int i = 0; i < num_waypoints; i++)
   {
      if (waypoints[i].flags & (W_FL_DELETED | W_FL_AIMING | W_FL_TELEPORT))
         continue;  // skip any deleted & aiming waypoints

      float distance = (waypoints[i].origin - pEntity->v.origin).Length();

      if (distance > range || distance >= min_distance)
         continue;

      // if waypoint is visible from current position (even behind head)...
      TraceResult tr;
      UTIL_TraceMove( pEntity->v.origin + pEntity->v.view_ofs, waypoints[i].origin,
                      ignore_monsters, pEntity->v.pContainingEntity, &tr );

      const int flags = GetReachableFlags(pEntity, i);
      if (tr.flFraction <= 0.999999f || WaypointIsUnusable(i) || !WaypointReachable(pEntity->v.origin, waypoints[i].origin, flags))
         continue;

      if (!WaypointFallHurts(pEntity->v.origin, waypoints[i].origin, flags, gravity))
      {
         min_index = i;
         min_distance = distance;
      }
      else if (distance < min_hurting_distance)
      {
         min_hurting_index = i;
         min_hurting_distance = distance;
      }
   }

   return (min_index != -1) ? min_index : min_hurting_index;
}


#if _DEBUG
void WaypointPrintInfo(edict_t *pEntity)
{
   char msg[80];
   int index;
   int flags;

   // find the nearest waypoint...
   index = WaypointFindNearestWithout(W_FL_DELETED | W_FL_AIMING, 50.0f, pEntity->v.origin, pEntity->v.view_ofs, pEntity, 50.0f, FALSE);

   if (index == -1)
      return;

   safevoid_snprintf(msg, sizeof(msg), "Waypoint %d of %d total\n", index, num_waypoints);
   ClientPrint(pEntity, HUD_PRINTNOTIFY, msg);

   flags = waypoints[index].flags;

   if (flags & W_FL_LIFT_START)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "This waypoint is start of lift\n");

   if (flags & W_FL_LIFT_END)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "This waypoint is end of lift\n");

   if (flags & W_FL_TELEPORT)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "This waypoint is in teleport\n");

   if (flags & W_FL_LADDER)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "This waypoint is on a ladder\n");

   if (flags & W_FL_HEALTH)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "There is health near this waypoint\n");

   if (flags & W_FL_ARMOR)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "There is armor near this waypoint\n");

   if (flags & W_FL_AMMO)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "There is ammo near this waypoint\n");

   if (flags & W_FL_WEAPON)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "There is a weapon near this waypoint\n");

   if (flags & W_FL_JUMP)
      ClientPrint(pEntity, HUD_PRINTNOTIFY, "Bot will jump here\n");

//   if (flags & W_FL_SNIPER)
//      ClientPrint(pEntity, HUD_PRINTNOTIFY, "This is a sniper waypoint\n");
}
#endif


// Search all waypoints for nearest reachable one. Also finds one-path waypoint
// candidate via onepath_wpt ref. Returns min_distance.
static float WaypointAutowayFindNearest(int idx, edict_t *pEntity, float target_distance, int &onepath_wpt)
{
   float min_distance = 99999.0f;
   onepath_wpt = -1;

   for (int i=0; i < num_waypoints; i++)
   {
      if (waypoints[i].flags & (W_FL_DELETED|W_FL_AIMING|W_FL_LIFT_END|W_FL_TELEPORT))
         continue;

      if (!WaypointReachable(pEntity->v.origin, waypoints[i].origin, GetReachableFlags(pEntity, i)))
         continue;

      float distance = (waypoints[i].origin - pEntity->v.origin).Length();
      if (distance < min_distance)
      {
         min_distance = distance;
      }

      // special code that does linking of two waypoints that are unreachable to each other
      // and are reachable to this location. Other end is waypoint with one or none path.
      if(distance < target_distance && distance >= 64.0f && onepath_wpt == -1 && i != players[idx].last_waypoint && WaypointNumberOfPaths(i) <= 1)
      {
         onepath_wpt = i;
      }
   }

   return min_distance;
}


// Check if two isolated waypoints can be bridged through current position.
// Returns TRUE if waypoint added.
static qboolean WaypointAutowayCheckBridge(int idx, edict_t *pEntity, float target_distance, int onepath_wpt)
{
   for (int i=0; i < num_waypoints; i++)
   {
      if (waypoints[i].flags & (W_FL_DELETED|W_FL_AIMING|W_FL_LIFT_END|W_FL_TELEPORT))
         continue;

      // distance between isn't too much
      if ((waypoints[i].origin - waypoints[onepath_wpt].origin).Length() >= 350.0f)
         continue;

      // need to be reachable to current player location
      if (!WaypointReachable(pEntity->v.origin, waypoints[i].origin, GetReachableFlags(pEntity, i)))
         continue;

      // waypoints are unreachable to each other
      if (!WaypointReachable(waypoints[i].origin, waypoints[onepath_wpt].origin, GetReachableFlags(onepath_wpt, i)))
      {
         WaypointAdd(pEntity);
         WaypointAddBlock(pEntity->v.origin);
         return TRUE;
      }
   }

   return FALSE;
}


// Check for long routes that can be shortcut by a new waypoint.
// Returns TRUE if waypoint added.
static qboolean WaypointAutowayCheckPathCut(edict_t *pEntity)
{
   for (int i=0; i < num_waypoints; i++)
   {
      if (waypoints[i].flags & (W_FL_DELETED|W_FL_AIMING|W_FL_LIFT_END|W_FL_TELEPORT))
         continue;

      if((waypoints[i].origin - pEntity->v.origin).Length() < 64.0f)
         continue;

      // need to be reachable to current player location
      if (!WaypointReachable(pEntity->v.origin, waypoints[i].origin, GetReachableFlags(pEntity, i)) ||
          !WaypointReachable(waypoints[i].origin, pEntity->v.origin, GetReachableFlags(i, pEntity)))
         continue;

      for (int k=0; k < num_waypoints; k++)
      {
         if (waypoints[k].flags & (W_FL_DELETED|W_FL_AIMING|W_FL_LIFT_END|W_FL_TELEPORT))
            continue;

         if((waypoints[k].origin - pEntity->v.origin).Length() < 64.0f)
            continue;

         // valid?
         if (!WaypointIsRouteValid(i, k))
            continue;

         // is it long route?
         if (WaypointDistanceFromTo(i, k) < 1600.0f)
            continue;

         // need to be reachable to current player location
         if (!WaypointReachable(pEntity->v.origin, waypoints[k].origin, GetReachableFlags(pEntity, k)) ||
             !WaypointReachable(waypoints[k].origin, pEntity->v.origin, GetReachableFlags(k, pEntity)))
            continue;

         WaypointAdd(pEntity);
         WaypointAddBlock(pEntity->v.origin);
         return TRUE;
      }
   }

   return FALSE;
}


// Connect ladder with the floor where player gets on or off the ladder.
static void WaypointAutowayLadder(int idx, edict_t *pEntity)
{
   player_t &player = players[idx];
   qboolean on_ladder = (pEntity->v.movetype == MOVETYPE_FLY);

   if (!on_ladder && !(pEntity->v.flags & FL_ONGROUND))
      return;

   // origin of ducking player is lower
   if (pEntity->v.flags & FL_DUCKING)
   {
      player.was_on_ladder = on_ladder;
      player.f_ladder_check_time = -1.0f;
      return;
   }

   if (on_ladder != player.was_on_ladder && player.f_ladder_check_time + 0.5f > gpGlobals->time)
   {
      const Vector &v_ladder = on_ladder ? pEntity->v.origin : player.v_ladder_check_origin;
      const Vector &v_floor = on_ladder ? player.v_ladder_check_origin : pEntity->v.origin;

      // no link when player fell or jumped off
      if ((v_ladder - v_floor).Length() <= LADDER_SPACING && fabs(v_ladder.z - v_floor.z) <= 45.0f)
      {
         if (SwimHullClear(v_ladder, v_ladder - Vector(0, 0, 40), human_hull))
         {
            if (WaypointLinkLadder(v_ladder, v_floor, 0))
               g_waypoint_updated = TRUE;
         }
         else
         {
            // foot of the ladder is reachable from the floor around it, higher waypoints are not
            Vector v_foot(v_ladder.x, v_ladder.y, v_floor.z);

            if (WaypointFindLadder(v_foot, 14.0f) == -1 && WaypointAddAt(v_foot, W_FL_LADDER, -1) != -1)
               g_waypoint_updated = TRUE;
         }
      }
   }

   player.was_on_ladder = on_ladder;
   player.v_ladder_check_origin = pEntity->v.origin;
   player.f_ladder_check_time = gpGlobals->time;
}


static void WaypointAutowaypointing(int idx, edict_t *pEntity)
{
   float distance;

   // only if on ground or on ladder or under water
   if((pEntity->v.flags & FL_ONGROUND) != FL_ONGROUND && pEntity->v.movetype != MOVETYPE_FLY && pEntity->v.waterlevel == 0)
      return;

   // on moving platform or train? Speed of func_tracktrain is zero when it stands and negative when it goes backwards
   if(!FNullEnt(pEntity->v.groundentity) && (pEntity->v.groundentity->v.speed > 0.0f || pEntity->v.groundentity->v.avelocity != Vector(0, 0, 0) ||
      FIsClassname(pEntity->v.groundentity, "func_tracktrain")))
      return;

   // moving with grapple (op4)
   if(pEntity->v.movetype == MOVETYPE_FLY && pEntity->v.flags & FL_IMMUNE_LAVA)
      return;

   WaypointAutowayLadder(idx, pEntity);

   // more waypoints on ladders
   float target_distance = (pEntity->v.movetype == MOVETYPE_FLY) ? 65.0f : 200.0f;

   // find the distance from the last used waypoint
   if(players[idx].last_waypoint == -1)
      distance = 99999.0f;
   else
      distance = (waypoints[players[idx].last_waypoint].origin - pEntity->v.origin).Length();

   if (distance < target_distance)
      return;

   int onepath_wpt;
   float min_distance = WaypointAutowayFindNearest(idx, pEntity, target_distance, onepath_wpt);

   // make sure nearest waypoint is far enough away...
   if (min_distance >= target_distance)
   {
      WaypointAdd(pEntity);
      WaypointAddBlock(pEntity->v.origin);
      return;
   }

   if(onepath_wpt != -1 && min_distance >= 64.0f)
   {
      if(WaypointAutowayCheckBridge(idx, pEntity, target_distance, onepath_wpt))
         return;
   }

   // checking index 0 twice -> is matrix initialized?
   // make sure we are not too close to resently added route/path-cutting waypoint
   if(WaypointIsRouteValid(0, 0) && !WaypointInBlockRadius(pEntity->v.origin))
   {
      // check waypoints around this area, then add waypoint if route between waypoints is more than 1000.0 units
      WaypointAutowayCheckPathCut(pEntity);
   }
}


void WaypointThink(edict_t *pEntity)
{
   float distance, min_distance;
   Vector start, end;
   int i, idx, index=0;

   idx = ENTINDEX(pEntity) - 1;
   if(idx < 0 || idx >= gpGlobals->maxClients)
      return;

   // is auto waypoint on?
   // is player on ground, underwater or ladder?
   if(g_auto_waypoint)
   {
      WaypointAutowaypointing(idx, pEntity);
   }

   min_distance = 99999.0f;

   if (g_waypoint_on)  // display the waypoints if turned on...
   {
      for (i=0; i < num_waypoints; i++)
      {
         if (waypoints[i].flags & (W_FL_DELETED|W_FL_AIMING))
            continue;

         distance = (waypoints[i].origin - pEntity->v.origin).Length();

         if (distance < 500.0f)
         {
            if (distance < min_distance)
            {
               index = i; // store index of nearest waypoint
               min_distance = distance;
            }

            if ((wp_display_time[i] + 1.0) < gpGlobals->time)
            {
               if (waypoints[i].flags & W_FL_CROUCH)
               {
                  start = waypoints[i].origin - Vector(0, 0, 17);
                  end = start + Vector(0, 0, 34);
               }
               else if (waypoints[i].flags & W_FL_AIMING)
               {
                  start = waypoints[i].origin + Vector(0, 0, 10);
                  end = start + Vector(0, 0, 14);
               }
               else
               {
                  start = waypoints[i].origin - Vector(0, 0, 34);
                  end = start + Vector(0, 0, 68);
               }

               if(waypoints[i].flags & W_FL_CROUCH)
               {
                  // draw a yellow waypoint
                  WaypointDrawBeam(pEntity, start, end, 30, 0, 250, 250, 0, 250, 5);
               }
               else if(waypoints[i].flags & W_FL_LADDER)
               {
                  // draw a purple waypoint
                  WaypointDrawBeam(pEntity, start, end, 30, 0, 250, 0, 250, 250, 5);
               }
               else if(waypoints[i].flags & W_FL_TELEPORT)
               {
                  // draw a white waypoint
                  WaypointDrawBeam(pEntity, start, end, 30, 0, 255, 255, 255, 250, 5);
               }
               else if(waypoints[i].flags & W_FL_LIFT_START)
               {
                  // draw a red waypoint
                  WaypointDrawBeam(pEntity, start, end, 30, 0, 255, 0, 0, 250, 5);
               }
               else if(waypoints[i].flags & W_FL_LIFT_END)
               {
                  // draw a green waypoint
                  WaypointDrawBeam(pEntity, start, end, 30, 0, 0, 255, 0, 250, 5);
               }
               else
               {
                  // draw a blue waypoint
                  WaypointDrawBeam(pEntity, start, end, 30, 0, 0, 0, 255, 250, 5);
               }

               wp_display_time[i] = gpGlobals->time;
            }
         }
      }

      // check if path waypointing is on...
      if (g_path_waypoint)
      {
         // check if player is close enough to a waypoint and time to draw path...
         if ((min_distance <= 50.0f) && (f_path_time <= gpGlobals->time))
         {
            f_path_time = gpGlobals->time + 1.0;

            PATH &p = paths[index];

            for(i = 0; i < p.last_idx_used; i++)
            {
               if (p.index[i] != -1)
               {
                  Vector v_src = waypoints[index].origin;
                  Vector v_dest = waypoints[p.index[i]].origin;

                  // draw a white line to this index's waypoint
                  WaypointDrawBeam(pEntity, v_src, v_dest, 10, 2, 250, 250, 250, 200, 10);
               }
            }

            JumpLinksShow(pEntity, index);
         }
      }
   }
}


static void WaypointSaveFloydsMatrix(unsigned short *shortest_path, unsigned short *from_to)
{
   char filename[256];
   char mapname[64];
   int num_items;
   gzFile bfp;
   int array_size;

   array_size = route_num_waypoints * route_num_waypoints;

   //
   safevoid_snprintf(mapname, sizeof(mapname), "%s.matrix", STRING(gpGlobals->mapname));

   UTIL_BuildFileName_N(filename, sizeof(filename), "addons/jk_botti/waypoints", mapname);

   bfp = gzopen(filename, "wb6");

   if (bfp != NULL)
   {
      num_items = gzwrite(bfp, WAYPOINT_MATRIX_HEADER, 16);
      if (num_items != 16)
      {
         // if couldn't write enough data, close file and delete it
         gzclose(bfp);
         unlink(filename);

         UTIL_ConsolePrintf("[matrix save] - Error writing waypoint matrix (code: %d)!\n", 1);
      }
      else
      {
         num_items = gzwrite(bfp, shortest_path, sizeof(unsigned short) * array_size) / sizeof(unsigned short);

         if (num_items != array_size)
         {
            // if couldn't write enough data, close file and delete it
            gzclose(bfp);
            unlink(filename);

            UTIL_ConsolePrintf("[matrix save] - Error writing waypoint matrix (code: %d)!\n", 2);
         }
         else
         {
            num_items = gzwrite(bfp, "jkbotti_matrixB\0", 16);
            if (num_items != 16)
            {
               // if couldn't write enough data, close file and delete it
               gzclose(bfp);
               unlink(filename);

               UTIL_ConsolePrintf("[matrix save] - Error writing waypoint matrix (code: %d)!\n", 3);
            }
            else
            {
               num_items = gzwrite(bfp, from_to, sizeof(unsigned short) * array_size) / sizeof(unsigned short);

               gzclose(bfp);

               if (num_items != array_size)
               {
                  // if couldn't write enough data, delete file
                  unlink(filename);

                  UTIL_ConsolePrintf("[matrix save] - Error writing waypoint matrix (code: %d)!\n", 4);
               }
               else
               {
                  UTIL_ConsolePrintf("[matrix save] Waypoint matrix '%s' saved.\n", filename);
               }
            }
         }
      }
   }
   else
   {
      UTIL_ConsolePrintf("[matrix save] - Error writing waypoint matrix (code: %d)!\n", 0);
   }
}


void WaypointSaveFloydsMatrix(void)
{
   // matrix file must match with the waypoint file
   if (g_waypoint_updated)
      return;

   return WaypointSaveFloydsMatrix(shortest_path, from_to);
}


static void WaypointAddFallDistances(unsigned short *shortest_path, int src)
{
   const float gravity = 800.0f;  // standard sv_gravity, as distances are saved to the matrix file
   const PATH &p = paths[src];

   for (int i = 0; i < p.last_idx_used; i++)
   {
      const int dst = p.index[i];

      // waypoints can be added while matrix is being calculated
      if (dst < 0 || dst >= (int)route_num_waypoints)
         continue;

      unsigned short &distance = shortest_path[src * route_num_waypoints + dst];

      if (distance != WAYPOINT_UNREACHABLE && WaypointPathHurts(src, dst, gravity))
         distance = MIN(distance + WAYPOINT_FALL_DISTANCE, WAYPOINT_MAX_DISTANCE);

      if (distance != WAYPOINT_UNREACHABLE && WaypointPathIsBlocked(src, dst))
         distance = MIN(distance + WAYPOINT_TRAIN_DISTANCE, WAYPOINT_MAX_DISTANCE);
   }
}


static struct {
   int state;
   unsigned int x, y;
} slow_floyds = {-1,0,0};

static void WaypointSlowFloydsStop(void)
{
   slow_floyds.state = -1;
}

int WaypointSlowFloydsState(void)
{
   return(slow_floyds.state);
}

static_assert(WAYPOINT_UNREACHABLE == USHRT_MAX && WAYPOINT_MAX_DISTANCE == WAYPOINT_UNREACHABLE - 1,
              "WaypointFloydsRow calculates with these values");

// Use routes through middle waypoint where they are shorter. Rows of source and middle have to be different, and
// middle reachable from source.
// Compilers use SIMD only when loop has 16-bit values, no branches and all loads before the comparisons.
// Not inlined, as caller is compiled without the attribute.
static VECTORIZE_LOOPS __attribute__((noinline))
void WaypointFloydsRow(unsigned short * __restrict src_distances, unsigned short * __restrict src_next,
                       const unsigned short * __restrict middle_distances,
                       const unsigned short to_middle, const unsigned short next, const int count)
{
   const unsigned short max_from_middle = WAYPOINT_MAX_DISTANCE - to_middle;

   for (int i = 0; i < count; i++)
   {
      const unsigned short from_middle = middle_distances[i];
      const unsigned short old_distance = src_distances[i];
      const unsigned short old_next = src_next[i];

      // unreachable: max_from_middle + to_middle + 1 is WAYPOINT_UNREACHABLE
      const unsigned short distance = MIN(from_middle, max_from_middle) + to_middle + (from_middle == WAYPOINT_UNREACHABLE);
      const unsigned short new_distance = MIN(distance, old_distance);

      src_next[i] = (new_distance == old_distance) ? old_next : next;
      src_distances[i] = new_distance;
   }
}

static int WaypointSlowFloyds(unsigned short *shortest_path, unsigned short *from_to)
{
   unsigned int x, y, z;

   if(slow_floyds.state == -1)
      return -1;

   if(slow_floyds.state == 0)
   {
      // the begining
      wp_matrix_initialized = FALSE;
      slow_floyds.x = 0;
      slow_floyds.y = 0;

      slow_floyds.state = 2;

      for (y=0; y < route_num_waypoints; y++)
      {
         for (z=0; z < route_num_waypoints; z++)
         {
            from_to[y * route_num_waypoints + z] = z;
         }
      }

      return 1;
   }

   if(slow_floyds.state == 2)
   {
      // game moves trains to their first stop after the map has started
      if(gpGlobals->time < 2.0f && !FNullEnt(UTIL_FindEntityByClassname(NULL, "func_tracktrain")))
         return 0;

      // Not done when map is loaded, as floors made of entities do not exist then.
      if(slow_floyds.y < route_num_waypoints)
         WaypointAddFallDistances(shortest_path, slow_floyds.y++);
      else
      {
         slow_floyds.y = 0;
         slow_floyds.state = 1;
      }

      return 1;
   }

   if(slow_floyds.state == 1)
   {
      // middle, the slowest part. One pass is enough, as distances are never negative.
      for (int max_count = 50; max_count > 0 && slow_floyds.x < route_num_waypoints; max_count--)
      {
         x = slow_floyds.x;
         y = slow_floyds.y;

         const unsigned short to_middle = shortest_path[y * route_num_waypoints + x];

         if (x != y && to_middle != WAYPOINT_UNREACHABLE)
            WaypointFloydsRow(&shortest_path[y * route_num_waypoints], &from_to[y * route_num_waypoints],
                              &shortest_path[x * route_num_waypoints],
                              to_middle, from_to[y * route_num_waypoints + x], route_num_waypoints);

         if (++slow_floyds.y >= route_num_waypoints)
         {
            slow_floyds.y = 0;
            slow_floyds.x++;
         }
      }

      if (slow_floyds.x < route_num_waypoints)
         return 1;

      // we have hit the end
      slow_floyds.state = -1;

      for (x=0; x < route_num_waypoints; x++)
      {
         for (y=0; y < route_num_waypoints; y++)
            if (shortest_path[x * route_num_waypoints + y] == WAYPOINT_UNREACHABLE)
               from_to[x * route_num_waypoints + y] = WAYPOINT_UNREACHABLE;
      }

      // matrix file must match with the waypoint file
      wp_matrix_initialized = TRUE;
      wp_matrix_save_on_mapend = !g_waypoint_repaired;

      UTIL_ConsolePrintf("[matrix calc] - waypoint path calculations complete!\n");

      return -1;
   }

   slow_floyds.state = -1;
   return -1;
}


// -1: done, 0: nothing to do in this frame, 1: call again
int WaypointSlowFloyds(void)
{
   return WaypointSlowFloyds(shortest_path, from_to);
}


// Try loading .matrix file: check timestamps, validate headers, read data.
// Returns TRUE if loaded successfully.
static qboolean WaypointRouteInitLoadCached(qboolean ForceRebuild, unsigned int array_size)
{
   char filename2[256];
   char mapname[64];

   safevoid_snprintf(mapname, sizeof(mapname), "%s.matrix", STRING(gpGlobals->mapname));
   UTIL_BuildFileName_N(filename2, sizeof(filename2), "addons/jk_botti/waypoints", mapname);

   // does the ".matrix" file exist?
   if (ForceRebuild || access(filename2, 0) != 0)
      return FALSE;

   char filename[256];
   safevoid_snprintf(mapname, sizeof(mapname), "%s.wpt", STRING(gpGlobals->mapname));
   UTIL_BuildFileName_N(filename, sizeof(filename), "addons/jk_botti/waypoints", mapname);

   int file1 = open(filename, O_RDONLY);
   int file2 = open(filename2, O_RDONLY);

   if (file1 < 0 || file2 < 0)
   {
      if (file1 >= 0) close(file1);
      if (file2 >= 0) close(file2);
      return FALSE;
   }

   struct stat stat1, stat2;
   fstat(file1, &stat1);
   fstat(file2, &stat2);

   close(file1);
   close(file2);

   if (stat1.st_mtime > stat2.st_mtime)  // is ".wpt" newer than ".matrix" file?
   {
      UTIL_ConsolePrintf("[matrix load] - Waypoint file is newer than matrix file, recalculating...\n");
      return FALSE;
   }

   UTIL_ConsolePrintf("[matrix load] - loading jk_botti waypoint path matrix\n");

   shortest_path = waypoint_matrix_mem_array_shortest_path;
   memset(shortest_path, 0, sizeof(unsigned short) * array_size);

   from_to = waypoint_matrix_mem_array_from_to_array;
   memset(from_to, 0, sizeof(unsigned short) * array_size);

   gzFile bfp = gzopen(filename2, "rb");

   if (bfp != NULL)
   {
      char header[16];
      unsigned int num_items;

      // read first header, 16 bytes
      num_items = gzread(bfp, header, 16);
      if(num_items != 16 || memcmp(header, WAYPOINT_MATRIX_HEADER, 16) != 0)
      {
         // if couldn't read enough data
         UTIL_ConsolePrintf("[matrix load] - error reading first matrix file header, recalculating...\n");

         shortest_path = NULL;
         from_to = NULL;
      }
      else
      {
         num_items = gzread(bfp, shortest_path, sizeof(unsigned short) * array_size) / sizeof(unsigned short);

         if (num_items != array_size)
         {
            // if couldn't read enough data
            UTIL_ConsolePrintf("[matrix load] - error reading enough path items, recalculating...\n");

            shortest_path = NULL;
            from_to = NULL;
         }
         else
         {
            // first try read header 'jkbotti_matrixB\0', 16 bytes
            num_items = gzread(bfp, header, 16);
            if(num_items != 16 || memcmp(header, "jkbotti_matrixB\0", 16) != 0)
            {
               // if couldn't read enough data
               UTIL_ConsolePrintf("[matrix load] - error reading second matrix file header, recalculating...\n");

               shortest_path = NULL;
               from_to = NULL;
            }
            else
            {
               num_items = gzread(bfp, from_to, sizeof(unsigned short) * array_size) / sizeof(unsigned short);

               if (num_items != array_size)
               {
                  // if couldn't read enough data
                  UTIL_ConsolePrintf("[matrix load] - error reading enough path items, recalculating...\n");

                  shortest_path = NULL;
                  from_to = NULL;
               }
               else
               {
                  wp_matrix_initialized = TRUE;
                  wp_matrix_save_on_mapend = FALSE;
               }
            }
         }
      }

      gzclose(bfp);
   }
   else
   {
      UTIL_ConsolePrintf("[matrix load] - Error reading waypoint paths!\n");

      shortest_path = NULL;
      from_to = NULL;
   }

   return (shortest_path != NULL) ? TRUE : FALSE;
}


// Initialize shortest_path from WAYPOINT_UNREACHABLE, zero diagonal, populate from waypoint paths.
static void WaypointRouteInitBuildDirectPaths(unsigned int array_size)
{
   unsigned int index, row;
   int i, offset;
   float distance;

   UTIL_ConsolePrintf("[matrix calc] - calculating jk_botti waypoint path matrix\n");

   shortest_path = waypoint_matrix_mem_array_shortest_path;
   memset(shortest_path, 0, sizeof(unsigned short) * array_size);

   from_to = waypoint_matrix_mem_array_from_to_array;
   memset(from_to, 0, sizeof(unsigned short) * array_size);

   unsigned short *pShortestPath = shortest_path;

   for (index=0; index < array_size; index++)
      pShortestPath[index] = WAYPOINT_UNREACHABLE;

   for (index=0; index < route_num_waypoints; index++)
      pShortestPath[index * route_num_waypoints + index] = 0;  // zero diagonal

   for (row=0; row < route_num_waypoints; row++)
   {
      PATH &p = paths[row];

      for(i = 0; i < p.last_idx_used; i++)
      {
         if(p.index[i] == -1)
            continue;

         index = p.index[i];

         distance = (waypoints[row].origin - waypoints[index].origin).Length();

         if (waypoints[row].flags & W_FL_TELEPORT)
            distance = 1.0f;

         if(waypoints[row].flags & W_FL_DELETED || waypoints[index].flags & W_FL_DELETED)
            UTIL_ConsolePrintf("[matrix calc] - ERROR: Path to deleted waypoint detected.\n");

         if (distance > WAYPOINT_MAX_DISTANCE)
            distance = WAYPOINT_MAX_DISTANCE;

         if (!(waypoints[row].flags & W_FL_LIFT_START && waypoints[index].flags & W_FL_LIFT_END) && distance > REACHABLE_RANGE)
         {
            UTIL_ConsolePrintf("[matrix calc] - Waypoint path distance %4.1f > %4.1f at from %d to %d:\n", distance, (float)REACHABLE_RANGE, row, index);
         }
         else
         {
            offset = row * route_num_waypoints + index;
            pShortestPath[offset] = (unsigned short)distance;
         }
      }
   }
}


static void WaypointRouteInit(qboolean ForceRebuild)
{
   WaypointSlowFloydsStop();
   JumpLinksReset();
   CampSpotsReset();

   wp_matrix_initialized = FALSE;
   wp_matrix_save_on_mapend = FALSE;

   if (num_waypoints == 0)
      return;

   // save number of current waypoints in case waypoints get added later
   route_num_waypoints = num_waypoints;
   unsigned int array_size = route_num_waypoints * route_num_waypoints;

   JKASSERT(array_size > MAX_WAYPOINT_MATRIX);

   if (!WaypointRouteInitLoadCached(ForceRebuild, array_size))
   {
      WaypointRouteInitBuildDirectPaths(array_size);

      // Initialize run of Floyd's Algorithm to generate the from_to matrix...
      wp_matrix_save_on_mapend = FALSE;
      wp_matrix_initialized = FALSE;

      // activate state machine
      slow_floyds.state = 0;
   }
}


int WaypointRouteFromTo(int src, int dest)
{
   // new waypoints come effective on mapchange
   if(!WaypointIsRouteValid(src, dest))
      return WAYPOINT_UNREACHABLE;

   return (int)from_to[src * route_num_waypoints + dest];
}


float WaypointDistanceFromTo(int src, int dest)
{
   // new waypoints come effective on mapchange
   if(!WaypointIsRouteValid(src, dest))
      return (float)WAYPOINT_MAX_DISTANCE;

   return (float)(shortest_path[src * route_num_waypoints + dest]);
}
