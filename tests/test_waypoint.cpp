//
// JK_Botti - unit tests for waypoint.cpp
//
// test_waypoint.cpp
//
// Uses the #include-the-.cpp approach to access static functions directly.
//

#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>

// waypoint.cpp declares: extern int m_spriteTexture;
// engine_mock.cpp provides it (non-weak), so we don't re-define it here.

// Include the source file under test (brings in all its headers + static functions)
#include "../waypoint.cpp"

// Test infrastructure
#include "engine_mock.h"
#include "box_world.h"
#include "test_common.h"

static int jump_links_reset_count = 0, camp_spots_reset_count = 0;
void JumpLinksReset(void) { jump_links_reset_count++; }

static int jump_links_shown = -1;
void JumpLinksShow(edict_t *, int waypoint) { jump_links_shown = waypoint; }
void CampSpotsReset(void) { camp_spots_reset_count++; }

// ============================================================
// Test helpers
// ============================================================

static void reset_waypoint_state(void)
{
   mock_reset();
   InitWeaponSelect(SUBMOD_HLDM);
   WaypointInit();
   g_waypoint_on = FALSE;
   g_path_waypoint = FALSE;
   g_waypoint_paths = FALSE;
   g_auto_waypoint = TRUE;
   g_path_waypoint_enable = TRUE;
   g_waypoint_updated = FALSE;
   g_waypoint_testing = FALSE;
   f_path_time = 0.0;
   g_lifts_added = 0;
   wp_matrix_save_on_mapend = FALSE;
   num_spawnpoints = 0;
   memset(spawnpoints, 0, sizeof(spawnpoints));
   fast_random_seed(42);
}

static void setup_waypoint(int index, Vector origin, int flags, int itemflags)
{
   waypoints[index].origin = origin;
   waypoints[index].flags = flags;
   waypoints[index].itemflags = itemflags;
   if (index >= num_waypoints)
      num_waypoints = index + 1;
}

static void setup_path(short int from, short int to)
{
   WaypointAddPath(from, to);
}

static qboolean mock_ride_down = TRUE;
qboolean LiftCanRideDown(edict_t *) { return mock_ride_down; }

static edict_t *setup_entity(const char *classname, Vector origin)
{
   edict_t *e = mock_alloc_edict();
   if (!e) return NULL;
   mock_set_classname(e, classname);
   e->v.origin = origin;
   return e;
}

static void setup_route_matrix(unsigned int num_wpts)
{
   route_num_waypoints = num_wpts;
   shortest_path = waypoint_matrix_mem_array_shortest_path;
   from_to = waypoint_matrix_mem_array_from_to_array;

   unsigned int array_size = num_wpts * num_wpts;
   for (unsigned int i = 0; i < array_size; i++)
   {
      shortest_path[i] = WAYPOINT_UNREACHABLE;
      from_to[i] = WAYPOINT_UNREACHABLE;
   }
   // zero diagonal
   for (unsigned int i = 0; i < num_wpts; i++)
   {
      shortest_path[i * num_wpts + i] = 0;
      from_to[i * num_wpts + i] = i;
   }

   wp_matrix_initialized = TRUE;
}

// ============================================================
// Temp file helpers for gzip save/load tests
// ============================================================

// Suppress warn_unused_result for chdir/getcwd
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-result"

static char test_tmpdir[256];
static char saved_cwd[256];
static int temp_initialized = 0;

static void init_temp_dir(void)
{
   if (!temp_initialized)
   {
      getcwd(saved_cwd, sizeof(saved_cwd));
      snprintf(test_tmpdir, sizeof(test_tmpdir), "/tmp/jk_botti_wpt_XXXXXX");
      if (!mkdtemp(test_tmpdir))
      {
         perror("mkdtemp");
         exit(1);
      }

      char path[512];
      snprintf(path, sizeof(path), "%s/valve", test_tmpdir);
      mkdir(path, 0755);
      snprintf(path, sizeof(path), "%s/valve/addons", test_tmpdir);
      mkdir(path, 0755);
      snprintf(path, sizeof(path), "%s/valve/addons/jk_botti", test_tmpdir);
      mkdir(path, 0755);
      snprintf(path, sizeof(path), "%s/valve/addons/jk_botti/waypoints", test_tmpdir);
      mkdir(path, 0755);

      temp_initialized = 1;
   }
}

static void enter_temp_dir(void)
{
   init_temp_dir();
   chdir(test_tmpdir);
}

static void leave_temp_dir(void)
{
   chdir(saved_cwd);
}

static void cleanup_temp_dir(void)
{
   if (temp_initialized)
   {
      chdir(saved_cwd);

      char path[512];
      // Remove any .wpt and .matrix files
      snprintf(path, sizeof(path), "%s/valve/addons/jk_botti/waypoints/testmap.wpt", test_tmpdir);
      unlink(path);
      snprintf(path, sizeof(path), "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      unlink(path);
      snprintf(path, sizeof(path), "%s/valve/addons/jk_botti/waypoints", test_tmpdir);
      rmdir(path);
      snprintf(path, sizeof(path), "%s/valve/addons/jk_botti", test_tmpdir);
      rmdir(path);
      snprintf(path, sizeof(path), "%s/valve/addons", test_tmpdir);
      rmdir(path);
      snprintf(path, sizeof(path), "%s/valve", test_tmpdir);
      rmdir(path);
      rmdir(test_tmpdir);

      temp_initialized = 0;
   }
}

#pragma GCC diagnostic pop

// ============================================================
// Tests: WaypointIsRouteValid
// ============================================================

static int test_WaypointIsRouteValid(void)
{
   printf("WaypointIsRouteValid:\n");

   TEST("returns FALSE when matrix not initialized");
   reset_waypoint_state();
   wp_matrix_initialized = FALSE;
   from_to = waypoint_matrix_mem_array_from_to_array;
   ASSERT_INT(WaypointIsRouteValid(0, 1), FALSE);
   PASS();

   TEST("returns FALSE when from_to is NULL");
   reset_waypoint_state();
   wp_matrix_initialized = TRUE;
   from_to = NULL;
   ASSERT_INT(WaypointIsRouteValid(0, 1), FALSE);
   PASS();

   TEST("returns FALSE when src < 0");
   reset_waypoint_state();
   setup_route_matrix(4);
   ASSERT_INT(WaypointIsRouteValid(-1, 1), FALSE);
   PASS();

   TEST("returns FALSE when dest < 0");
   reset_waypoint_state();
   setup_route_matrix(4);
   ASSERT_INT(WaypointIsRouteValid(0, -1), FALSE);
   PASS();

   TEST("returns FALSE when src >= route_num_waypoints");
   reset_waypoint_state();
   setup_route_matrix(4);
   ASSERT_INT(WaypointIsRouteValid(4, 1), FALSE);
   PASS();

   TEST("returns TRUE for valid src and dest");
   reset_waypoint_state();
   setup_route_matrix(4);
   ASSERT_INT(WaypointIsRouteValid(0, 3), TRUE);
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFree
// ============================================================

static int test_WaypointFree(void)
{
   printf("WaypointFree:\n");

   TEST("clears all path data");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   ASSERT_TRUE(paths[0].last_idx_used > 0);
   WaypointFree();
   ASSERT_INT(paths[0].last_idx_used, 0);
   ASSERT_INT(paths[1].last_idx_used, 0);
   PASS();

   TEST("handles empty paths");
   reset_waypoint_state();
   WaypointFree();
   ASSERT_INT(paths[0].last_idx_used, 0);
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointInit
// ============================================================

static int test_WaypointInit(void)
{
   printf("WaypointInit:\n");

   TEST("resets num_waypoints to 0");
   reset_waypoint_state();
   num_waypoints = 10;
   WaypointInit();
   ASSERT_INT(num_waypoints, 0);
   PASS();

   TEST("clears waypoint data");
   reset_waypoint_state();
   waypoints[0].flags = W_FL_HEALTH;
   waypoints[0].origin = Vector(100, 200, 300);
   WaypointInit();
   ASSERT_INT(waypoints[0].flags, 0);
   ASSERT_TRUE(waypoints[0].origin.x == 0.0f);
   PASS();

   TEST("clears path data");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   g_waypoint_paths = TRUE;
   WaypointInit();
   ASSERT_INT(paths[0].last_idx_used, 0);
   PASS();

   TEST("resets player waypoints to -1");
   reset_waypoint_state();
   players[0].last_waypoint = 5;
   players[31].last_waypoint = 10;
   WaypointInit();
   ASSERT_INT(players[0].last_waypoint, -1);
   ASSERT_INT(players[31].last_waypoint, -1);
   PASS();

   TEST("resets route matrix pointers");
   reset_waypoint_state();
   shortest_path = waypoint_matrix_mem_array_shortest_path;
   from_to = waypoint_matrix_mem_array_from_to_array;
   wp_matrix_initialized = TRUE;
   WaypointInit();
   ASSERT_PTR_NULL(shortest_path);
   ASSERT_PTR_NULL(from_to);
   ASSERT_INT(wp_matrix_initialized, FALSE);
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAddPath / WaypointDeletePath
// ============================================================

static int test_WaypointAddDeletePath(void)
{
   printf("WaypointAddPath / WaypointDeletePath:\n");

   TEST("add single path");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   ASSERT_INT(paths[0].last_idx_used, 1);
   ASSERT_INT(paths[0].index[0], 1);
   PASS();

   TEST("reuse deleted slot on add");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(0, 2);
   WaypointDeletePath(0, 1);
   // Now slot 0 is -1, slot 1 is 2
   setup_waypoint(3, Vector(300,0,0), 0, 0);
   setup_path(0, 3);
   // Should reuse the deleted slot[0]
   ASSERT_INT(paths[0].index[0], 3);
   ASSERT_INT(paths[0].index[1], 2);
   PASS();

   TEST("path that exists after free slot is not added again");
   reset_waypoint_state();
   for (int i = 0; i < 4; i++)
      setup_waypoint(i, Vector(100 * i, 0, 0), 0, 0);
   for (int i = 1; i < 4; i++)
      setup_path(0, i);
   WaypointDeletePath(0, 1);
   ASSERT_INT(WaypointAddPath(0, 3), FALSE);
   ASSERT_INT(WaypointNumberOfPaths(0), 2);
   ASSERT_INT(paths[0].index[0], -1);
   WaypointDeletePath(0, 2);
   ASSERT_INT(WaypointAddPath(0, 1), TRUE);
   ASSERT_INT(paths[0].index[0], 1);
   ASSERT_INT(paths[0].index[1], -1);
   ASSERT_INT(paths[0].last_idx_used, 3);
   PASS();

   TEST("skip duplicate add");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(0, 1); // duplicate
   ASSERT_INT(paths[0].last_idx_used, 1);
   PASS();

   TEST("refuse add to deleted waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_DELETED, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   ASSERT_INT(paths[0].last_idx_used, 0);
   PASS();

   TEST("refuse add from deleted waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_DELETED, 0);
   setup_path(0, 1);
   ASSERT_INT(paths[0].last_idx_used, 0);
   PASS();

   TEST("delete single path");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   WaypointDeletePath(0, 1);
   ASSERT_INT(paths[0].index[0], -1);
   PASS();

   TEST("delete non-existent path is no-op");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   WaypointDeletePath(0, 2); // 2 doesn't exist
   ASSERT_INT(paths[0].index[0], 1); // still there
   PASS();

   TEST("delete all paths (single-arg overload)");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(2, 1);
   WaypointDeletePath((short int)1); // delete all paths TO 1
   ASSERT_INT(paths[0].index[0], -1);
   ASSERT_INT(paths[2].index[0], -1);
   PASS();

   TEST("add-delete-add cycle");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   WaypointDeletePath(0, 1);
   ASSERT_INT(paths[0].index[0], -1);
   setup_path(0, 1);
   ASSERT_INT(paths[0].index[0], 1);
   PASS();

   TEST("fill to MAX_PATH_INDEX stops at limit");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   // Manually fill path slots to the limit
   paths[0].last_idx_used = MAX_PATH_INDEX;
   for (int i = 0; i < MAX_PATH_INDEX; i++)
      paths[0].index[i] = 1;
   ASSERT_INT(paths[0].last_idx_used, MAX_PATH_INDEX);
   // Trying to add a new (non-duplicate) path should be silently ignored
   setup_path(0, 2);
   ASSERT_INT(paths[0].last_idx_used, MAX_PATH_INDEX);
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFindPath
// ============================================================

static int test_WaypointFindPath(void)
{
   printf("WaypointFindPath:\n");

   TEST("no paths returns -1");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), -1);
   }
   PASS();

   TEST("iterates all paths");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(0, 2);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), 1);
      ASSERT_INT(WaypointFindPath(pi, 0), 2);
      ASSERT_INT(WaypointFindPath(pi, 0), -1);
   }
   PASS();

   TEST("skips deleted entries");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(0, 2);
   WaypointDeletePath(0, 1);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), 2);
      ASSERT_INT(WaypointFindPath(pi, 0), -1);
   }
   PASS();

   TEST("returns -1 after last path");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), 1);
      ASSERT_INT(WaypointFindPath(pi, 0), -1);
      ASSERT_INT(WaypointFindPath(pi, 0), -1); // stays at -1
   }
   PASS();

   TEST("handles out-of-bounds waypoint_index and path_index");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, -1), -1);
      ASSERT_INT(WaypointFindPath(pi, MAX_WAYPOINTS), -1);
      pi = -5;
      ASSERT_INT(WaypointFindPath(pi, 0), 1);
      paths[0].last_idx_used = MAX_PATH_INDEX + 10;
      pi = MAX_PATH_INDEX - 1;
      ASSERT_INT(WaypointFindPath(pi, 0), -1);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointNumberOfPaths / WaypointIncomingPathsCount
// ============================================================

static int test_WaypointPathCounts(void)
{
   printf("WaypointNumberOfPaths / WaypointIncomingPathsCount:\n");

   TEST("zero outgoing paths");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   ASSERT_INT(WaypointNumberOfPaths(0), 0);
   PASS();

   TEST("counts non-deleted outgoing paths");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(0, 2);
   ASSERT_INT(WaypointNumberOfPaths(0), 2);
   PASS();

   TEST("skips deleted paths in count");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(0, 2);
   WaypointDeletePath(0, 1);
   ASSERT_INT(WaypointNumberOfPaths(0), 1);
   PASS();

   TEST("zero incoming paths");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   ASSERT_INT(WaypointIncomingPathsCount(0, 0), 0);
   PASS();

   TEST("counts incoming paths");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 2);
   setup_path(1, 2);
   ASSERT_INT(WaypointIncomingPathsCount(2, 0), 2);
   PASS();

   TEST("early exit with exit_count");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_waypoint(3, Vector(300,0,0), 0, 0);
   setup_path(0, 3);
   setup_path(1, 3);
   setup_path(2, 3);
   // exit_count=1 should return as soon as >=1 is found
   ASSERT_TRUE(WaypointIncomingPathsCount(3, 1) >= 1);
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointTrim
// ============================================================

static int test_WaypointTrim(void)
{
   printf("WaypointTrim:\n");

   TEST("removes orphan waypoint (no paths in/out)");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   // 0->1 path, 2 is orphan
   setup_path(0, 1);
   WaypointTrim();
   ASSERT_TRUE(waypoints[2].flags & W_FL_DELETED);
   PASS();

   TEST("keeps waypoint with outgoing path");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   WaypointTrim();
   ASSERT_TRUE(!(waypoints[0].flags & W_FL_DELETED));
   PASS();

   TEST("keeps waypoint with incoming path");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_path(0, 1);
   WaypointTrim();
   ASSERT_TRUE(!(waypoints[1].flags & W_FL_DELETED));
   PASS();

   TEST("skips deleted, aiming, and spawnadd waypoints");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_DELETED, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_AIMING, 0);
   setup_waypoint(2, Vector(200,0,0), W_FL_SPAWNADD, 0);
   // None of these should be modified by trim
   WaypointTrim();
   // Deleted stays deleted (already was)
   ASSERT_TRUE(waypoints[0].flags & W_FL_DELETED);
   // Aiming stays aiming (not trimmed)
   ASSERT_INT(waypoints[1].flags, W_FL_AIMING);
   // SPAWNADD stays SPAWNADD (not trimmed)
   ASSERT_INT(waypoints[2].flags, W_FL_SPAWNADD);
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFindRandomGoal
// ============================================================

static int test_WaypointFindRandomGoal(void)
{
   printf("WaypointFindRandomGoal:\n");

   TEST("empty waypoints returns 0");
   reset_waypoint_state();
   {
      int out[2] = {-1, -1};
      ASSERT_INT(WaypointFindRandomGoal(out, 1, NULL, 0, 0, NULL), 0);
   }
   PASS();

   TEST("bad args: max_indexes <= 0");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   {
      int out[1] = {-1};
      ASSERT_INT(WaypointFindRandomGoal(out, 0, NULL, 0, 0, NULL), 0);
   }
   PASS();

   TEST("bad args: out_indexes NULL");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   ASSERT_INT(WaypointFindRandomGoal(NULL, 1, NULL, 0, 0, NULL), 0);
   PASS();

   TEST("matching flags filter");
   reset_waypoint_state();
   // Use non-item flags (W_FL_CROUCH, W_FL_JUMP) to avoid WaypointFindItem check
   setup_waypoint(0, Vector(0,0,0), W_FL_CROUCH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_JUMP, 0);
   setup_waypoint(2, Vector(200,0,0), W_FL_CROUCH, 0);
   {
      int out[4];
      int count = WaypointFindRandomGoal(out, 4, NULL, W_FL_CROUCH, 0, NULL);
      ASSERT_INT(count, 2);
      // Both should be crouch waypoints (0 or 2)
      ASSERT_TRUE((out[0] == 0 || out[0] == 2));
      ASSERT_TRUE((out[1] == 0 || out[1] == 2));
   }
   PASS();

   TEST("skips deleted and aiming waypoints");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_DELETED, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_AIMING, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   {
      int out[4];
      int count = WaypointFindRandomGoal(out, 4, NULL, 0, 0, NULL);
      ASSERT_INT(count, 1);
      ASSERT_INT(out[0], 2);
   }
   PASS();

   TEST("respects exclude list");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   {
      int exclude[] = {1, -1};
      int out[4];
      int count = WaypointFindRandomGoal(out, 4, NULL, 0, 0, exclude);
      ASSERT_INT(count, 2);
      ASSERT_TRUE(out[0] != 1);
      ASSERT_TRUE(out[1] != 1);
   }
   PASS();

   TEST("fewer matches than requested");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   {
      int out[4] = {-1, -1, -1, -1};
      int count = WaypointFindRandomGoal(out, 4, NULL, 0, 0, NULL);
      ASSERT_INT(count, 2); // only 2 available
      ASSERT_TRUE(out[0] >= 0);
      ASSERT_TRUE(out[1] >= 0);
   }
   PASS();

   TEST("BUG FIX: fills all out_indexes when max_indexes > 1");
   reset_waypoint_state();
   // Create 5 waypoints (more than max_indexes=3)
   for (int i = 0; i < 5; i++)
      setup_waypoint(i, Vector((float)i * 100, 0, 0), 0, 0);
   {
      int out[3] = {-99, -99, -99};
      int count = WaypointFindRandomGoal(out, 3, NULL, 0, 0, NULL);
      ASSERT_INT(count, 3);
      // All slots must be filled (not all -99 or overwriting index 0)
      ASSERT_TRUE(out[0] >= 0 && out[0] < 5);
      ASSERT_TRUE(out[1] >= 0 && out[1] < 5);
      ASSERT_TRUE(out[2] >= 0 && out[2] < 5);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFindNearestGoal
// ============================================================

static int test_WaypointFindNearestGoal(void)
{
   printf("WaypointFindNearestGoal:\n");

   TEST("empty waypoints returns -1");
   reset_waypoint_state();
   ASSERT_INT(WaypointFindNearestGoal(NULL, 0, 0, 0, NULL, 0.0f, NULL), -1);
   PASS();

   TEST("nearest by position (pv_src)");
   reset_waypoint_state();
   // Use non-item flags to avoid WaypointFindItem NULL check
   setup_waypoint(0, Vector(0,0,0), W_FL_CROUCH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   setup_waypoint(2, Vector(1000,0,0), W_FL_CROUCH, 0);
   {
      Vector src(90, 0, 0);
      int idx = WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH, 0, NULL, 0.0f, &src);
      ASSERT_INT(idx, 1); // closest to (90,0,0)
   }
   PASS();

   TEST("nearest by route distance");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   setup_waypoint(2, Vector(200,0,0), W_FL_CROUCH, 0);
   setup_route_matrix(3);
   // Set route distances: 0->1 = 500, 0->2 = 100
   shortest_path[0 * 3 + 1] = 500;
   from_to[0 * 3 + 1] = 1;
   shortest_path[0 * 3 + 2] = 100;
   from_to[0 * 3 + 2] = 2;
   {
      int idx = WaypointFindNearestGoal(NULL, 0, W_FL_CROUCH, 0, NULL, 0.0f, NULL);
      ASSERT_INT(idx, 2); // closer by route
   }
   PASS();

   TEST("flag filtering");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   setup_waypoint(2, Vector(200,0,0), W_FL_JUMP, 0);
   {
      Vector src(150, 0, 0);
      int idx = WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH, 0, NULL, 0.0f, &src);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("exclude list");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_CROUCH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   setup_waypoint(2, Vector(200,0,0), W_FL_CROUCH, 0);
   {
      Vector src(0, 0, 0);
      int exclude[] = {0, -1};
      int idx = WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH, 0, exclude, 0.0f, &src);
      ASSERT_INT(idx, 1); // 0 excluded, next closest is 1
   }
   PASS();

   TEST("no goal when route distances are not known");
   reset_waypoint_state();
   for (int i = 0; i < 3; i++)
      setup_waypoint(i, Vector(100 * i, 0, 0), W_FL_CROUCH, 0);
   ASSERT_INT(WaypointFindNearestGoal(NULL, 0, W_FL_CROUCH, 0, NULL, 0.0f, NULL), -1);
   setup_route_matrix(2);
   shortest_path[1] = WAYPOINT_MAX_DISTANCE;
   ASSERT_INT(WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH, 0, NULL, 0.0f, NULL), -1);
   ASSERT_INT(WaypointFindNearestGoal(NULL, 2, W_FL_CROUCH, 0, NULL, 0.0f, NULL), -1);
   ASSERT_INT(WaypointFindNearestGoal(NULL, 1, W_FL_CROUCH, 0, NULL, 0.0f, NULL), -1);
   ASSERT_INT(WaypointFindNearestGoal(NULL, 0, W_FL_CROUCH, 0, NULL, 0.0f, NULL), 1);
   PASS();

   TEST("skips src waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_CROUCH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   setup_route_matrix(2);
   shortest_path[0 * 2 + 1] = 100;
   from_to[0 * 2 + 1] = 1;
   {
      int idx = WaypointFindNearestGoal(NULL, 0, W_FL_CROUCH, 0, NULL, 0.0f, NULL);
      ASSERT_INT(idx, 1); // src=0 is skipped
   }
   PASS();

   TEST("range limit");
   reset_waypoint_state();
   setup_waypoint(0, Vector(-500,0,0), W_FL_CROUCH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   setup_waypoint(2, Vector(1000,0,0), W_FL_CROUCH, 0);
   {
      Vector src(0, 0, 0);
      // range=200: wp0 at 500 -> skip, wp1 at 100 -> match, wp2 at 1000 -> skip
      int idx = WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH, 0, NULL, 200.0f, &src);
      ASSERT_INT(idx, 1);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointRouteMatrix (RouteFromTo, DistanceFromTo, FindRunawayPath, SlowFloyds)
// ============================================================

static int test_WaypointRouteMatrix(void)
{
   printf("WaypointRouteMatrix:\n");

   TEST("RouteFromTo uninit returns WAYPOINT_UNREACHABLE");
   reset_waypoint_state();
   ASSERT_INT(WaypointRouteFromTo(0, 1), WAYPOINT_UNREACHABLE);
   PASS();

   TEST("RouteFromTo returns correct next hop");
   reset_waypoint_state();
   setup_route_matrix(3);
   from_to[0 * 3 + 2] = 1; // next hop from 0 to 2 is via 1
   ASSERT_INT(WaypointRouteFromTo(0, 2), 1);
   PASS();

   TEST("RouteFromTo out-of-range returns WAYPOINT_UNREACHABLE");
   reset_waypoint_state();
   setup_route_matrix(3);
   ASSERT_INT(WaypointRouteFromTo(3, 0), WAYPOINT_UNREACHABLE);
   ASSERT_INT(WaypointRouteFromTo(0, 3), WAYPOINT_UNREACHABLE);
   PASS();

   TEST("DistanceFromTo uninit returns WAYPOINT_MAX_DISTANCE");
   reset_waypoint_state();
   ASSERT_TRUE(WaypointDistanceFromTo(0, 1) == (float)WAYPOINT_MAX_DISTANCE);
   PASS();

   TEST("DistanceFromTo returns correct distance");
   reset_waypoint_state();
   setup_route_matrix(3);
   shortest_path[0 * 3 + 2] = 500;
   from_to[0 * 3 + 2] = 1;
   ASSERT_TRUE(WaypointDistanceFromTo(0, 2) == 500.0f);
   PASS();

   TEST("FindRunawayPath returns -1 with no waypoints");
   reset_waypoint_state();
   ASSERT_INT(WaypointFindRunawayPath(0, 1), -1);
   PASS();

   TEST("FindRunawayPath returns -1 when runner unreachable to all");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_route_matrix(3);
   // Use WAYPOINT_UNREACHABLE (65535) -- the real value Floyd's algorithm
   // leaves for unreachable paths (not WAYPOINT_MAX_DISTANCE which is 65534)
   shortest_path[0 * 3 + 0] = WAYPOINT_UNREACHABLE;
   shortest_path[0 * 3 + 1] = WAYPOINT_UNREACHABLE;
   shortest_path[0 * 3 + 2] = WAYPOINT_UNREACHABLE;
   ASSERT_INT(WaypointFindRunawayPath(0, 1), -1);
   PASS();

   TEST("FindRunawayPath picks waypoint far from enemy, close to runner");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);     // runner
   setup_waypoint(1, Vector(1000,0,0), 0, 0);   // enemy
   setup_waypoint(2, Vector(500,0,0), 0, 0);     // candidate A
   setup_waypoint(3, Vector(100,0,0), 0, 0);     // candidate B (better)
   setup_route_matrix(4);
   // runner(0)->2 = 500, runner(0)->3 = 100
   shortest_path[0 * 4 + 2] = 500;
   from_to[0 * 4 + 2] = 2;
   shortest_path[0 * 4 + 3] = 100;
   from_to[0 * 4 + 3] = 3;
   // enemy(1)->0 = 200, enemy(1)->2 = 500, enemy(1)->3 = 900
   shortest_path[1 * 4 + 0] = 200;
   from_to[1 * 4 + 0] = 0;
   shortest_path[1 * 4 + 2] = 500;
   from_to[1 * 4 + 2] = 2;
   shortest_path[1 * 4 + 3] = 900;
   from_to[1 * 4 + 3] = 3;
   // index 0: runner_dist=0, enemy_dist=200, diff=200
   // index 2: runner_dist=500, enemy_dist=500, diff=0
   // index 3: runner_dist=100, enemy_dist=900, diff=800 (best)
   ASSERT_INT(WaypointFindRunawayPath(0, 1), 3);
   PASS();

   TEST("SlowFloyds full computation on 3-node graph");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), 0, 0);
   setup_waypoint(1, Vector(100,0,0), 0, 0);
   setup_waypoint(2, Vector(200,0,0), 0, 0);
   setup_path(0, 1);
   setup_path(1, 2);
   // No direct path 0->2

   // Setup route matrix the way WaypointRouteInit does
   route_num_waypoints = 3;
   shortest_path = waypoint_matrix_mem_array_shortest_path;
   from_to = waypoint_matrix_mem_array_from_to_array;
   unsigned int arr_size = 3 * 3;

   for (unsigned int i = 0; i < arr_size; i++)
      shortest_path[i] = WAYPOINT_UNREACHABLE;
   for (unsigned int i = 0; i < 3; i++)
      shortest_path[i * 3 + i] = 0;

   // Fill direct path distances
   // 0->1: distance = 100
   shortest_path[0 * 3 + 1] = 100;
   // 1->2: distance = 100
   shortest_path[1 * 3 + 2] = 100;

   wp_matrix_initialized = FALSE;
   slow_floyds.state = 0;

   // Run SlowFloyds to completion
   int result;
   int iterations = 0;
   do {
      result = WaypointSlowFloyds();
      iterations++;
   } while (result != -1 && iterations < 10000);

   ASSERT_INT(wp_matrix_initialized, TRUE);
   // 0->2 should now be reachable via 1, distance = 200
   ASSERT_TRUE(shortest_path[0 * 3 + 2] == 200);
   // next hop from 0 to 2 should be 1
   ASSERT_INT((int)from_to[0 * 3 + 2], 1);
   // 2->0 should be unreachable (no reverse paths)
   ASSERT_TRUE(from_to[2 * 3 + 0] == WAYPOINT_UNREACHABLE);
   PASS();

   TEST("every waypoint of a chain gets all routes");
   for (int size = 0; size < 4; size++)
   {
      // with 51 and 102 calls end at the same waypoints on every pass
      const int sizes[] = { 50, 51, 52, 102 };
      const int n = sizes[size];

      setup_route_matrix(n);
      for (int i = 0; i < n - 1; i++)
         shortest_path[i * n + i + 1] = shortest_path[(i + 1) * n + i] = 10;

      slow_floyds.state = 0;
      while (WaypointSlowFloyds() != -1)
         ;

      for (int i = 0; i < n; i++)
      {
         for (int j = 0; j < n; j++)
         {
            ASSERT_INT(shortest_path[i * n + j], 10 * abs(i - j));
            ASSERT_INT(from_to[i * n + j], (i < j) ? i + 1 : (i > j) ? i - 1 : i);
         }
      }
   }
   PASS();

   TEST("same routes as plain Floyd-Warshall on random graphs");
   {
      const int sizes[] = { 1, 7, 15, 16, 17, 33, 204, 250, 306 };
      // with the longest paths many routes are over the maximum distance
      const int max_distances[] = { 1, 400, 30000, WAYPOINT_MAX_DISTANCE };
      const int num_sizes = sizeof(sizes) / sizeof(sizes[0]);
      const int num_max_distances = sizeof(max_distances) / sizeof(max_distances[0]);
      static unsigned short expected[306 * 306], expected_next[306 * 306];
      int num_max = 0, num_unreachable = 0;

      reset_waypoint_state();
      for (int test = 0; test < num_sizes * num_max_distances; test++)
      {
         const int n = sizes[test / num_max_distances];

         setup_route_matrix(n);
         for (int i = 0; i < 2 * n; i++)
         {
            int src = RANDOM_LONG2(0, n - 1), dst = RANDOM_LONG2(0, n - 1);
            if (src != dst)
               shortest_path[src * n + dst] = RANDOM_LONG2(0, max_distances[test % num_max_distances]);
         }

         memcpy(expected, shortest_path, n * n * sizeof(expected[0]));
         for (int i = 0; i < n * n; i++)
            expected_next[i] = i % n;

         for (int k = 0; k < n; k++)
         {
            for (int i = 0; i < n; i++)
            {
               for (int j = 0; j < n; j++)
               {
                  if (expected[i * n + k] == WAYPOINT_UNREACHABLE || expected[k * n + j] == WAYPOINT_UNREACHABLE)
                     continue;

                  const int distance = MIN(expected[i * n + k] + expected[k * n + j], WAYPOINT_MAX_DISTANCE);
                  if (distance < expected[i * n + j])
                  {
                     expected[i * n + j] = distance;
                     expected_next[i * n + j] = expected_next[i * n + k];
                  }
               }
            }
         }

         for (int i = 0; i < n * n; i++)
         {
            if (expected[i] == WAYPOINT_UNREACHABLE)
               expected_next[i] = WAYPOINT_UNREACHABLE;

            num_max += expected[i] == WAYPOINT_MAX_DISTANCE;
            num_unreachable += expected[i] == WAYPOINT_UNREACHABLE;
         }

         slow_floyds.state = 0;
         while (WaypointSlowFloyds() != -1)
            ;

         ASSERT_TRUE(memcmp(expected, shortest_path, n * n * sizeof(expected[0])) == 0);
         ASSERT_TRUE(memcmp(expected_next, from_to, n * n * sizeof(expected_next[0])) == 0);
      }

      ASSERT_TRUE(num_max > 0 && num_unreachable > 0);
   }
   PASS();

   TEST("row calculation at limits of distances");
   {
      const unsigned short values[] = { 0, 1, 2, WAYPOINT_MAX_DISTANCE - 1, WAYPOINT_MAX_DISTANCE, WAYPOINT_UNREACHABLE };
      const int num_values = sizeof(values) / sizeof(values[0]);
      const int num_pairs = num_values * num_values;
      const int count = 3 * num_pairs + 1;   // all pairs are handled both by SIMD and as the last ones
      unsigned short middle[count], distances[count], next[count];

      for (int v = 0; v < num_values; v++)
      {
         const int to_middle = values[v];
         if (to_middle == WAYPOINT_UNREACHABLE)
            continue;

         for (int first = 0; first < num_pairs; first++)
         {
            for (int i = 0; i < count; i++)
            {
               middle[i] = values[(first + i) % num_pairs / num_values];
               distances[i] = values[(first + i) % num_values];
               next[i] = 1000 + i;
            }

            WaypointFloydsRow(distances, next, middle, to_middle, 7, count);

            for (int i = 0; i < count; i++)
            {
               const int from_middle = values[(first + i) % num_pairs / num_values];
               const int old_distance = values[(first + i) % num_values];
               const int distance = MIN(to_middle + from_middle, WAYPOINT_MAX_DISTANCE);
               const qboolean shorter = from_middle != WAYPOINT_UNREACHABLE && distance < old_distance;

               ASSERT_INT(distances[i], shorter ? distance : old_distance);
               ASSERT_INT(next[i], shorter ? 7 : 1000 + i);
            }
         }
      }
   }
   PASS();

   TEST("calculation is split to calls and done in one pass");
   for (int n = 120; n <= 121; n++)   // last call has all 50 rows, or less
   {
      reset_waypoint_state();
      setup_route_matrix(n);
      for (int i = 0; i < n - 1; i++)
         shortest_path[i * n + i + 1] = shortest_path[(i + 1) * n + i] = 10;

      slow_floyds.state = 0;
      while (WaypointSlowFloyds() == 1 && slow_floyds.state != 1)
         ;

      int calls = 1;
      while (WaypointSlowFloyds() != -1)
         calls++;

      ASSERT_INT(calls, (n * n + 49) / 50);
      ASSERT_INT(shortest_path[n - 1], 10 * (n - 1));
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointSave / WaypointLoad round-trip
// ============================================================

static int test_WaypointSaveLoad(void)
{
   printf("WaypointSave / WaypointLoad:\n");

   TEST("round-trip preserves waypoints, paths, and flags");
   reset_waypoint_state();
   enter_temp_dir();
   // Set mapname so save/load can construct filename
   gpGlobals->mapname = (string_t)(long)"testmap";
   g_waypoint_updated = TRUE;

   setup_waypoint(0, Vector(10, 20, 30), W_FL_HEALTH, 0);
   setup_waypoint(1, Vector(100, 200, 300), W_FL_AMMO, 0x42);
   setup_waypoint(2, Vector(500, 600, 700), W_FL_WEAPON, 0x10);
   setup_path(0, 1);
   setup_path(1, 2);
   setup_path(0, 2);
   g_waypoint_paths = TRUE;
   // All waypoints have paths, so none should be trimmed

   WaypointSave();

   // Reset and reload
   WaypointInit();
   ASSERT_INT(num_waypoints, 0);

   qboolean loaded = WaypointLoad(NULL);
   ASSERT_INT(loaded, TRUE);
   ASSERT_INT(num_waypoints, 3);

   // Check waypoint data preserved
   ASSERT_TRUE(waypoints[0].origin.x == 10.0f);
   ASSERT_TRUE(waypoints[0].origin.y == 20.0f);
   ASSERT_TRUE(waypoints[0].origin.z == 30.0f);
   ASSERT_INT(waypoints[0].flags, W_FL_HEALTH);

   ASSERT_TRUE(waypoints[1].origin.x == 100.0f);
   ASSERT_INT(waypoints[1].flags, W_FL_AMMO);
   ASSERT_INT(waypoints[1].itemflags, 0x42);

   ASSERT_TRUE(waypoints[2].origin.x == 500.0f);
   ASSERT_INT(waypoints[2].flags, W_FL_WEAPON);

   // Check paths preserved
   ASSERT_INT(WaypointNumberOfPaths(0), 2); // 0->1, 0->2
   ASSERT_INT(WaypointNumberOfPaths(1), 1); // 1->2
   ASSERT_INT(WaypointNumberOfPaths(2), 0);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), 1);
      ASSERT_INT(WaypointFindPath(pi, 0), 2);
   }
   leave_temp_dir();
   PASS();

   TEST("load non-existent file returns FALSE");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"nonexistent_map";
   ASSERT_INT(WaypointLoad(NULL), FALSE);
   leave_temp_dir();
   PASS();

   TEST("load file with wrong magic returns FALSE");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      // Write a file with bad magic
      char filename[512];
      snprintf(filename, sizeof(filename),
               "%s/valve/addons/jk_botti/waypoints/testmap.wpt", test_tmpdir);
      gzFile fp = gzopen(filename, "wb");
      WAYPOINT_HDR hdr;
      memset(&hdr, 0, sizeof(hdr));
      memcpy(hdr.filetype, "BADMAGIC", 8);
      hdr.waypoint_file_version = WAYPOINT_VERSION;
      hdr.number_of_waypoints = 0;
      gzwrite(fp, &hdr, sizeof(hdr));
      gzclose(fp);

      ASSERT_INT(WaypointLoad(NULL), FALSE);
   }
   leave_temp_dir();
   PASS();

   TEST("load file with wrong version returns FALSE");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      char filename[512];
      snprintf(filename, sizeof(filename),
               "%s/valve/addons/jk_botti/waypoints/testmap.wpt", test_tmpdir);
      gzFile fp = gzopen(filename, "wb");
      WAYPOINT_HDR hdr;
      memset(&hdr, 0, sizeof(hdr));
      memcpy(hdr.filetype, WAYPOINT_MAGIC, 8);
      hdr.waypoint_file_version = 999; // wrong version
      hdr.number_of_waypoints = 0;
      gzwrite(fp, &hdr, sizeof(hdr));
      gzclose(fp);

      ASSERT_INT(WaypointLoad(NULL), FALSE);
   }
   leave_temp_dir();
   PASS();

   TEST("round-trip with deleted waypoint");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   g_waypoint_updated = TRUE;

   setup_waypoint(0, Vector(10, 20, 30), 0, 0);
   setup_waypoint(1, Vector(100, 200, 300), W_FL_DELETED, 0);
   setup_waypoint(2, Vector(500, 600, 700), 0, 0);
   setup_path(0, 2);
   g_waypoint_paths = TRUE;

   WaypointSave();

   WaypointInit();
   qboolean loaded2 = WaypointLoad(NULL);
   ASSERT_INT(loaded2, TRUE);
   ASSERT_INT(num_waypoints, 3);
   ASSERT_TRUE(waypoints[1].flags & W_FL_DELETED);
   // Paths preserved
   ASSERT_INT(WaypointNumberOfPaths(0), 1);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), 2);
   }
   leave_temp_dir();
   PASS();

   TEST("handgrenade spot in saved file becomes satchel goal");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_waypoint(1, Vector(100, 0, 0), W_FL_WEAPON, W_IFL_HANDGRENADE);
   setup_path(0, 1);
   setup_path(1, 0);
   g_waypoint_paths = TRUE;
   g_waypoint_updated = TRUE;
   WaypointSave();

   WaypointInit();
   ASSERT_INT(WaypointLoad(NULL), TRUE);
   num_spawnpoints = 1;
   spawnpoints[0].origin = Vector(100, 0, 0);
   spawnpoints[0].flags = W_FL_WEAPON | W_FL_SPAWNADD;
   spawnpoints[0].itemflags = GetWeaponItemFlag("weapon_satchel");
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 2);
   ASSERT_INT(waypoints[1].itemflags, W_IFL_HANDGRENADE | W_IFL_SATCHEL);
   {
      edict_t *item = mock_alloc_edict();
      mock_set_classname(item, "weapon_satchel");
      item->v.origin = Vector(100, 0, 0);

      int out = -1;
      ASSERT_INT(WaypointFindRandomGoal(&out, 1, NULL, W_FL_WEAPON, W_IFL_SATCHEL, NULL), 1);
      ASSERT_INT(out, 1);
   }

   // satchel flag survives saving
   g_waypoint_updated = TRUE;
   WaypointSave();
   WaypointInit();
   ASSERT_INT(WaypointLoad(NULL), TRUE);
   ASSERT_INT(waypoints[1].itemflags, W_IFL_HANDGRENADE | W_IFL_SATCHEL);
   leave_temp_dir();
   PASS();

   TEST("save skipped when g_waypoint_testing is set");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   g_waypoint_updated = TRUE;
   g_waypoint_testing = TRUE;

   setup_waypoint(0, Vector(10, 20, 30), 0, 0);
   setup_path(0, 0); // self-path just to have something
   g_waypoint_paths = TRUE;

   // Remove any old file first
   {
      char filename[512];
      snprintf(filename, sizeof(filename),
               "%s/valve/addons/jk_botti/waypoints/testmap.wpt", test_tmpdir);
      unlink(filename);
   }

   WaypointSave(); // should be skipped

   // Loading should fail since file doesn't exist
   WaypointInit();
   ASSERT_INT(WaypointLoad(NULL), FALSE);
   leave_temp_dir();
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointLoad with corrupt files
// ============================================================

// Writes file with two waypoints, only first 'max_size' bytes of it.
static void write_waypoint_file(int count, const short int *path_data, int path_data_size, int max_size)
{
   unsigned char data[1024];
   int size = 0;
   WAYPOINT_HDR hdr;
   WAYPOINT wpts[2];

   memset(&hdr, 0, sizeof(hdr));
   memcpy(hdr.filetype, WAYPOINT_MAGIC, sizeof(hdr.filetype));
   hdr.waypoint_file_version = WAYPOINT_VERSION;
   hdr.waypoint_file_subversion = WPF_SUBVERSION_1_10;
   hdr.number_of_waypoints = count;

   memset(wpts, 0, sizeof(wpts));
   wpts[1].origin = Vector(100, 0, 0);

   memcpy(data, &hdr, sizeof(hdr));
   size += sizeof(hdr);
   memcpy(data + size, wpts, sizeof(wpts));
   size += sizeof(wpts);
   memcpy(data + size, path_data, path_data_size);
   size += path_data_size;

   gzFile fp = gzopen("valve/addons/jk_botti/waypoints/testmap.wpt", "wb");
   gzwrite(fp, data, (size < max_size) ? size : max_size);
   gzclose(fp);
}

static int test_WaypointLoadCorrupt(void)
{
   printf("WaypointLoad with corrupt files:\n");

   // number of paths and their destinations for both waypoints
   const short int good_paths[] = { 1, 1, 1, 0 };
   const int full_size = sizeof(WAYPOINT_HDR) + 2 * sizeof(WAYPOINT) + sizeof(good_paths);

   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";

   TEST("file cut at any place is not loaded");
   write_waypoint_file(2, good_paths, sizeof(good_paths), full_size);
   ASSERT_TRUE(WaypointLoad(NULL));
   for (int size = 0; size < full_size; size++)
   {
      // loading from this must not depend on what is left in the memory
      memset(paths, 0, sizeof(paths));
      num_waypoints = 0;
      write_waypoint_file(2, good_paths, sizeof(good_paths), size);
      ASSERT_FALSE(WaypointLoad(NULL));
      ASSERT_INT(num_waypoints, 0);
      ASSERT_INT(paths[0].last_idx_used, 0);
      ASSERT_INT(paths[1].last_idx_used, 0);
   }
   PASS();

   TEST("file without complete header does not clear waypoints");
   write_waypoint_file(2, good_paths, sizeof(good_paths), sizeof(WAYPOINT_HDR) - 1);
   num_waypoints = 2;
   ASSERT_FALSE(WaypointLoad(NULL));
   ASSERT_INT(num_waypoints, 2);
   PASS();

   TEST("bad number of waypoints is not loaded");
   write_waypoint_file(-1, good_paths, sizeof(good_paths), full_size);
   ASSERT_FALSE(WaypointLoad(NULL));
   write_waypoint_file(MAX_WAYPOINTS + 1, good_paths, sizeof(good_paths), full_size);
   ASSERT_FALSE(WaypointLoad(NULL));
   PASS();

   TEST("negative number of paths is not loaded");
   {
      const short int bad_paths[] = { -1, 1, 0 };
      write_waypoint_file(2, bad_paths, sizeof(bad_paths), full_size);
      ASSERT_FALSE(WaypointLoad(NULL));
      ASSERT_INT(num_waypoints, 0);
   }
   PASS();

   TEST("only paths to waypoints of the file are loaded");
   {
      const short int bad_paths[] = { 5, 2, -1, MAX_WAYPOINTS - 1, 1, MAX_WAYPOINTS, 1, 0 };
      write_waypoint_file(2, bad_paths, sizeof(bad_paths), 1024);
      ASSERT_TRUE(WaypointLoad(NULL));
      ASSERT_INT(num_waypoints, 2);
      ASSERT_INT(paths[0].last_idx_used, 1);
      ASSERT_INT(paths[0].index[0], 1);
      ASSERT_INT(paths[1].last_idx_used, 1);
      ASSERT_INT(paths[1].index[0], 0);
   }
   PASS();

   unlink("valve/addons/jk_botti/waypoints/testmap.wpt");
   leave_temp_dir();
   return 0;
}

// ============================================================
// Tests: WaypointSaveFloydsMatrix
// ============================================================

static int test_WaypointSaveFloydsMatrix(void)
{
   printf("WaypointSaveFloydsMatrix:\n");

   TEST("round-trip save and manual read-back");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";

   setup_route_matrix(3);
   // Set some known values
   shortest_path[0 * 3 + 1] = 100;
   shortest_path[0 * 3 + 2] = 200;
   shortest_path[1 * 3 + 2] = 150;
   from_to[0 * 3 + 1] = 1;
   from_to[0 * 3 + 2] = 1;
   from_to[1 * 3 + 2] = 2;

   // matrix of unsaved waypoints is not written
   {
      char filename[512];
      snprintf(filename, sizeof(filename),
               "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      g_waypoint_updated = TRUE;
      WaypointSaveFloydsMatrix();
      g_waypoint_updated = FALSE;
      ASSERT_TRUE(access(filename, F_OK) != 0);
   }

   WaypointSaveFloydsMatrix();

   // Read back manually and verify
   {
      char filename[512];
      snprintf(filename, sizeof(filename),
               "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      gzFile fp = gzopen(filename, "rb");
      ASSERT_TRUE(fp != NULL);

      char magic[16];
      int n = gzread(fp, magic, 16);
      ASSERT_INT(n, 16);
      ASSERT_TRUE(memcmp(magic, WAYPOINT_MATRIX_HEADER, 16) == 0);

      unsigned short sp_data[9];
      n = gzread(fp, sp_data, sizeof(sp_data));
      ASSERT_INT(n, (int)sizeof(sp_data));
      ASSERT_INT(sp_data[0 * 3 + 1], 100);
      ASSERT_INT(sp_data[0 * 3 + 2], 200);
      ASSERT_INT(sp_data[1 * 3 + 2], 150);

      char magic2[16];
      n = gzread(fp, magic2, 16);
      ASSERT_INT(n, 16);
      ASSERT_TRUE(memcmp(magic2, "jkbotti_matrixB\0", 16) == 0);

      unsigned short ft_data[9];
      n = gzread(fp, ft_data, sizeof(ft_data));
      ASSERT_INT(n, (int)sizeof(ft_data));
      ASSERT_INT(ft_data[0 * 3 + 1], 1);
      ASSERT_INT(ft_data[0 * 3 + 2], 1);
      ASSERT_INT(ft_data[1 * 3 + 2], 2);

      gzclose(fp);
   }
   leave_temp_dir();
   PASS();

   TEST("zero-sized matrix produces empty file");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";

   route_num_waypoints = 0;
   shortest_path = waypoint_matrix_mem_array_shortest_path;
   from_to = waypoint_matrix_mem_array_from_to_array;
   wp_matrix_initialized = TRUE;

   WaypointSaveFloydsMatrix();

   // Should succeed (zero-size arrays are valid)
   {
      char filename[512];
      snprintf(filename, sizeof(filename),
               "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      gzFile fp = gzopen(filename, "rb");
      ASSERT_TRUE(fp != NULL);

      char magic[16];
      int n = gzread(fp, magic, 16);
      ASSERT_INT(n, 16);
      ASSERT_TRUE(memcmp(magic, WAYPOINT_MATRIX_HEADER, 16) == 0);

      char magic2[16];
      n = gzread(fp, magic2, 16);
      ASSERT_INT(n, 16);
      ASSERT_TRUE(memcmp(magic2, "jkbotti_matrixB\0", 16) == 0);

      gzclose(fp);
   }
   leave_temp_dir();
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointReachable
// ============================================================

// Trace callback for WaypointReachable tests.
// The function uses two types of traces:
//   1. Visibility trace (src->dest) - hull or move trace
//   2. Ground probes (downward, v2.z = v1.z - 1000)
// We use the z difference to distinguish them.

static int reachable_visibility_result; // 0 = visible, 1 = blocked
static float reachable_ground_fraction; // fraction for downward ground probes

static void trace_for_reachable(const float *v1, const float *v2,
                                int fNoMonsters, int hullNumber,
                                edict_t *pentToSkip, TraceResult *ptr)
{
   memset(ptr, 0, sizeof(*ptr));

   // Detect downward ground probes: v2.z is significantly below v1.z
   if (v2[2] < v1[2] - 500.0f)
   {
      // Ground probe
      ptr->flFraction = reachable_ground_fraction;
      ptr->vecEndPos[0] = v1[0] + (v2[0] - v1[0]) * reachable_ground_fraction;
      ptr->vecEndPos[1] = v1[1] + (v2[1] - v1[1]) * reachable_ground_fraction;
      ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * reachable_ground_fraction;
      return;
   }

   // Detect upward probe in mid-air check (v_new_dest.z = v_new_src.z - 50)
   if (v2[2] < v1[2] - 40.0f && v2[2] > v1[2] - 60.0f)
   {
      // This is the 50-unit downward check for high dest
      ptr->flFraction = reachable_ground_fraction;
      ptr->vecEndPos[0] = v1[0] + (v2[0] - v1[0]) * reachable_ground_fraction;
      ptr->vecEndPos[1] = v1[1] + (v2[1] - v1[1]) * reachable_ground_fraction;
      ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * reachable_ground_fraction;
      return;
   }

   // Visibility trace
   if (reachable_visibility_result)
   {
      ptr->flFraction = 0.5f;
      ptr->fAllSolid = TRUE;
   }
   else
   {
      ptr->flFraction = 1.0f;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   }
}

static int test_WaypointReachable(void)
{
   printf("WaypointReachable:\n");

   TEST("out of range returns FALSE");
   reset_waypoint_state();
   {
      Vector src(0, 0, 0);
      Vector dest(REACHABLE_RANGE + 1, 0, 0);
      ASSERT_INT(WaypointReachable(src, dest, 0), FALSE);
   }
   PASS();

   TEST("short visible path (<= 32 units) returns TRUE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0; // visible
   reachable_ground_fraction = 0.01f; // on ground
   {
      Vector src(0, 0, 0);
      Vector dest(30, 0, 0);
      ASSERT_INT(WaypointReachable(src, dest, 0), TRUE);
   }
   PASS();

   TEST("blocked visibility trace returns FALSE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 1; // blocked
   reachable_ground_fraction = 0.01f;
   {
      Vector src(0, 0, 0);
      Vector dest(200, 0, 0);
      ASSERT_INT(WaypointReachable(src, dest, 0), FALSE);
   }
   PASS();

   TEST("both waypoints underwater returns TRUE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0; // visible
   reachable_ground_fraction = 0.01f;
   mock_point_contents_fn = [](const float *) -> int { return CONTENTS_WATER; };
   {
      Vector src(0, 0, 0);
      Vector dest(200, 0, 0);
      ASSERT_INT(WaypointReachable(src, dest, 0), TRUE);
   }
   PASS();

   TEST("high dest with nothing below returns FALSE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0; // visible
   reachable_ground_fraction = 1.0f; // nothing below (full fraction = mid-air)
   {
      Vector src(0, 0, 0);
      Vector dest(100, 0, 100); // dest is 100 units above src (> 45)
      ASSERT_INT(WaypointReachable(src, dest, 0), FALSE);
   }
   PASS();

   TEST("ladder waypoints at same XY within 32 units returns TRUE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0; // visible
   reachable_ground_fraction = 0.01f;
   {
      Vector src(100, 200, 0);
      Vector dest(100, 200, 30); // same XY, 30 units vertical
      ASSERT_INT(WaypointReachable(src, dest, W_FL_LADDER), TRUE);
   }
   PASS();

   TEST("ground obstacle > 45 units returns FALSE");
   reset_waypoint_state();
   {
      // Simulate a step-up: ground is far below at start, close at end
      // height goes from 100 to 10 -> last_height - curr_height = 90 > 45
      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         memset(ptr, 0, sizeof(*ptr));
         if (v2[2] < v1[2] - 500.0f)
         {
            // Ground probe: step-up at x > 100
            if (v1[0] < 100.0f)
               ptr->flFraction = 0.1f;  // height = 100 (ground far below)
            else
               ptr->flFraction = 0.01f; // height = 10 (ground close, rose up)
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * ptr->flFraction;
            return;
         }
         // Visibility: pass
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      };

      Vector src(0, 0, 0);
      Vector dest(200, 0, 0);
      ASSERT_INT(WaypointReachable(src, dest, 0), FALSE);
   }
   PASS();

   TEST("gentle slope returns TRUE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0; // visible
   reachable_ground_fraction = 0.01f; // ground close everywhere
   {
      Vector src(0, 0, 0);
      Vector dest(200, 0, 10); // gentle slope
      ASSERT_INT(WaypointReachable(src, dest, 0), TRUE);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointMakePathsWith
// ============================================================

static int test_WaypointMakePathsWith(void)
{
   printf("WaypointMakePathsWith:\n");

   TEST("creates bidirectional paths");
   reset_waypoint_state();
   // Use close waypoints so WaypointReachable passes with default trace (no hit)
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_waypoint(1, Vector(30, 0, 0), 0, 0);
   WaypointMakePathsWith(1);
   // Should have paths 0->1 and 1->0
   ASSERT_TRUE(WaypointNumberOfPaths(0) >= 1);
   ASSERT_TRUE(WaypointNumberOfPaths(1) >= 1);
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), 1);
   }
   {
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 1), 0);
   }
   PASS();

   TEST("skips deleted and aiming waypoints");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   setup_waypoint(0, Vector(0, 0, 0), W_FL_DELETED, 0);
   setup_waypoint(1, Vector(30, 0, 0), W_FL_AIMING, 0);
   setup_waypoint(2, Vector(20, 0, 0), 0, 0);
   WaypointMakePathsWith(2);
   ASSERT_INT(WaypointNumberOfPaths(2), 0);
   PASS();

   TEST("no paths TO lift-end");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   setup_waypoint(0, Vector(0, 0, 0), W_FL_LIFT_END, 0);
   setup_waypoint(1, Vector(30, 0, 0), 0, 0);
   WaypointMakePathsWith(1);
   // 1 should NOT have a path to 0 (lift-end), but 0 should have path to 1
   {
      int pi = -1;
      int dest = WaypointFindPath(pi, 1);
      // 1's outgoing paths should NOT include 0
      qboolean found_lift_end = FALSE;
      while (dest != -1)
      {
         if (dest == 0) found_lift_end = TRUE;
         dest = WaypointFindPath(pi, 1);
      }
      ASSERT_INT(found_lift_end, FALSE);
   }
   PASS();

   TEST("no paths when g_path_waypoint_enable is FALSE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   g_path_waypoint_enable = FALSE;
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_waypoint(1, Vector(30, 0, 0), 0, 0);
   WaypointMakePathsWith(1);
   ASSERT_INT(WaypointNumberOfPaths(0), 0);
   ASSERT_INT(WaypointNumberOfPaths(1), 0);
   PASS();

   TEST("no path FROM lift-end to new waypoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_waypoint(1, Vector(30, 0, 0), W_FL_LIFT_END, 0);
   WaypointMakePathsWith(0);
   // 0 should NOT have paths to 1 (lift-end), but 1 SHOULD have path to 0
   {
      int pi = -1;
      int dest = WaypointFindPath(pi, 0);
      qboolean found_lift_end = FALSE;
      while (dest != -1)
      {
         if (dest == 1) found_lift_end = TRUE;
         dest = WaypointFindPath(pi, 0);
      }
      ASSERT_INT(found_lift_end, FALSE);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFixOldWaypoints
// ============================================================

static int test_WaypointFixOldWaypoints(void)
{
   printf("WaypointFixOldWaypoints:\n");

   TEST("crouch-to-normal conversion when room above");
   reset_waypoint_state();
   // Trace callback that:
   // - Passes upward traces (room to stand) -> fraction 1.0
   // - Hits ground on downward traces (not mid-air) -> fraction < 1.0
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      if (v2[2] < v1[2])
      {
         // Downward trace: hit ground
         ptr->flFraction = 0.5f;
         ptr->vecEndPos[0] = v1[0];
         ptr->vecEndPos[1] = v1[1];
         ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.5f;
      }
      else
      {
         // Upward trace: room above (pass through)
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };
   setup_waypoint(0, Vector(100, 100, 50), W_FL_CROUCH, 0);
   {
      float old_z = waypoints[0].origin.z;
      qboolean changed = WaypointFixOldWaypoints();
      ASSERT_INT(changed, TRUE);
      // Crouch flag should be removed
      ASSERT_TRUE(!(waypoints[0].flags & W_FL_CROUCH));
      // Origin z should be raised by 18 (36/2)
      ASSERT_TRUE(waypoints[0].origin.z == old_z + 18.0f);
   }
   PASS();

   TEST("keep crouch when blocked above");
   reset_waypoint_state();
   // Trace callback: visibility blocked (can't stand up)
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      // For the upward probe (checking room above), block it
      if (v2[2] > v1[2])
      {
         ptr->flFraction = 0.5f;
         ptr->fAllSolid = TRUE;
      }
      else
      {
         // Ground probes pass
         ptr->flFraction = 0.01f;
         ptr->vecEndPos[0] = v1[0];
         ptr->vecEndPos[1] = v1[1];
         ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
      }
   };
   setup_waypoint(0, Vector(100, 100, 50), W_FL_CROUCH, 0);
   {
      float old_z = waypoints[0].origin.z;
      WaypointFixOldWaypoints();
      // Crouch flag should remain because trace up was blocked
      // But midair check may also trigger, so check if crouch still present or deleted
      // The midair check traces down from the crouch waypoint's position
      // With our callback, downward traces hit something (fraction 0.01), so not midair
      ASSERT_TRUE(waypoints[0].flags & W_FL_CROUCH);
      ASSERT_TRUE(waypoints[0].origin.z == old_z);
   }
   PASS();

   TEST("remove mid-air waypoints");
   reset_waypoint_state();
   // Trace callback: visibility passes but downward trace finds nothing (mid-air)
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      // Upward probe: pass (room above)
      if (v2[2] > v1[2])
      {
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
      else
      {
         // Downward probe: nothing below (fraction = 1.0)
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };
   setup_waypoint(0, Vector(100, 100, 500), 0, 0);
   {
      qboolean changed = WaypointFixOldWaypoints();
      ASSERT_INT(changed, TRUE);
      ASSERT_TRUE(waypoints[0].flags & W_FL_DELETED);
   }
   PASS();

   TEST("keep grounded waypoints");
   reset_waypoint_state();
   // Trace callback: downward traces hit ground, everything else passes
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      if (v2[2] < v1[2])
      {
         // Downward trace: hit ground
         ptr->flFraction = 0.5f;
         ptr->vecEndPos[0] = v1[0];
         ptr->vecEndPos[1] = v1[1];
         ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.5f;
      }
      else
      {
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      }
   };
   setup_waypoint(0, Vector(100, 100, 50), 0, 0);
   {
      qboolean changed = WaypointFixOldWaypoints();
      // No crouch, on ground, should not be modified
      ASSERT_TRUE(!(waypoints[0].flags & W_FL_DELETED));
      ASSERT_INT(changed, FALSE);
   }
   PASS();

   TEST("keep water waypoints");
   reset_waypoint_state();
   // All traces pass through (mid-air normally), but water check should save it
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      ptr->flFraction = 1.0f;
      ptr->vecEndPos[0] = v2[0];
      ptr->vecEndPos[1] = v2[1];
      ptr->vecEndPos[2] = v2[2];
   };
   mock_point_contents_fn = [](const float *) -> int { return CONTENTS_WATER; };
   setup_waypoint(0, Vector(100, 100, 50), 0, 0);
   {
      WaypointFixOldWaypoints();
      // Water waypoint, should NOT be deleted
      ASSERT_TRUE(!(waypoints[0].flags & W_FL_DELETED));
   }
   PASS();

   TEST("remove unreachable paths");
   reset_waypoint_state();
   // Traces: all blocked (so WaypointReachable returns FALSE for paths)
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      // Downward traces: on ground (don't remove as midair)
      if (v2[2] < v1[2] - 10.0f)
      {
         ptr->flFraction = 0.01f;
         ptr->vecEndPos[0] = v1[0];
         ptr->vecEndPos[1] = v1[1];
         ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
         return;
      }
      // Visibility: blocked
      ptr->flFraction = 0.5f;
      ptr->fAllSolid = TRUE;
   };
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_waypoint(1, Vector(200, 0, 0), 0, 0);
   setup_path(0, 1);
   ASSERT_INT(WaypointNumberOfPaths(0), 1);
   {
      qboolean changed = WaypointFixOldWaypoints();
      ASSERT_INT(changed, TRUE);
      // Path 0->1 should have been removed
      ASSERT_INT(WaypointNumberOfPaths(0), 0);
   }
   PASS();

   TEST("skip aiming and deleted in path check");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   setup_waypoint(0, Vector(0, 0, 0), W_FL_AIMING, 0);
   setup_waypoint(1, Vector(100, 0, 0), W_FL_DELETED, 0);
   setup_waypoint(2, Vector(200, 0, 0), 0, 0);
   {
      WaypointFixOldWaypoints();
      // Aiming and deleted should not be touched by path check
      ASSERT_INT(waypoints[0].flags, W_FL_AIMING);
      ASSERT_TRUE(waypoints[1].flags & W_FL_DELETED);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointSearchItems
// ============================================================

static int test_WaypointSearchItems(void)
{
   printf("WaypointSearchItems:\n");

   TEST("detects health item");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_entity("item_healthkit", Vector(10, 0, 0));
   WaypointSearchItems(NULL, waypoints[0].origin, 0);
   ASSERT_TRUE(waypoints[0].flags & W_FL_HEALTH);
   PASS();

   TEST("detects armor item");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_entity("item_battery", Vector(10, 0, 0));
   WaypointSearchItems(NULL, waypoints[0].origin, 0);
   ASSERT_TRUE(waypoints[0].flags & W_FL_ARMOR);
   PASS();

   TEST("detects ammo item with itemflags");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_entity("ammo_buckshot", Vector(10, 0, 0));
   WaypointSearchItems(NULL, waypoints[0].origin, 0);
   ASSERT_TRUE(waypoints[0].flags & W_FL_AMMO);
   ASSERT_TRUE(waypoints[0].itemflags != 0);
   PASS();

   TEST("detects longjump item");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_entity("item_longjump", Vector(10, 0, 0));
   WaypointSearchItems(NULL, waypoints[0].origin, 0);
   ASSERT_TRUE(waypoints[0].flags & W_FL_LONGJUMP);
   PASS();

   TEST("trace-blocked items ignored");
   reset_waypoint_state();
   // Block trace: item not visible
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      ptr->flFraction = 0.5f; // blocked
      ptr->fAllSolid = TRUE;
   };
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_entity("item_healthkit", Vector(10, 0, 0));
   WaypointSearchItems(NULL, waypoints[0].origin, 0);
   ASSERT_TRUE(!(waypoints[0].flags & W_FL_HEALTH));
   PASS();

   TEST("no entities gives no flags");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   WaypointSearchItems(NULL, waypoints[0].origin, 0);
   ASSERT_INT(waypoints[0].flags, 0);
   PASS();

   TEST("nearest item wins when multiple present");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_entity("item_healthkit", Vector(30, 0, 0)); // farther, within radius
   setup_entity("item_battery", Vector(5, 0, 0));    // closer
   WaypointSearchItems(NULL, waypoints[0].origin, 0);
   // Nearest is armor, but both are in radius.
   // The function finds the nearest item overall, then sets flags based on name
   // Actually, it picks the nearest item and sets its flag.
   // battery at 5 is nearest, so W_FL_ARMOR should be set
   ASSERT_TRUE(waypoints[0].flags & W_FL_ARMOR);
   PASS();

   return 0;
}

// ============================================================
// Tests: CollectMapSpawnItems
// ============================================================

static int test_CollectMapSpawnItems(void)
{
   printf("CollectMapSpawnItems:\n");

   TEST("item_healthkit sets W_FL_HEALTH and W_FL_SPAWNADD");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *e = setup_entity("item_healthkit", Vector(100, 200, 50));
      CollectMapSpawnItems(e);
      ASSERT_INT(num_spawnpoints, 1);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_HEALTH);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_SPAWNADD);
   }
   PASS();

   TEST("item_battery sets W_FL_ARMOR");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *e = setup_entity("item_battery", Vector(100, 200, 50));
      CollectMapSpawnItems(e);
      ASSERT_INT(num_spawnpoints, 1);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_ARMOR);
   }
   PASS();

   TEST("ammo with itemflags");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *e = setup_entity("ammo_buckshot", Vector(100, 200, 50));
      CollectMapSpawnItems(e);
      ASSERT_INT(num_spawnpoints, 1);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_AMMO);
      ASSERT_TRUE(spawnpoints[0].itemflags != 0);
   }
   PASS();

   TEST("merge nearby spawnpoints");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // First entity
      edict_t *e1 = setup_entity("item_healthkit", Vector(100, 200, 50));
      CollectMapSpawnItems(e1);
      ASSERT_INT(num_spawnpoints, 1);

      // Second entity very close
      edict_t *e2 = setup_entity("item_battery", Vector(100, 200, 51));
      CollectMapSpawnItems(e2);
      // Should merge into existing spawnpoint
      ASSERT_INT(num_spawnpoints, 1);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_HEALTH);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_ARMOR);
   }
   PASS();

   TEST("W_FL_CROUCH when no standing room");
   reset_waypoint_state();
   // Ground trace: hits immediately (on ground)
   // Standing trace: blocked (no room to stand)
   {
      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         memset(ptr, 0, sizeof(*ptr));

         if (hullNumber == head_hull && v2[2] < v1[2] - 100.0f)
         {
            // Downward ground trace - on ground
            ptr->flFraction = 0.01f;
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
         }
         else if (hullNumber == human_hull)
         {
            // Standing hull check - blocked (no room)
            ptr->flFraction = 0.5f;
            ptr->fStartSolid = TRUE;
         }
         else
         {
            // Default: pass
            ptr->flFraction = 1.0f;
            ptr->vecEndPos[0] = v2[0];
            ptr->vecEndPos[1] = v2[1];
            ptr->vecEndPos[2] = v2[2];
         }
      };

      edict_t *e = setup_entity("item_healthkit", Vector(100, 200, 50));
      CollectMapSpawnItems(e);
      ASSERT_INT(num_spawnpoints, 1);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_CROUCH);
   }
   PASS();

   TEST("stuck-in-world returns without adding");
   reset_waypoint_state();
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      ptr->fStartSolid = TRUE;
      ptr->fAllSolid = TRUE;
      ptr->flFraction = 0.0f;
   };
   {
      edict_t *e = setup_entity("item_healthkit", Vector(100, 200, 50));
      CollectMapSpawnItems(e);
      ASSERT_INT(num_spawnpoints, 0);
   }
   PASS();

   TEST("max spawnpoints guard");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // Fill spawnpoints to max
      num_spawnpoints = MAX_WAYPOINTS / 2;
      edict_t *e = setup_entity("item_healthkit", Vector(100, 200, 50));
      CollectMapSpawnItems(e);
      // Should not add beyond max
      ASSERT_INT(num_spawnpoints, MAX_WAYPOINTS / 2);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAddLift
// ============================================================

static int test_WaypointAddLift(void)
{
   printf("WaypointAddLift:\n");

   TEST("creates start and end waypoints with path");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pent = setup_entity("func_door", Vector(100, 200, 0));
      pent->v.absmax[0] = 150; pent->v.absmax[1] = 250; pent->v.absmax[2] = 50;
      pent->v.absmin[0] = 50;  pent->v.absmin[1] = 150; pent->v.absmin[2] = -50;

      Vector start(0, 0, 0);
      Vector end(0, 0, 200);
      WaypointAddLift(pent, start, end);

      ASSERT_INT(g_lifts_added, 1);
      ASSERT_INT(num_waypoints, 2);

      // First waypoint: LIFT_START
      ASSERT_TRUE(waypoints[0].flags & W_FL_LIFT_START);
      // Second waypoint: LIFT_END
      ASSERT_TRUE(waypoints[1].flags & W_FL_LIFT_END);

      // Path from start to end
      int pi = -1;
      ASSERT_INT(WaypointFindPath(pi, 0), 1);
   }
   PASS();

   TEST("rejects height diff < 16");
   reset_waypoint_state();
   {
      edict_t *pent = setup_entity("func_door", Vector(100, 200, 0));
      pent->v.absmax[2] = 50;
      pent->v.absmin[2] = -50;

      Vector start(0, 0, 0);
      Vector end(0, 0, 10); // height diff = 10 < 16
      WaypointAddLift(pent, start, end);

      ASSERT_INT(g_lifts_added, 0);
      ASSERT_INT(num_waypoints, 0);
   }
   PASS();

   TEST("rejects blocked trace (trap)");
   reset_waypoint_state();
   // Trace callback that blocks the trap-detection trace
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      // Block the trace from stand_start to stand_end (trap detection)
      ptr->flFraction = 0.5f;
      ptr->fAllSolid = TRUE;
   };
   {
      edict_t *pent = setup_entity("func_door", Vector(100, 200, 0));
      pent->v.absmax[0] = 150; pent->v.absmax[1] = 250; pent->v.absmax[2] = 50;
      pent->v.absmin[0] = 50;  pent->v.absmin[1] = 150; pent->v.absmin[2] = -50;

      Vector start(0, 0, 0);
      Vector end(0, 0, 200);
      WaypointAddLift(pent, start, end);

      ASSERT_INT(g_lifts_added, 0);
      ASSERT_INT(num_waypoints, 0);
   }
   PASS();

   TEST("rejects duplicate lift waypoints nearby");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pent = setup_entity("func_door", Vector(100, 200, 0));
      pent->v.absmax[0] = 150; pent->v.absmax[1] = 250; pent->v.absmax[2] = 50;
      pent->v.absmin[0] = 50;  pent->v.absmin[1] = 150; pent->v.absmin[2] = -50;

      Vector start(0, 0, 0);
      Vector end(0, 0, 200);
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 1);

      // Try to add another lift at same location
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 1); // should not increase
   }
   PASS();

   TEST("entity origin restored after call");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pent = setup_entity("func_door", Vector(100, 200, 0));
      pent->v.absmax[0] = 150; pent->v.absmax[1] = 250; pent->v.absmax[2] = 50;
      pent->v.absmin[0] = 50;  pent->v.absmin[1] = 150; pent->v.absmin[2] = -50;

      Vector start(0, 0, 0);
      Vector end(0, 0, 200);
      WaypointAddLift(pent, start, end);

      ASSERT_TRUE(pent->v.origin == Vector(100, 200, 0));
      ASSERT_TRUE(pent->v.absmax == Vector(150, 250, 50));
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFindNearest
// ============================================================

static int test_WaypointFindNearest(void)
{
   printf("WaypointFindNearest:\n");

   TEST("empty waypoints returns -1");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      ASSERT_INT(WaypointFindNearest(Vector(0,0,0), Vector(0,0,17), pEntity, 9999.0, FALSE), -1);
   }
   PASS();

   TEST("returns nearest waypoint within range");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(100,0,0), 0, 0);
      setup_waypoint(1, Vector(50,0,0), 0, 0);
      int idx = WaypointFindNearest(Vector(0,0,0), Vector(0,0,17), pEntity, 9999.0, FALSE);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("skips deleted and aiming waypoints");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(50,0,0), W_FL_DELETED, 0);
      setup_waypoint(1, Vector(60,0,0), W_FL_AIMING, 0);
      setup_waypoint(2, Vector(200,0,0), 0, 0);
      int idx = WaypointFindNearest(Vector(0,0,0), Vector(0,0,17), pEntity, 9999.0, FALSE);
      ASSERT_INT(idx, 2);
   }
   PASS();

   TEST("respects range limit");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(500,0,0), 0, 0);
      int idx = WaypointFindNearest(Vector(0,0,0), Vector(0,0,17), pEntity, 200.0, FALSE);
      ASSERT_INT(idx, -1);
   }
   PASS();

   TEST("trace-blocked waypoint skipped");
   reset_waypoint_state();
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      ptr->flFraction = 0.5f;
   };
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(100,0,0), 0, 0);
      int idx = WaypointFindNearest(Vector(0,0,0), Vector(0,0,17), pEntity, 9999.0, FALSE);
      ASSERT_INT(idx, -1);
   }
   PASS();

   TEST("off ladder: skips ladders and what is above");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(50,0,0), W_FL_LADDER, 0);
      setup_waypoint(1, Vector(0,0,49), 0, 0);
      ASSERT_INT(WaypointFindNearestOffLadder(pEntity, 9999.0), -1);
      ASSERT_INT(WaypointFindNearest(pEntity, 9999.0), 1);
      setup_waypoint(2, Vector(200,0,48), 0, 0);
      setup_waypoint(3, Vector(300,0,-200), 0, 0);
      ASSERT_INT(WaypointFindNearestOffLadder(pEntity, 9999.0), 2);
      ASSERT_INT(WaypointFindNearestOffLadder(pEntity, 150.0), -1);
   }
   PASS();

   TEST("b_traceline selects TraceLine vs TraceHull");
   reset_waypoint_state();
   {
      static int trace_line_called;
      static int trace_hull_called;
      trace_line_called = 0;
      trace_hull_called = 0;

      mock_trace_line_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         trace_line_called++;
         memset(ptr, 0, sizeof(*ptr));
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      };
      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         trace_hull_called++;
         memset(ptr, 0, sizeof(*ptr));
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      };

      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(100,0,0), 0, 0);

      WaypointFindNearest(Vector(0,0,0), Vector(0,0,17), pEntity, 9999.0, TRUE);
      ASSERT_TRUE(trace_line_called > 0);
      ASSERT_INT(trace_hull_called, 0);

      trace_line_called = 0;
      trace_hull_called = 0;
      WaypointFindNearest(Vector(0,0,0), Vector(0,0,17), pEntity, 9999.0, FALSE);
      ASSERT_INT(trace_line_called, 0);
      ASSERT_TRUE(trace_hull_called > 0);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFindReachable
// ============================================================

static int test_WaypointFindReachable(void)
{
   printf("WaypointFindReachable:\n");

   TEST("empty waypoints returns -1");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0,0,0);
      pEntity->v.view_ofs = Vector(0,0,17);
      ASSERT_INT(WaypointFindReachable(pEntity, 9999.0), -1);
   }
   PASS();

   TEST("returns nearest reachable waypoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0,0,0);
      pEntity->v.view_ofs = Vector(0,0,17);
      setup_waypoint(0, Vector(200,0,0), 0, 0);
      setup_waypoint(1, Vector(100,0,0), 0, 0);
      int idx = WaypointFindReachable(pEntity, 9999.0);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("skips deleted and aiming waypoints");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0,0,0);
      pEntity->v.view_ofs = Vector(0,0,17);
      setup_waypoint(0, Vector(50,0,0), W_FL_DELETED, 0);
      setup_waypoint(1, Vector(60,0,0), W_FL_AIMING, 0);
      setup_waypoint(2, Vector(100,0,0), 0, 0);
      int idx = WaypointFindReachable(pEntity, 9999.0);
      ASSERT_INT(idx, 2);
   }
   PASS();

   TEST("visible but unreachable waypoint skipped");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0,0,0);
      pEntity->v.view_ofs = Vector(0,0,17);
      // Distance > REACHABLE_RANGE: visible but WaypointReachable returns FALSE
      setup_waypoint(0, Vector(REACHABLE_RANGE + 1, 0, 0), 0, 0);
      int idx = WaypointFindReachable(pEntity, 9999.0);
      ASSERT_INT(idx, -1);
   }
   PASS();

   TEST("returns -1 when min_distance > range");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0,0,0);
      pEntity->v.view_ofs = Vector(0,0,17);
      setup_waypoint(0, Vector(200,0,0), 0, 0);
      // Waypoint at 200 is reachable but range cutoff is 100
      int idx = WaypointFindReachable(pEntity, 100.0);
      ASSERT_INT(idx, -1);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFindItem
// ============================================================

// Engine measures the distance to the box of entity.
static edict_t *find_entity_box_in_sphere(edict_t *pentStart, const float *origin, float radius)
{
   edict_t *pWorld = INDEXENT(0);

   for (int i = pentStart ? ENTINDEX(pentStart) + 1 : 1; i < MOCK_MAX_EDICTS; i++)
   {
      edict_t *e = pWorld + i;
      if (e->v.classname == 0)
         continue;

      const qboolean is_model = e->v.solid == SOLID_BSP;
      const Vector v_min = is_model ? e->v.absmin : e->v.origin;
      const Vector v_max = is_model ? e->v.absmax : e->v.origin;
      Vector v_away;
      for (int j = 0; j < 3; j++)
         v_away[j] = origin[j] - fmaxf(v_min[j], fminf(v_max[j], origin[j]));

      if (v_away.Length() <= radius)
         return e;
   }

   return pWorld;
}

// Charger on a wall, like other brush models it has no origin.
static edict_t *setup_charger(const char *classname)
{
   reset_waypoint_state();
   box_world_reset();
   g_engfuncs.pfnFindEntityInSphere = find_entity_box_in_sphere;

   edict_t *e = setup_entity(classname, Vector(0, 0, 0));
   e->v.solid = SOLID_BSP;
   e->v.absmin = e->v.mins = Vector(484, 0, 20);
   e->v.absmax = e->v.maxs = Vector(516, 8, 60);
   e->v.size = e->v.maxs - e->v.mins;
   box_edicts[num_boxes] = e;
   add_box(484, 0, 20, 516, 8, 60);
   return e;
}

static int test_WaypointFindItem(void)
{
   printf("WaypointFindItem:\n");

   TEST("no entities returns NULL");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   ASSERT_PTR_NULL(WaypointFindItem(0));
   PASS();

   TEST("finds healthkit near W_FL_HEALTH waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   {
      edict_t *e = setup_entity("item_healthkit", Vector(10, 0, 0));
      edict_t *result = WaypointFindItem(0);
      ASSERT_PTR_EQ(result, e);
   }
   PASS();

   TEST("finds battery near W_FL_ARMOR waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_ARMOR, 0);
   {
      edict_t *e = setup_entity("item_battery", Vector(10, 0, 0));
      edict_t *result = WaypointFindItem(0);
      ASSERT_PTR_EQ(result, e);
   }
   PASS();

   TEST("ignores entity when waypoint flag does not match");
   reset_waypoint_state();
   // Waypoint has W_FL_ARMOR but entity is item_healthkit
   setup_waypoint(0, Vector(0,0,0), W_FL_ARMOR, 0);
   setup_entity("item_healthkit", Vector(10, 0, 0));
   ASSERT_PTR_NULL(WaypointFindItem(0));
   PASS();

   TEST("trace-blocked entity ignored");
   reset_waypoint_state();
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      ptr->flFraction = 0.5f;
   };
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   setup_entity("item_healthkit", Vector(10, 0, 0));
   ASSERT_PTR_NULL(WaypointFindItem(0));
   PASS();

   TEST("EF_NODRAW entity ignored");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   {
      edict_t *e = setup_entity("item_healthkit", Vector(10, 0, 0));
      e->v.effects |= EF_NODRAW;
      ASSERT_PTR_NULL(WaypointFindItem(0));
   }
   PASS();

   TEST("finds func_healthcharger near W_FL_HEALTH waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   {
      edict_t *e = setup_entity("func_healthcharger", Vector(10, 0, 0));
      edict_t *result = WaypointFindItem(0);
      ASSERT_PTR_EQ(result, e);
   }
   PASS();

   TEST("func_healthcharger ignored without W_FL_HEALTH flag");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_ARMOR, 0);
   setup_entity("func_healthcharger", Vector(10, 0, 0));
   ASSERT_PTR_NULL(WaypointFindItem(0));
   PASS();

   TEST("finds func_recharge near W_FL_ARMOR waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_ARMOR, 0);
   {
      edict_t *e = setup_entity("func_recharge", Vector(10, 0, 0));
      edict_t *result = WaypointFindItem(0);
      ASSERT_PTR_EQ(result, e);
   }
   PASS();

   TEST("chargers are searched from their real position");
   for (int i = 0; i < 2; i++)
   {
      edict_t *e = setup_charger(i ? "func_recharge" : "func_healthcharger");
      const int flag = i ? W_FL_ARMOR : W_FL_HEALTH;

      setup_waypoint(0, Vector(500, 30, 36), flag, 0);
      ASSERT_PTR_EQ(WaypointFindItem(0), e);

      // battery is nearer than the charger
      edict_t *pBattery = setup_entity("item_battery", Vector(500, 20, 36));
      ASSERT_PTR_EQ(WaypointFindItem(0), i ? pBattery : e);
      pBattery->v.origin = Vector(500, 65, 36);
      ASSERT_PTR_EQ(WaypointFindItem(0), e);

      // wall between waypoint and charger
      add_box(400, 10, 0, 600, 12, 100);
      ASSERT_PTR_EQ(WaypointFindItem(0), i ? pBattery : NULL);
   }
   PASS();

   TEST("waypoint search finds chargers");
   for (int i = 0; i < 4; i++)
   {
      setup_charger((i & 1) ? "func_recharge" : "func_healthcharger");
      if (i & 2)
         add_box(400, 10, 0, 600, 12, 100);
      setup_waypoint(0, Vector(500, 30, 36), 0, 0);
      WaypointSearchItems(NULL, waypoints[0].origin, 0);
      ASSERT_INT(waypoints[0].flags, (i & 2) ? 0 : (i & 1) ? W_FL_ARMOR : W_FL_HEALTH);
   }
   PASS();

   TEST("func_recharge ignored without W_FL_ARMOR flag");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   setup_entity("func_recharge", Vector(10, 0, 0));
   ASSERT_PTR_NULL(WaypointFindItem(0));
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAdd
// ============================================================

static int test_WaypointAdd(void)
{
   printf("WaypointAdd:\n");

   TEST("basic add at player origin");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(100, 200, 50);
      WaypointAdd(pEntity);
      ASSERT_INT(num_waypoints, 1);
      ASSERT_TRUE(waypoints[0].origin.x == 100.0f);
      ASSERT_TRUE(waypoints[0].origin.y == 200.0f);
      ASSERT_TRUE(waypoints[0].origin.z == 50.0f);
      ASSERT_INT(g_waypoint_updated, TRUE);
   }
   PASS();

   TEST("reuses deleted slot");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      setup_waypoint(0, Vector(0,0,0), W_FL_DELETED, 0);
      setup_waypoint(1, Vector(100,0,0), 0, 0);
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(50, 50, 50);
      WaypointAdd(pEntity);
      // Should reuse slot 0 (was deleted)
      ASSERT_INT(num_waypoints, 2);
      ASSERT_TRUE(!(waypoints[0].flags & W_FL_DELETED));
      ASSERT_TRUE(waypoints[0].origin.x == 50.0f);
   }
   PASS();

   TEST("returns silently when MAX_WAYPOINTS reached");
   reset_waypoint_state();
   {
      // Fill all slots with non-deleted waypoints
      num_waypoints = MAX_WAYPOINTS;
      for (int i = 0; i < MAX_WAYPOINTS; i++)
         waypoints[i].flags = 0;
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0,0,0);
      g_waypoint_updated = FALSE;
      WaypointAdd(pEntity);
      ASSERT_INT(num_waypoints, MAX_WAYPOINTS);
      ASSERT_INT(g_waypoint_updated, FALSE);
   }
   PASS();

   TEST("ladder detection via MOVETYPE_FLY");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(100, 0, 0);
      pEntity->v.movetype = MOVETYPE_FLY;
      WaypointAdd(pEntity);
      ASSERT_TRUE(waypoints[0].flags & W_FL_LADDER);
   }
   PASS();

   TEST("crouch detection when blocked above");
   reset_waypoint_state();
   {
      // Block upward duck trace, pass everything else
      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         memset(ptr, 0, sizeof(*ptr));
         if (v2[2] > v1[2])
         {
            // Upward trace (duck check): blocked
            ptr->flFraction = 0.5f;
            ptr->fAllSolid = TRUE;
         }
         else if (v2[2] < v1[2] - 500.0f)
         {
            // Ground probes
            ptr->flFraction = 0.01f;
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
         }
         else
         {
            ptr->flFraction = 1.0f;
            ptr->vecEndPos[0] = v2[0];
            ptr->vecEndPos[1] = v2[1];
            ptr->vecEndPos[2] = v2[2];
         }
      };

      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(100, 0, 50);
      pEntity->v.flags = FL_DUCKING | FL_ONGROUND;
      WaypointAdd(pEntity);
      ASSERT_TRUE(waypoints[0].flags & W_FL_CROUCH);
      // Origin stays at player origin when crouching
      ASSERT_TRUE(waypoints[0].origin.z == 50.0f);
   }
   PASS();

   TEST("no crouch when room above");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(100, 0, 50);
      pEntity->v.flags = FL_DUCKING | FL_ONGROUND;
      WaypointAdd(pEntity);
      ASSERT_TRUE(!(waypoints[0].flags & W_FL_CROUCH));
      // Origin z raised by 18 (36/2) when room to stand
      ASSERT_TRUE(waypoints[0].origin.z == 68.0f);
   }
   PASS();

   TEST("item search sets flags on waypoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(100, 0, 50);
      setup_entity("item_healthkit", Vector(110, 0, 50));
      WaypointAdd(pEntity);
      ASSERT_TRUE(waypoints[0].flags & W_FL_HEALTH);
   }
   PASS();

   TEST("updates players[].last_waypoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(100, 0, 50);
      int player_idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      ASSERT_INT(players[player_idx].last_waypoint, -1);
      WaypointAdd(pEntity);
      ASSERT_INT(players[player_idx].last_waypoint, 0);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAddSpawnObjects
// ============================================================

static int test_WaypointAddSpawnObjects(void)
{
   printf("WaypointAddSpawnObjects:\n");

   TEST("no-op when g_auto_waypoint=FALSE");
   reset_waypoint_state();
   g_auto_waypoint = FALSE;
   num_spawnpoints = 1;
   spawnpoints[0].origin = Vector(100, 200, 50);
   spawnpoints[0].flags = W_FL_HEALTH | W_FL_SPAWNADD;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 0);
   // Spawnpoints NOT cleared (early return)
   ASSERT_INT(num_spawnpoints, 1);
   PASS();

   TEST("no-op when num_spawnpoints=0");
   reset_waypoint_state();
   g_auto_waypoint = TRUE;
   num_spawnpoints = 0;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 0);
   PASS();

   TEST("merges flags into existing nearby waypoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      setup_waypoint(0, Vector(100, 200, 50), W_FL_HEALTH, 0);
      // Spawnpoint within 50 units of existing waypoint
      num_spawnpoints = 1;
      spawnpoints[0].origin = Vector(100, 200, 51);
      spawnpoints[0].flags = W_FL_ARMOR | W_FL_SPAWNADD;
      spawnpoints[0].itemflags = 0x10;
      WaypointAddSpawnObjects();
      // Flags merged, no new waypoint
      ASSERT_INT(num_waypoints, 1);
      ASSERT_TRUE(waypoints[0].flags & W_FL_HEALTH);
      ASSERT_TRUE(waypoints[0].flags & W_FL_ARMOR);
      ASSERT_INT(waypoints[0].itemflags, 0x10);
   }
   PASS();

   TEST("only changed flags are counted as updated");
   reset_waypoint_state();
   {
      static int num_messages;
      g_engfuncs.pfnServerPrint = [](const char *msg) { num_messages += strstr(msg, "map-object based") != NULL; };

      num_messages = 0;
      setup_waypoint(0, Vector(100, 200, 50), W_FL_HEALTH | W_FL_WEAPON | W_FL_SPAWNADD, W_IFL_GAUSS | W_IFL_RPG);
      for (int i = 0; i < 3; i++)
      {
         num_spawnpoints = 1;
         spawnpoints[0].origin = waypoints[0].origin;
         spawnpoints[0].flags = W_FL_WEAPON | W_FL_SPAWNADD | (i == 1 ? W_FL_ARMOR : 0);
         spawnpoints[0].itemflags = (i == 2) ? W_IFL_EGON : W_IFL_GAUSS;
         WaypointAddSpawnObjects();
         ASSERT_INT(num_messages, i);
      }
   }
   PASS();

   TEST("creates new waypoint from spawnpoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      num_spawnpoints = 1;
      spawnpoints[0].origin = Vector(100, 200, 50);
      spawnpoints[0].flags = W_FL_HEALTH | W_FL_SPAWNADD;
      spawnpoints[0].itemflags = 0x42;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, 1);
      ASSERT_TRUE(waypoints[0].origin.x == 100.0f);
      ASSERT_TRUE(waypoints[0].origin.y == 200.0f);
      ASSERT_TRUE(waypoints[0].origin.z == 50.0f);
      ASSERT_TRUE(waypoints[0].flags & W_FL_HEALTH);
      ASSERT_TRUE(waypoints[0].flags & W_FL_SPAWNADD);
      ASSERT_INT(waypoints[0].itemflags, 0x42);
   }
   PASS();

   TEST("creates paths for new waypoints");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      // Existing waypoint
      setup_waypoint(0, Vector(100, 200, 50), 0, 0);
      // Spawnpoint > 50 units away (no merge) but within REACHABLE_RANGE
      num_spawnpoints = 1;
      spawnpoints[0].origin = Vector(200, 200, 50);
      spawnpoints[0].flags = W_FL_HEALTH | W_FL_SPAWNADD;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, 2);
      // Paths should exist between wp0 and wp1
      ASSERT_TRUE(WaypointNumberOfPaths(0) >= 1);
      ASSERT_TRUE(WaypointNumberOfPaths(1) >= 1);
   }
   PASS();

   TEST("clears spawnpoints after processing");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      num_spawnpoints = 1;
      spawnpoints[0].origin = Vector(100, 200, 50);
      spawnpoints[0].flags = W_FL_HEALTH | W_FL_SPAWNADD;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_spawnpoints, 0);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointBlockList (WaypointAddBlock / WaypointInBlockRadius)
// ============================================================

static int test_WaypointBlockList(void)
{
   printf("WaypointBlockList:\n");

   TEST("add and find block in radius");
   reset_waypoint_state();
   {
      Vector origin(100, 200, 50);
      WaypointAddBlock(origin);
      // Nearby point (within 800 units, default trace passes)
      ASSERT_INT(WaypointInBlockRadius(Vector(110, 200, 50)), TRUE);
   }
   PASS();

   TEST("out of range returns FALSE");
   reset_waypoint_state();
   {
      Vector origin(0, 0, 0);
      WaypointAddBlock(origin);
      // Point > 800 units away
      ASSERT_INT(WaypointInBlockRadius(Vector(900, 0, 0)), FALSE);
   }
   PASS();

   TEST("trace-blocked returns FALSE");
   reset_waypoint_state();
   mock_trace_hull_fn = [](const float *v1, const float *v2,
                           int fNoMonsters, int hullNumber,
                           edict_t *pentToSkip, TraceResult *ptr)
   {
      memset(ptr, 0, sizeof(*ptr));
      // Block visibility: fraction < 1, no solid flags
      ptr->flFraction = 0.5f;
   };
   {
      Vector origin(100, 200, 50);
      WaypointAddBlock(origin);
      // Within range but trace blocked
      ASSERT_INT(WaypointInBlockRadius(Vector(110, 200, 50)), FALSE);
   }
   PASS();

   TEST("full block_list is no-op");
   reset_waypoint_state();
   {
      // Fill block list to capacity
      for (int i = 0; i < block_list_size; i++)
         WaypointAddBlock(Vector((float)i, 0, 0));
      ASSERT_INT(block_list_endlist, block_list_size);
      // Extra add should not crash
      WaypointAddBlock(Vector(99999, 0, 0));
      ASSERT_INT(block_list_endlist, block_list_size);
      // Existing entries still work
      ASSERT_INT(WaypointInBlockRadius(Vector(0, 0, 0)), TRUE);
   }
   PASS();

   TEST("empty block list returns FALSE");
   reset_waypoint_state();
   {
      ASSERT_INT(WaypointInBlockRadius(Vector(100, 200, 50)), FALSE);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointSlowFloydsHelpers (WaypointSlowFloydsStop / WaypointSlowFloydsState)
// ============================================================

static int test_WaypointSlowFloydsHelpers(void)
{
   printf("WaypointSlowFloydsHelpers:\n");

   TEST("initial state is -1");
   reset_waypoint_state();
   WaypointSlowFloydsStop();
   ASSERT_INT(WaypointSlowFloydsState(), -1);
   PASS();

   TEST("state tracks activation");
   reset_waypoint_state();
   slow_floyds.state = 0;
   ASSERT_INT(WaypointSlowFloydsState(), 0);
   slow_floyds.state = 5;
   ASSERT_INT(WaypointSlowFloydsState(), 5);
   PASS();

   TEST("stop resets state to -1");
   reset_waypoint_state();
   slow_floyds.state = 3;
   ASSERT_INT(WaypointSlowFloydsState(), 3);
   WaypointSlowFloydsStop();
   ASSERT_INT(WaypointSlowFloydsState(), -1);
   PASS();

   TEST("map change without .wpt stops running calculation");
   reset_waypoint_state();
   for (int i = 0; i < 40; i++)
      setup_waypoint(i, Vector(100 * i, 0, 0), 0, 0);
   for (int i = 0; i < 39; i++)
      setup_path(i, i + 1);
   g_waypoint_paths = TRUE;
   WaypointRouteInit(TRUE);
   for (int i = 0; i < 50; i++)
      WaypointSlowFloyds();
   ASSERT_INT(WaypointSlowFloydsState(), 1);
   WaypointInit();
   gpGlobals->mapname = (string_t)(long)"no_such_map";
   ASSERT_INT(WaypointLoad(NULL), FALSE);
   ASSERT_INT(WaypointSlowFloydsState(), -1);
   ASSERT_INT(WaypointSlowFloyds(), -1);
   PASS();

   TEST("WaypointRouteInit without waypoints stops running calculation");
   reset_waypoint_state();
   slow_floyds.state = 1;
   WaypointRouteInit(FALSE);
   ASSERT_INT(WaypointSlowFloydsState(), -1);
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointDrawBeam
// ============================================================

static int msg_begin_call_count = 0;
static void counting_pfnMessageBegin(int msg_dest, int msg_type,
                                     const float *pOrigin, edict_t *ed)
{
   msg_begin_call_count++;
   (void)msg_dest; (void)msg_type; (void)pOrigin; (void)ed;
}

static int test_WaypointDrawBeam(void)
{
   printf("WaypointDrawBeam:\n");

   TEST("no-op when g_waypoint_on=FALSE");
   reset_waypoint_state();
   g_waypoint_on = FALSE;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      WaypointDrawBeam(pEntity, Vector(0,0,0), Vector(100,0,0),
                       30, 0, 255, 0, 0, 250, 5);
      ASSERT_INT(msg_begin_call_count, 0);
   }
   PASS();

   TEST("sends message when g_waypoint_on=TRUE");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      WaypointDrawBeam(pEntity, Vector(0,0,0), Vector(100,0,0),
                       30, 0, 255, 0, 0, 250, 5);
      ASSERT_TRUE(msg_begin_call_count > 0);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointRouteInit
// ============================================================

static int test_waypoint_searches_reset(void)
{
   TEST("jumps and camping places are searched again when waypoints change");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   setup_waypoint(1, Vector(100, 0, 0), 0, 0);

   jump_links_reset_count = camp_spots_reset_count = 0;
   WaypointRouteInit(TRUE);
   ASSERT_TRUE(jump_links_reset_count > 0 && camp_spots_reset_count > 0);

   jump_links_reset_count = camp_spots_reset_count = 0;
   WaypointInit();
   ASSERT_TRUE(jump_links_reset_count > 0 && camp_spots_reset_count > 0);

   PASS();
   return 0;
}

static int test_WaypointRouteInit(void)
{
   printf("WaypointRouteInit:\n");

   TEST("ForceRebuild with 0 waypoints is early return");
   reset_waypoint_state();
   num_waypoints = 0;
   shortest_path = NULL;
   from_to = NULL;
   WaypointRouteInit(TRUE);
   ASSERT_PTR_NULL(shortest_path);
   ASSERT_PTR_NULL(from_to);
   ASSERT_INT(wp_matrix_initialized, FALSE);
   PASS();

   TEST("ForceRebuild calculates matrix from paths");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      // 3 waypoints in a chain: 0->1->2
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_waypoint(2, Vector(200, 0, 0), 0, 0);
      setup_path(0, 1);
      setup_path(1, 2);
      WaypointRouteInit(TRUE);
      // Should have assigned arrays
      ASSERT_PTR_NOT_NULL(shortest_path);
      ASSERT_PTR_NOT_NULL(from_to);
      ASSERT_INT(route_num_waypoints, 3);
      // Direct path 0->1 distance = 100
      ASSERT_TRUE(shortest_path[0 * 3 + 1] == 100);
      // Direct path 1->2 distance = 100
      ASSERT_TRUE(shortest_path[1 * 3 + 2] == 100);
      // Diagonal = 0
      ASSERT_TRUE(shortest_path[0 * 3 + 0] == 0);
      // slow_floyds activated
      ASSERT_INT(slow_floyds.state, 0);
      ASSERT_INT(wp_matrix_initialized, FALSE);
   }
   PASS();

   TEST("ForceRebuild caps distance at WAYPOINT_MAX_DISTANCE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      // Two waypoints > WAYPOINT_MAX_DISTANCE apart, connected by lift path
      // WAYPOINT_MAX_DISTANCE = USHRT_MAX-1 = 65534
      setup_waypoint(0, Vector(0, 0, 0), W_FL_LIFT_START, 0);
      setup_waypoint(1, Vector(0, 0, 66000), W_FL_LIFT_END, 0);
      setup_path(0, 1);
      WaypointRouteInit(TRUE);
      // Distance = 66000 > WAYPOINT_MAX_DISTANCE, should be capped
      ASSERT_TRUE(shortest_path[0 * 2 + 1] == WAYPOINT_MAX_DISTANCE);
   }
   PASS();

   TEST("ForceRebuild skips non-lift paths beyond REACHABLE_RANGE");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   gpGlobals->mapname = (string_t)(long)"testmap";
   {
      // Two normal waypoints beyond REACHABLE_RANGE with path
      float far_dist = REACHABLE_RANGE + 100;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(far_dist, 0, 0), 0, 0);
      setup_path(0, 1);
      WaypointRouteInit(TRUE);
      // Distance > REACHABLE_RANGE for non-lift: should NOT be stored
      ASSERT_TRUE(shortest_path[0 * 2 + 1] == WAYPOINT_UNREACHABLE);
   }
   PASS();

   TEST("file load: valid .matrix file");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // Create waypoints + paths and save .wpt
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_waypoint(2, Vector(200, 0, 0), 0, 0);
      setup_path(0, 1);
      setup_path(1, 2);
      g_waypoint_paths = TRUE;
      g_waypoint_updated = TRUE;
      WaypointSave();

      // Set up a known matrix and save it
      setup_route_matrix(3);
      shortest_path[0 * 3 + 1] = 100;
      shortest_path[0 * 3 + 2] = 200;
      shortest_path[1 * 3 + 2] = 100;
      from_to[0 * 3 + 1] = 1;
      from_to[0 * 3 + 2] = 1;
      from_to[1 * 3 + 2] = 2;
      WaypointSaveFloydsMatrix();

      // Reset and reload via WaypointRouteInit with ForceRebuild=FALSE
      shortest_path = NULL;
      from_to = NULL;
      wp_matrix_initialized = FALSE;
      WaypointRouteInit(FALSE);

      ASSERT_INT(wp_matrix_initialized, TRUE);
      ASSERT_PTR_NOT_NULL(shortest_path);
      ASSERT_PTR_NOT_NULL(from_to);
      ASSERT_TRUE(shortest_path[0 * 3 + 1] == 100);
      ASSERT_TRUE(shortest_path[0 * 3 + 2] == 200);
      ASSERT_TRUE(from_to[0 * 3 + 2] == 1);
   }
   leave_temp_dir();
   PASS();

   TEST("file load: cut second matrix is not taken into use");
   {
      const char *filename = "valve/addons/jk_botti/waypoints/testmap.matrix";
      enter_temp_dir();
      gzFile fp = gzopen(filename, "wb");
      gzwrite(fp, WAYPOINT_MATRIX_HEADER, 16);
      gzwrite(fp, waypoint_matrix_mem_array_shortest_path, 9 * sizeof(unsigned short));
      gzwrite(fp, "jkbotti_matrixB\0", 16);
      gzwrite(fp, waypoint_matrix_mem_array_from_to_array, 8 * sizeof(unsigned short));
      gzclose(fp);

      wp_matrix_initialized = FALSE;
      ASSERT_FALSE(WaypointRouteInitLoadCached(FALSE, 9));
      ASSERT_FALSE(wp_matrix_initialized);
      ASSERT_PTR_NULL(from_to);
      unlink(filename);
      leave_temp_dir();
   }
   PASS();

   TEST("file load: falls back when no .matrix file");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // Save .wpt only, delete any .matrix
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_path(0, 1);
      g_waypoint_paths = TRUE;
      g_waypoint_updated = TRUE;
      WaypointSave();

      // Remove .matrix file if exists
      char matfile[512];
      snprintf(matfile, sizeof(matfile),
               "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      unlink(matfile);

      shortest_path = NULL;
      from_to = NULL;
      wp_matrix_initialized = FALSE;
      WaypointRouteInit(FALSE);

      // Should fall through to calculation
      ASSERT_INT(slow_floyds.state, 0);
      ASSERT_INT(wp_matrix_initialized, FALSE);
      ASSERT_PTR_NOT_NULL(shortest_path);
   }
   leave_temp_dir();
   PASS();

   TEST("file load: falls back on corrupt .matrix header");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // Save .wpt
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_path(0, 1);
      g_waypoint_paths = TRUE;
      g_waypoint_updated = TRUE;
      WaypointSave();

      // Write corrupt .matrix
      char matfile[512];
      snprintf(matfile, sizeof(matfile),
               "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      gzFile fp = gzopen(matfile, "wb");
      gzwrite(fp, "CORRUPT_HEADER!!", 16);
      gzclose(fp);

      shortest_path = NULL;
      from_to = NULL;
      wp_matrix_initialized = FALSE;
      WaypointRouteInit(FALSE);

      // Should fall back to calculation
      ASSERT_INT(slow_floyds.state, 0);
      ASSERT_INT(wp_matrix_initialized, FALSE);
   }
   leave_temp_dir();
   PASS();

   TEST("file load: recalculates .matrix of older version");
   reset_waypoint_state();
   WaypointSlowFloydsStop();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // Save .wpt
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_path(0, 1);
      g_waypoint_paths = TRUE;
      g_waypoint_updated = TRUE;
      WaypointSave();

      // Complete file, only first header is old
      char matfile[512];
      snprintf(matfile, sizeof(matfile),
               "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      gzFile fp = gzopen(matfile, "wb");
      const unsigned short items[4] = { 0, 100, 100, 0 };
      gzwrite(fp, "jkbotti_matrixA\0", 16);
      gzwrite(fp, items, sizeof(items));
      gzwrite(fp, "jkbotti_matrixB\0", 16);
      gzwrite(fp, items, sizeof(items));
      gzclose(fp);

      shortest_path = NULL;
      from_to = NULL;
      wp_matrix_initialized = FALSE;
      WaypointRouteInit(FALSE);

      // Should fall back to calculation
      ASSERT_INT(slow_floyds.state, 0);
      ASSERT_INT(wp_matrix_initialized, FALSE);
   }
   leave_temp_dir();
   PASS();

   TEST("file load: falls back on corrupt second .matrix header");
   reset_waypoint_state();
   WaypointSlowFloydsStop();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // Save .wpt
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_path(0, 1);
      g_waypoint_paths = TRUE;
      g_waypoint_updated = TRUE;
      WaypointSave();

      // Complete file, only second header is wrong
      char matfile[512];
      snprintf(matfile, sizeof(matfile),
               "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
      gzFile fp = gzopen(matfile, "wb");
      const unsigned short items[4] = { 0, 100, 100, 0 };
      gzwrite(fp, WAYPOINT_MATRIX_HEADER, 16);
      gzwrite(fp, items, sizeof(items));
      gzwrite(fp, "CORRUPT_HEADER!!", 16);
      gzwrite(fp, items, sizeof(items));
      gzclose(fp);

      shortest_path = NULL;
      from_to = NULL;
      wp_matrix_initialized = FALSE;
      WaypointRouteInit(FALSE);

      // Should fall back to calculation
      ASSERT_INT(slow_floyds.state, 0);
      ASSERT_INT(wp_matrix_initialized, FALSE);
   }
   leave_temp_dir();
   PASS();

   TEST("file load: falls back when .wpt newer than .matrix");
   reset_waypoint_state();
   WaypointSlowFloydsStop();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      // Create waypoints and save .wpt first
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_path(0, 1);
      g_waypoint_paths = TRUE;
      g_waypoint_updated = TRUE;

      // Save .matrix first (will be older)
      setup_route_matrix(2);
      WaypointSaveFloydsMatrix();

      // Make .wpt file explicitly newer using utimes
      {
         char matfile[512], wptfile[512];
         struct stat st;
         struct timeval times[2];

         snprintf(matfile, sizeof(matfile),
                  "%s/valve/addons/jk_botti/waypoints/testmap.matrix", test_tmpdir);
         stat(matfile, &st);

         // Save .wpt
         WaypointSave();

         // Set .wpt mtime to matrix mtime + 2 seconds
         snprintf(wptfile, sizeof(wptfile),
                  "%s/valve/addons/jk_botti/waypoints/testmap.wpt", test_tmpdir);
         times[0].tv_sec = st.st_mtime + 2;
         times[0].tv_usec = 0;
         times[1].tv_sec = st.st_mtime + 2;
         times[1].tv_usec = 0;
         utimes(wptfile, times);
      }

      shortest_path = NULL;
      from_to = NULL;
      wp_matrix_initialized = FALSE;
      WaypointRouteInit(FALSE);

      // .wpt newer -> recalculation
      ASSERT_INT(slow_floyds.state, 0);
      ASSERT_INT(wp_matrix_initialized, FALSE);
   }
   leave_temp_dir();
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAutowaypointing
// ============================================================

static int test_WaypointAutowaypointing(void)
{
   printf("WaypointAutowaypointing:\n");

   TEST("not on ground/ladder/water -> no add");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(500, 0, 0);
      // Not on ground, not flying (ladder), waterlevel=0
      pEntity->v.flags = 0;
      pEntity->v.movetype = MOVETYPE_WALK;
      pEntity->v.waterlevel = 0;
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   TEST("on moving platform -> no add");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(500, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      // Ground entity with speed > 0
      edict_t *platform = mock_alloc_edict();
      platform->v.speed = 100.0f;
      pEntity->v.groundentity = platform;
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   TEST("on train that stands or goes backwards -> no add");
   for (float speed = 0.0f; speed >= -100.0f; speed -= 100.0f)
   {
      reset_waypoint_state();
      mock_trace_hull_fn = trace_for_reachable;
      mock_trace_line_fn = trace_for_reachable;
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(500, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      pEntity->v.groundentity = setup_entity("func_tracktrain", Vector(500, 0, -36));
      pEntity->v.groundentity->v.speed = speed;
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_INT(num_waypoints, 1);
   }
   PASS();

   TEST("grapple movement -> no add");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(500, 0, 0);
      pEntity->v.flags = FL_IMMUNE_LAVA;
      pEntity->v.movetype = MOVETYPE_FLY;
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   TEST("adds when far from all reachable waypoints");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(300, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      players[idx].last_waypoint = -1;
      // Existing waypoint far away; target_distance=200, min_distance > 200
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      // Should have added a waypoint
      ASSERT_TRUE(num_waypoints > before);
   }
   PASS();

   TEST("no add when close to reachable waypoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(50, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      players[idx].last_waypoint = -1;
      // Waypoint at origin, player at 50 units -> min_distance = 50 < 200
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   TEST("ladder uses 65-unit target distance");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(0, 0, 100);
      pEntity->v.flags = 0; // not on ground
      pEntity->v.movetype = MOVETYPE_FLY; // on ladder
      players[idx].last_waypoint = -1;
      // Existing waypoint 100 units below (vertical on ladder)
      // target_distance=65, distance=100 >= 65, and no nearby reachable wp < 65
      // Need existing wpt to be reachable but > 65 away
      setup_waypoint(0, Vector(0, 0, 0), W_FL_LADDER, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_TRUE(num_waypoints > before);
   }
   PASS();

   TEST("links unreachable one-path waypoints");
   reset_waypoint_state();
   {
      // Custom trace: makes wp0 and wp1 unreachable to each other,
      // but both reachable from player position
      static Vector s_player_pos;
      s_player_pos = Vector(150, 0, 0);

      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         memset(ptr, 0, sizeof(*ptr));

         Vector src(v1[0], v1[1], v1[2]);
         Vector dst(v2[0], v2[1], v2[2]);

         // Ground probes: on ground
         if (v2[2] < v1[2] - 500.0f)
         {
            ptr->flFraction = 0.01f;
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
            return;
         }
         if (v2[2] < v1[2] - 40.0f && v2[2] > v1[2] - 60.0f)
         {
            ptr->flFraction = 0.01f;
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
            return;
         }

         // Block traces between wp0(0,0,0) and wp1(300,0,0)
         float src_to_0 = (src - Vector(0,0,0)).Length();
         float dst_to_300 = (dst - Vector(300,0,0)).Length();
         float src_to_300 = (src - Vector(300,0,0)).Length();
         float dst_to_0 = (dst - Vector(0,0,0)).Length();

         if ((src_to_0 < 1 && dst_to_300 < 1) ||
             (src_to_300 < 1 && dst_to_0 < 1))
         {
            // Block wp0<->wp1 visibility
            ptr->flFraction = 0.5f;
            ptr->fAllSolid = TRUE;
            return;
         }

         // Everything else visible
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      };
      mock_trace_line_fn = mock_trace_hull_fn;

      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = s_player_pos;
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      players[idx].last_waypoint = -1;

      // wp0 at 0,0,0 with 0 paths (onepath candidate)
      // wp1 at 300,0,0 (within 350 of wp0)
      // Both are reachable from player at 150,0,0
      // wp0 and wp1 are unreachable to each other
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(300, 0, 0), 0, 0);

      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      // Should have added a linking waypoint
      ASSERT_TRUE(num_waypoints > before);
   }
   PASS();

   TEST("route-cutting adds waypoint for long routes");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(150, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      players[idx].last_waypoint = -1;

      // Two waypoints reachable from player, both >= 64 units away
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(300, 0, 0), 0, 0);

      // Set up route matrix with long route between wp0 and wp1
      setup_route_matrix(2);
      shortest_path[0 * 2 + 1] = 2000; // > 1600
      from_to[0 * 2 + 1] = 1;
      shortest_path[1 * 2 + 0] = 2000;
      from_to[1 * 2 + 0] = 0;

      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      // Should have added a route-cutting waypoint
      ASSERT_TRUE(num_waypoints > before);
   }
   PASS();

   TEST("block prevents re-adding in same area");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(150, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      players[idx].last_waypoint = -1;

      // Two waypoints reachable from player, both >= 64 units away
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(300, 0, 0), 0, 0);

      setup_route_matrix(2);
      shortest_path[0 * 2 + 1] = 2000;
      from_to[0 * 2 + 1] = 1;
      shortest_path[1 * 2 + 0] = 2000;
      from_to[1 * 2 + 0] = 0;

      // Pre-block the player's area
      WaypointAddBlock(pEntity->v.origin);

      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      // Block prevents route-cutting waypoint addition
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointThink
// ============================================================

static int test_WaypointThink(void)
{
   printf("WaypointThink:\n");

   TEST("invalid player index returns immediately");
   reset_waypoint_state();
   {
      // edict at index 0 -> idx = -1 -> return
      edict_t fake;
      memset(&fake, 0, sizeof(fake));
      // mock_pfnIndexOfEdict returns 0 for unknown edicts
      int before = num_waypoints;
      WaypointThink(&fake);
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   TEST("auto-waypointing dispatched when enabled");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   g_auto_waypoint = TRUE;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(500, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      players[idx].last_waypoint = -1;
      // Existing waypoint far away
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointThink(pEntity);
      // Should have auto-added a waypoint
      ASSERT_TRUE(num_waypoints > before);
   }
   PASS();

   TEST("no auto-waypointing when disabled");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   g_auto_waypoint = FALSE;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(500, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointThink(pEntity);
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   TEST("display updates wp_display_time");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 0);
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      // Display time expired (0.0 + 1.0 < 100.0)
      wp_display_time[0] = 0.0f;
      WaypointThink(pEntity);
      // wp_display_time should be updated to current time
      ASSERT_TRUE(wp_display_time[0] == gpGlobals->time);
   }
   PASS();

   TEST("path drawing updates f_path_time");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   g_path_waypoint = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   f_path_time = 0.0f;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 0);
      // Waypoint within 50 units of player, with a path
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_path(0, 1);
      wp_display_time[0] = gpGlobals->time; // already displayed

      WaypointThink(pEntity);
      // f_path_time should be updated
      ASSERT_TRUE(f_path_time > 0.0f);
      ASSERT_TRUE(f_path_time == gpGlobals->time + 1.0f);
      ASSERT_INT(jump_links_shown, 0);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointThink beam colors
// ============================================================

static int test_WaypointThinkBeamColors(void)
{
   printf("WaypointThinkBeamColors:\n");

   TEST("crouch waypoint -> yellow beam");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 0);
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      wp_display_time[0] = 0.0f;
      WaypointThink(pEntity);
      ASSERT_TRUE(msg_begin_call_count > 0);
   }
   PASS();

   TEST("ladder waypoint -> purple beam");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 0);
      setup_waypoint(0, Vector(0, 0, 0), W_FL_LADDER, 0);
      wp_display_time[0] = 0.0f;
      WaypointThink(pEntity);
      ASSERT_TRUE(msg_begin_call_count > 0);
   }
   PASS();

   TEST("lift-start waypoint -> red beam");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 0);
      setup_waypoint(0, Vector(0, 0, 0), W_FL_LIFT_START, 0);
      wp_display_time[0] = 0.0f;
      WaypointThink(pEntity);
      ASSERT_TRUE(msg_begin_call_count > 0);
   }
   PASS();

   TEST("lift-end waypoint -> green beam");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 0);
      setup_waypoint(0, Vector(0, 0, 0), W_FL_LIFT_END, 0);
      wp_display_time[0] = 0.0f;
      WaypointThink(pEntity);
      ASSERT_TRUE(msg_begin_call_count > 0);
   }
   PASS();

   TEST("path drawing when g_path_waypoint=TRUE and paths exist");
   reset_waypoint_state();
   g_waypoint_on = TRUE;
   g_path_waypoint = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   f_path_time = 0.0f;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 0);
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      setup_waypoint(1, Vector(100, 0, 0), 0, 0);
      setup_path(0, 1);
      wp_display_time[0] = gpGlobals->time; // already displayed
      WaypointThink(pEntity);
      // Path beam should have been drawn
      ASSERT_TRUE(msg_begin_call_count > 0);
      ASSERT_TRUE(f_path_time == gpGlobals->time + 1.0f);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: CollectMapSpawnItems extra branches
// ============================================================

static int test_CollectMapSpawnItemsExtra(void)
{
   printf("CollectMapSpawnItems extra branches:\n");

   TEST("item_longjump sets W_FL_LONGJUMP");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *e = setup_entity("item_longjump", Vector(100, 200, 50));
      CollectMapSpawnItems(e);
      ASSERT_INT(num_spawnpoints, 1);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_LONGJUMP);
   }
   PASS();

   TEST("weapon with owner set -> skip");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *owner = mock_alloc_edict();
      edict_t *e = setup_entity("weapon_shotgun", Vector(100, 200, 50));
      e->v.owner = owner;
      CollectMapSpawnItems(e);
      // Owner is set, so weapon should be skipped
      ASSERT_INT(num_spawnpoints, 0);
   }
   PASS();

   TEST("weapon without owner -> W_FL_WEAPON");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *e = setup_entity("weapon_shotgun", Vector(100, 200, 50));
      e->v.owner = NULL;
      CollectMapSpawnItems(e);
      ASSERT_INT(num_spawnpoints, 1);
      ASSERT_TRUE(spawnpoints[0].flags & W_FL_WEAPON);
   }
   PASS();

   TEST("func_recharge sets W_FL_ARMOR with charger offset logic");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *e = setup_entity("func_recharge", Vector(100, 200, 50));
      // Set absmin/absmax so VecBModelOrigin works
      e->v.absmin[0] = 90;  e->v.absmin[1] = 190; e->v.absmin[2] = 40;
      e->v.absmax[0] = 110; e->v.absmax[1] = 210; e->v.absmax[2] = 60;
      CollectMapSpawnItems(e);
      // func_recharge uses the offset loop (8 offsets around it)
      // Each offset calls CollectMapSpawnItems recursively with offset_set=TRUE
      // After all offsets, spawnpoints should have W_FL_ARMOR entries
      ASSERT_TRUE(num_spawnpoints > 0);
      // At least one spawnpoint should have W_FL_ARMOR
      int found_armor = 0;
      for (int i = 0; i < num_spawnpoints; i++)
         if (spawnpoints[i].flags & W_FL_ARMOR)
            found_armor++;
      ASSERT_TRUE(found_armor > 0);
   }
   PASS();

   TEST("func_healthcharger sets W_FL_HEALTH with charger offset logic");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *e = setup_entity("func_healthcharger", Vector(100, 200, 50));
      e->v.absmin[0] = 90;  e->v.absmin[1] = 190; e->v.absmin[2] = 40;
      e->v.absmax[0] = 110; e->v.absmax[1] = 210; e->v.absmax[2] = 60;
      CollectMapSpawnItems(e);
      ASSERT_TRUE(num_spawnpoints > 0);
      int found_health = 0;
      for (int i = 0; i < num_spawnpoints; i++)
         if (spawnpoints[i].flags & W_FL_HEALTH)
            found_health++;
      ASSERT_TRUE(found_health > 0);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointSearchItems extra branches
// ============================================================

static int test_WaypointSearchItemsExtra(void)
{
   printf("WaypointSearchItems extra branches:\n");

   TEST("detects weapon item with itemflags");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *e = setup_entity("weapon_shotgun", Vector(10, 0, 0));
      e->v.owner = NULL;
      WaypointSearchItems(NULL, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_WEAPON);
      ASSERT_TRUE(waypoints[0].itemflags != 0);
   }
   PASS();

   TEST("weapon with owner ignored");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *owner = mock_alloc_edict();
      edict_t *e = setup_entity("weapon_shotgun", Vector(10, 0, 0));
      e->v.owner = owner;
      WaypointSearchItems(NULL, waypoints[0].origin, 0);
      ASSERT_TRUE(!(waypoints[0].flags & W_FL_WEAPON));
   }
   PASS();

   TEST("detects func_healthcharger");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *e = setup_entity("func_healthcharger", Vector(10, 0, 0));
      e->v.absmin[0] = 5;  e->v.absmin[1] = -5; e->v.absmin[2] = -5;
      e->v.absmax[0] = 15; e->v.absmax[1] = 5;  e->v.absmax[2] = 5;
      WaypointSearchItems(NULL, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_HEALTH);
   }
   PASS();

   TEST("detects func_recharge");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *e = setup_entity("func_recharge", Vector(10, 0, 0));
      e->v.absmin[0] = 5;  e->v.absmin[1] = -5; e->v.absmin[2] = -5;
      e->v.absmax[0] = 15; e->v.absmax[1] = 5;  e->v.absmax[2] = 5;
      WaypointSearchItems(NULL, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_ARMOR);
   }
   PASS();

   TEST("pEntity non-NULL -> ClientPrint for health");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *pEntity = mock_alloc_edict();
      mock_set_classname(pEntity, "player");
      setup_entity("item_healthkit", Vector(10, 0, 0));
      WaypointSearchItems(pEntity, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_HEALTH);
   }
   PASS();

   TEST("pEntity non-NULL -> ClientPrint for armor");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *pEntity = mock_alloc_edict();
      mock_set_classname(pEntity, "player");
      setup_entity("item_battery", Vector(10, 0, 0));
      WaypointSearchItems(pEntity, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_ARMOR);
   }
   PASS();

   TEST("pEntity non-NULL -> ClientPrint for ammo");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *pEntity = mock_alloc_edict();
      mock_set_classname(pEntity, "player");
      setup_entity("ammo_buckshot", Vector(10, 0, 0));
      WaypointSearchItems(pEntity, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_AMMO);
   }
   PASS();

   TEST("pEntity non-NULL -> ClientPrint for weapon");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *pEntity = mock_alloc_edict();
      mock_set_classname(pEntity, "player");
      edict_t *w = setup_entity("weapon_shotgun", Vector(10, 0, 0));
      w->v.owner = NULL;
      WaypointSearchItems(pEntity, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_WEAPON);
   }
   PASS();

   TEST("pEntity non-NULL -> ClientPrint for longjump");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), 0, 0);
   {
      edict_t *pEntity = mock_alloc_edict();
      mock_set_classname(pEntity, "player");
      setup_entity("item_longjump", Vector(10, 0, 0));
      WaypointSearchItems(pEntity, waypoints[0].origin, 0);
      ASSERT_TRUE(waypoints[0].flags & W_FL_LONGJUMP);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointFindNearestGoal item filtering
// ============================================================

static int test_WaypointFindNearestGoalItemFiltering(void)
{
   printf("WaypointFindNearestGoal item filtering:\n");

   TEST("EF_NODRAW item -> skip waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   {
      // Create a health item with EF_NODRAW
      edict_t *e = setup_entity("item_healthkit", Vector(10, 0, 0));
      e->v.effects |= EF_NODRAW;
      Vector src(0, 0, 0);
      // Should skip wp0 (health item has EF_NODRAW) and return wp1
      int idx = WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH | W_FL_HEALTH, 0, NULL, 0.0f, &src);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("item with frame>0 -> skip waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_WEAPON, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   {
      // Create a weapon item with frame > 0 (being picked up)
      edict_t *e = setup_entity("weapon_shotgun", Vector(10, 0, 0));
      e->v.owner = NULL;
      e->v.frame = 1.0f;
      Vector src(0, 0, 0);
      int idx = WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH | W_FL_WEAPON, 0, NULL, 0.0f, &src);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("NULL WaypointFindItem -> skip waypoint");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   {
      // No item entities exist, so WaypointFindItem returns NULL
      Vector src(0, 0, 0);
      int idx = WaypointFindNearestGoal(NULL, -1, W_FL_CROUCH | W_FL_HEALTH, 0, NULL, 0.0f, &src);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("other items at waypoint do not replace the wanted item");
   {
      const struct {
         const char *classname;
         int flag;
         int itemflag;
      } items[] = {
         { "item_healthkit", W_FL_HEALTH, 0 },
         { "item_battery", W_FL_ARMOR, 0 },
         { "item_longjump", W_FL_LONGJUMP, 0 },
         { "weapon_shotgun", W_FL_WEAPON, W_IFL_SHOTGUN },
         { "weapon_gauss", W_FL_WEAPON, W_IFL_GAUSS },
         { "ammo_buckshot", W_FL_AMMO, W_IFL_AMMO_BUCKSHOT },
         { "ammo_rpgclip", W_FL_AMMO, W_IFL_AMMO_RPG },
      };
      const int count = sizeof(items) / sizeof(items[0]);
      const Vector src(0, 0, 0);

      for (int taken = 0; taken < count; taken++)
      {
         reset_waypoint_state();
         for (int i = 0; i < count; i++)
         {
            setup_waypoint(0, Vector(0, 0, 0), waypoints[0].flags | items[i].flag, waypoints[0].itemflags | items[i].itemflag);
            edict_t *e = setup_entity(items[i].classname, Vector(10 + i, 0, 0));
            if (i == taken)
               e->v.effects |= EF_NODRAW;
         }

         for (int i = 0; i < count; i++)
         {
            int out[1];
            ASSERT_INT(WaypointFindNearestGoal(NULL, -1, items[i].flag, items[i].itemflag, NULL, 0.0f, &src), (i == taken) ? -1 : 0);
            ASSERT_INT(WaypointFindRandomGoal(out, 1, NULL, items[i].flag, items[i].itemflag, NULL), (i == taken) ? 0 : 1);
         }

         // any item is enough when nothing special is wanted
         ASSERT_INT(WaypointFindNearestGoal(NULL, -1, 0, 0, NULL, 0.0f, &src), 0);
         // ammo or weapon for it
         ASSERT_INT(WaypointFindNearestGoal(NULL, -1, W_FL_AMMO | W_FL_WEAPON, W_IFL_SHOTGUN | W_IFL_AMMO_BUCKSHOT, NULL, 0.0f, &src), 0);
      }
   }
   PASS();

   TEST("waypoint that matches by other flag needs any item");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0, 0, 0), W_FL_LIFT_START | W_FL_ARMOR, 0);
   {
      const Vector src(0, 0, 0);
      ASSERT_INT(WaypointFindNearestGoal(NULL, -1, W_FL_LIFT_START, 0, NULL, 0.0f, &src), -1);
      setup_entity("item_battery", Vector(10, 0, 0));
      ASSERT_INT(WaypointFindNearestGoal(NULL, -1, W_FL_LIFT_START, 0, NULL, 0.0f, &src), 0);
   }
   PASS();

   // Also test WaypointFindRandomGoal item filtering (same logic, different function)
   TEST("WaypointFindRandomGoal: NULL item -> skip");
   reset_waypoint_state();
   setup_waypoint(0, Vector(0,0,0), W_FL_HEALTH, 0);
   setup_waypoint(1, Vector(100,0,0), W_FL_CROUCH, 0);
   {
      int out[4];
      // wp0 has W_FL_HEALTH but no item entity -> filtered out
      // wp1 has W_FL_CROUCH -> passes (no item check needed)
      int count = WaypointFindRandomGoal(out, 4, NULL, W_FL_CROUCH | W_FL_HEALTH, 0, NULL);
      ASSERT_INT(count, 1);
      ASSERT_INT(out[0], 1);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointReachable water tracking
// ============================================================

static int test_WaypointReachableWater(void)
{
   printf("WaypointReachable water tracking:\n");

   TEST("water surface detection prevents false unreachable at pool edge");
   reset_waypoint_state();
   {
      // Source at z=0 in water, dest at z=20 in air.  Water surface at z=10.
      // Ground: z=-200 (deep pool) when x < 150, z=-5 (shallow) when x >= 150.
      // Without water surface detection, the height jump at the pool edge
      // (200 -> 25) exceeds 45 and returns FALSE.  With proper waterlevel,
      // effective heights are clamped and the path is reachable.
      mock_point_contents_fn = [](const float *origin) -> int {
         if (origin[2] < 10.0f)
            return CONTENTS_WATER;
         return CONTENTS_EMPTY;
      };

      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         memset(ptr, 0, sizeof(*ptr));
         // Ground probes (straight down 1000 units)
         if (v2[2] < v1[2] - 500.0f)
         {
            float ground_z = (v1[0] < 150.0f) ? -200.0f : -5.0f;
            float fall = v1[2] - ground_z;
            ptr->flFraction = fall / 1000.0f;
            if (ptr->flFraction > 1.0f) ptr->flFraction = 0.999f;
            if (ptr->flFraction < 0.001f) ptr->flFraction = 0.001f;
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = ground_z;
            return;
         }
         // Visibility and other traces: pass
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      };
      mock_trace_line_fn = mock_trace_hull_fn;

      Vector src(0, 0, 0);
      Vector dest(200, 0, 20);
      int result = WaypointReachable(src, dest, 0);
      ASSERT_INT(result, TRUE);
   }
   PASS();

   TEST("source in water, direction z <= 0 (no upward loop)");
   reset_waypoint_state();
   {
      // Source in water (x < 50), dest not in water (x >= 50)
      // Both at same z, so direction.z = 0, which skips the upward water
      // surface detection loop (line 2018 FALSE branch)
      mock_point_contents_fn = [](const float *origin) -> int {
         if (origin[0] < 50.0f)
            return CONTENTS_WATER;
         return CONTENTS_EMPTY;
      };

      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         memset(ptr, 0, sizeof(*ptr));
         // Ground probes (straight down 1000 units)
         if (v2[2] < v1[2] - 500.0f)
         {
            ptr->flFraction = 0.01f;
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
            return;
         }
         // Visibility and others: pass
         ptr->flFraction = 1.0f;
         ptr->vecEndPos[0] = v2[0];
         ptr->vecEndPos[1] = v2[1];
         ptr->vecEndPos[2] = v2[2];
      };
      mock_trace_line_fn = mock_trace_hull_fn;

      // Both at z=0, direction.z = 0
      // src (x=0) is WATER, dest (x=100) is EMPTY -> not both water
      // Enters water block (line 2011), but direction.z <= 0 skips upward loop
      Vector src(0, 0, 0);
      Vector dest(100, 0, 0);
      int result = WaypointReachable(src, dest, 0);
      ASSERT_INT(result, TRUE);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAutowaypointing extra branches
// ============================================================

static int test_WaypointAutowayExtraBranches(void)
{
   printf("WaypointAutowaypointing extra branches:\n");

   TEST("underwater player adds waypoint");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(300, 0, 0);
      pEntity->v.flags = 0; // not on ground
      pEntity->v.movetype = MOVETYPE_WALK;
      pEntity->v.waterlevel = 3; // fully submerged
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_TRUE(num_waypoints > before);
   }
   PASS();

   TEST("rotating platform -> no add");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(500, 0, 0);
      pEntity->v.flags = FL_ONGROUND;
      pEntity->v.movetype = MOVETYPE_WALK;
      edict_t *platform = mock_alloc_edict();
      platform->v.speed = 0.0f;
      platform->v.avelocity = Vector(0, 10, 0); // rotating
      pEntity->v.groundentity = platform;
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_INT(num_waypoints, before);
   }
   PASS();

   TEST("crouch waypoint auto-added when ducking");
   reset_waypoint_state();
   {
      // Block upward duck trace, pass everything else
      mock_trace_hull_fn = [](const float *v1, const float *v2,
                              int fNoMonsters, int hullNumber,
                              edict_t *pentToSkip, TraceResult *ptr)
      {
         memset(ptr, 0, sizeof(*ptr));
         if (v2[2] > v1[2])
         {
            // Upward trace (duck check): blocked
            ptr->flFraction = 0.5f;
            ptr->fAllSolid = TRUE;
         }
         else if (v2[2] < v1[2] - 500.0f)
         {
            // Ground probes
            ptr->flFraction = 0.01f;
            ptr->vecEndPos[0] = v1[0];
            ptr->vecEndPos[1] = v1[1];
            ptr->vecEndPos[2] = v1[2] + (v2[2] - v1[2]) * 0.01f;
         }
         else
         {
            ptr->flFraction = 1.0f;
            ptr->vecEndPos[0] = v2[0];
            ptr->vecEndPos[1] = v2[1];
            ptr->vecEndPos[2] = v2[2];
         }
      };
      mock_trace_line_fn = mock_trace_hull_fn;

      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(300, 0, 50);
      pEntity->v.flags = FL_ONGROUND | FL_DUCKING;
      pEntity->v.movetype = MOVETYPE_WALK;
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), 0, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_TRUE(num_waypoints > before);
      // The newly added waypoint should have W_FL_CROUCH
      // WaypointAdd checks FL_DUCKING and adds W_FL_CROUCH when can't stand
      ASSERT_TRUE(waypoints[num_waypoints - 1].flags & W_FL_CROUCH);
   }
   PASS();

   TEST("ladder auto-add sets W_FL_LADDER");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pEntity = mock_alloc_edict();
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      pEntity->v.origin = Vector(0, 0, 100);
      pEntity->v.flags = 0;
      pEntity->v.movetype = MOVETYPE_FLY; // on ladder
      players[idx].last_waypoint = -1;
      setup_waypoint(0, Vector(0, 0, 0), W_FL_LADDER, 0);
      int before = num_waypoints;
      WaypointAutowaypointing(idx, pEntity);
      ASSERT_TRUE(num_waypoints > before);
      ASSERT_TRUE(waypoints[num_waypoints - 1].flags & W_FL_LADDER);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointSave error path
// ============================================================

static int test_WaypointSaveError(void)
{
   printf("WaypointSave error paths:\n");

   TEST("save with no waypoint_updated -> no-op");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   g_waypoint_updated = FALSE;
   setup_waypoint(0, Vector(10, 20, 30), 0, 0);
   g_waypoint_paths = TRUE;
   {
      // Remove any existing file
      char filename[512];
      snprintf(filename, sizeof(filename),
               "%s/valve/addons/jk_botti/waypoints/testmap.wpt", test_tmpdir);
      unlink(filename);
   }
   WaypointSave();
   // File should not exist
   WaypointInit();
   ASSERT_INT(WaypointLoad(NULL), FALSE);
   leave_temp_dir();
   PASS();

   TEST("load with 0 waypoints succeeds");
   reset_waypoint_state();
   enter_temp_dir();
   gpGlobals->mapname = (string_t)(long)"testmap";
   g_waypoint_updated = TRUE;
   g_waypoint_paths = TRUE;
   // num_waypoints = 0, save should create file with 0 waypoints
   WaypointSave();
   WaypointInit();
   qboolean loaded = WaypointLoad(NULL);
   ASSERT_INT(loaded, TRUE);
   ASSERT_INT(num_waypoints, 0);
   leave_temp_dir();
   PASS();

   TEST("save without waypoints dir reports error, stays unsaved");
   reset_waypoint_state();
   static char last_print[512];
   last_print[0] = '\0';
   g_engfuncs.pfnServerPrint = [](const char *msg) { snprintf(last_print, sizeof(last_print), "%s", msg); };
   {
      // Don't enter_temp_dir - CWD has no valve/addons/jk_botti/waypoints/
      // so gzopen will fail
      gpGlobals->mapname = (string_t)(long)"errormap";
      g_waypoint_updated = TRUE;
      setup_waypoint(0, Vector(10, 20, 30), 0, 0);
      WaypointSave();
      ASSERT_STR(last_print, "[jk_botti] Error: could not open waypoint file for writing: "
                             "valve/addons/jk_botti/waypoints/errormap.wpt\n");
      ASSERT_INT(g_waypoint_updated, TRUE);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAddLift repairs existing waypoints
// ============================================================

static edict_t *setup_lift_waypoints(int start_flags, int end_flags)
{
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;

   edict_t *pent = setup_entity("func_door", Vector(0, 0, 0));
   pent->v.absmin = Vector(-50, -50, -50);
   pent->v.absmax = Vector(50, 50, 50);
   pent->v.size = Vector(100, 100, 100);

   waypoints[0].origin = Vector(0, 0, 86);
   waypoints[0].flags = start_flags;
   waypoints[1].origin = Vector(0, 0, 286);
   waypoints[1].flags = end_flags;
   waypoints[2].origin = Vector(100, 0, 286);
   num_waypoints = 3;
   return pent;
}

// moves to +x are blocked
static void trace_one_way(const float *v1, const float *v2, int fNoMonsters, int hullNumber,
                          edict_t *pentToSkip, TraceResult *ptr)
{
   trace_for_reachable(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
   if (v2[0] > v1[0] + 1.0f)
      ptr->flFraction = 0.5f;
}

static int test_WaypointAddLiftRepair(void)
{
   const Vector start(0, 0, 0), end(0, 0, 200);

   printf("WaypointAddLift repairs:\n");

   TEST("missing paths are added to existing waypoints");
   {
      edict_t *pent = setup_lift_waypoints(W_FL_LIFT_START, W_FL_LIFT_END);
      WaypointAddLift(pent, start, end);
      ASSERT_INT(num_waypoints, 3);
      ASSERT_INT(g_lifts_added, 1);
      ASSERT_TRUE(g_waypoint_updated);
      ASSERT_TRUE(WaypointHasPath(0, 1));
      ASSERT_TRUE(WaypointHasPath(1, 2));
      ASSERT_FALSE(WaypointHasPath(2, 1));

      // nothing to do for the second time
      g_waypoint_updated = FALSE;
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 1);
      ASSERT_FALSE(g_waypoint_updated);
   }
   PASS();

   TEST("missing way to existing lift start is added");
   {
      edict_t *pent = setup_lift_waypoints(W_FL_LIFT_START, W_FL_LIFT_END);
      waypoints[3].origin = Vector(100, 0, 86);
      num_waypoints = 4;
      WaypointAddPath(0, 1);
      WaypointAddPath(1, 2);
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 1);
      ASSERT_TRUE(WaypointHasPath(3, 0));
      ASSERT_TRUE(WaypointHasPath(0, 3));

      // leaving the lift start is not enough
      WaypointDeletePath(3, 0);
      WaypointDeletePath(2, 0);
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 2);
      ASSERT_TRUE(WaypointHasPath(3, 0));
   }
   PASS();

   TEST("one-way path to existing lift start is noticed");
   {
      edict_t *pent = setup_lift_waypoints(W_FL_LIFT_START, W_FL_LIFT_END);
      waypoints[3].origin = Vector(100, 0, 86);
      num_waypoints = 4;
      WaypointAddPath(0, 1);
      WaypointAddPath(1, 0);
      WaypointAddPath(1, 2);
      WaypointAddPath(2, 0);
      mock_trace_hull_fn = trace_one_way;
      mock_trace_line_fn = trace_one_way;
      WaypointAddLift(pent, start, end);
      ASSERT_TRUE(WaypointHasPath(3, 0));
      ASSERT_FALSE(WaypointHasPath(0, -1));
      ASSERT_INT(g_lifts_added, 1);

      // nothing new
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 1);
   }
   PASS();

   TEST("routes are calculated again also without autowaypoint");
   {
      edict_t *pent = setup_lift_waypoints(W_FL_LIFT_START, W_FL_LIFT_END);
      WaypointAddLift(pent, start, end);
      g_auto_waypoint = FALSE;
      wp_matrix_initialized = TRUE;
      WaypointAddSpawnObjects();
      ASSERT_FALSE(wp_matrix_initialized);
      ASSERT_INT(g_lifts_added, 0);

      // only once
      wp_matrix_initialized = TRUE;
      WaypointAddSpawnObjects();
      ASSERT_TRUE(wp_matrix_initialized);
      g_auto_waypoint = TRUE;
   }
   PASS();

   TEST("missing lift end or start is added");
   {
      edict_t *pent = setup_lift_waypoints(W_FL_LIFT_START, 0);
      WaypointAddLift(pent, start, end);
      ASSERT_INT(num_waypoints, 4);
      ASSERT_TRUE(waypoints[3].flags & W_FL_LIFT_END);
      ASSERT_TRUE(WaypointHasPath(0, 3));

      pent = setup_lift_waypoints(0, W_FL_LIFT_END);
      WaypointAddLift(pent, start, end);
      ASSERT_INT(num_waypoints, 4);
      ASSERT_TRUE(waypoints[3].flags & W_FL_LIFT_START);
      ASSERT_TRUE(WaypointHasPath(3, 1));
      ASSERT_TRUE(waypoints[3].origin == Vector(0, 0, 86));
   }
   PASS();

   TEST("way down is removed from lift that cannot be ridden down");
   {
      edict_t *pent = setup_lift_waypoints(W_FL_LIFT_START, W_FL_LIFT_END);
      WaypointAddPath(0, 1);
      WaypointAddPath(1, 0);
      WaypointAddPath(1, 2);
      mock_ride_down = FALSE;
      WaypointAddLift(pent, start, end);
      mock_ride_down = TRUE;
      ASSERT_INT(g_lifts_added, 1);
      ASSERT_FALSE(WaypointHasPath(1, 0));
      ASSERT_TRUE(WaypointHasPath(0, 1));
   }
   PASS();

   TEST("no lone lift start when waypoints run out");
   {
      edict_t *pent = setup_lift_waypoints(0, 0);
      num_waypoints = MAX_WAYPOINTS - 1;
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 0);
      ASSERT_TRUE(waypoints[MAX_WAYPOINTS - 1].flags & W_FL_DELETED);

      num_waypoints = MAX_WAYPOINTS;
      waypoints[MAX_WAYPOINTS - 1].flags = 0;
      WaypointAddLift(pent, start, end);
      ASSERT_INT(g_lifts_added, 0);
      ASSERT_TRUE(pent->v.origin == Vector(0, 0, 0));
   }
   PASS();

   TEST("lift that is up at spawn");
   {
      edict_t *pent = setup_lift_waypoints(0, 0);
      num_waypoints = 0;
      SET_ORIGIN(pent, end);
      WaypointAddLift(pent, start, end);
      ASSERT_INT(num_waypoints, 2);
      ASSERT_TRUE(waypoints[0].origin == Vector(0, 0, 86));
      ASSERT_TRUE(waypoints[1].origin == Vector(0, 0, 286));
      ASSERT_TRUE(pent->v.origin == end);
   }
   PASS();

   TEST("lift end is not nearest or reachable when lift is away");
   {
      edict_t *pent = setup_lift_waypoints(W_FL_LIFT_START, W_FL_LIFT_END);
      pent->v.origin = Vector(10, 0, 286);
      ASSERT_INT(WaypointFindNearest(pent, 200), 1);
      ASSERT_INT(WaypointFindReachable(pent, 200), 1);

      reachable_ground_fraction = 1.0f;
      ASSERT_INT(WaypointFindNearest(pent, 200), 2);
      ASSERT_TRUE(WaypointFindReachable(pent, 200) != 1);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: WaypointAddLift extra branches
// ============================================================

static int test_WaypointAddLiftExtra(void)
{
   printf("WaypointAddLift extra branches:\n");

   TEST("horizontal movement (X dominant) uses correct offset");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pent = setup_entity("func_door", Vector(100, 200, 0));
      pent->v.absmax[0] = 150; pent->v.absmax[1] = 250; pent->v.absmax[2] = 50;
      pent->v.absmin[0] = 50;  pent->v.absmin[1] = 150; pent->v.absmin[2] = -50;
      pent->v.size[0] = 100; pent->v.size[1] = 100; pent->v.size[2] = 100;

      // Horizontal movement (X direction, abs(move.x) > abs(move.z))
      Vector start(0, 0, 0);
      Vector end(200, 0, 20);  // mostly horizontal
      WaypointAddLift(pent, start, end);

      ASSERT_INT(g_lifts_added, 1);
      ASSERT_INT(num_waypoints, 2);
      ASSERT_TRUE(waypoints[0].flags & W_FL_LIFT_START);
      ASSERT_TRUE(waypoints[1].flags & W_FL_LIFT_END);
   }
   PASS();

   TEST("Y dominant movement uses correct offset");
   reset_waypoint_state();
   mock_trace_hull_fn = trace_for_reachable;
   mock_trace_line_fn = trace_for_reachable;
   reachable_visibility_result = 0;
   reachable_ground_fraction = 0.01f;
   {
      edict_t *pent = setup_entity("func_door", Vector(100, 200, 0));
      pent->v.absmax[0] = 150; pent->v.absmax[1] = 250; pent->v.absmax[2] = 50;
      pent->v.absmin[0] = 50;  pent->v.absmin[1] = 150; pent->v.absmin[2] = -50;
      pent->v.size[0] = 100; pent->v.size[1] = 100; pent->v.size[2] = 100;

      Vector start(0, 0, 0);
      Vector end(0, 200, 20);  // mostly Y direction
      WaypointAddLift(pent, start, end);

      ASSERT_INT(g_lifts_added, 1);
      ASSERT_INT(num_waypoints, 2);
   }
   PASS();

   return 0;
}

// ============================================================
// Tests: waypoint.h inline wrapper functions
// ============================================================

static int test_WaypointInlineWrappers(void)
{
   printf("WaypointInlineWrappers:\n");

   // --- WaypointFindNearest wrappers ---

   TEST("FindNearest(edict_t*, float)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0, 0, 0);
      pEntity->v.view_ofs = Vector(0, 0, 17);
      setup_waypoint(0, Vector(200, 0, 0), 0, 0);
      setup_waypoint(1, Vector(50, 0, 0), 0, 0);
      int idx = WaypointFindNearest(pEntity, 9999.0);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("FindNearest(Vector&, edict_t*, float)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(200, 0, 0), 0, 0);
      setup_waypoint(1, Vector(50, 0, 0), 0, 0);
      Vector src(0, 0, 0);
      int idx = WaypointFindNearest(src, pEntity, 9999.0);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("FindNearest(edict_t*, float, qboolean)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(0, 0, 0);
      pEntity->v.view_ofs = Vector(0, 0, 17);
      setup_waypoint(0, Vector(200, 0, 0), 0, 0);
      setup_waypoint(1, Vector(50, 0, 0), 0, 0);
      int idx = WaypointFindNearest(pEntity, 9999.0, FALSE);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("FindNearest(Vector&, edict_t*, float, qboolean)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(200, 0, 0), 0, 0);
      setup_waypoint(1, Vector(50, 0, 0), 0, 0);
      Vector src(0, 0, 0);
      int idx = WaypointFindNearest(src, pEntity, 9999.0, FALSE);
      ASSERT_INT(idx, 1);
   }
   PASS();

   // --- WaypointFindNearestGoal wrappers ---

   TEST("FindNearestGoal(edict_t*, src, flags, itemflags, exclude[])");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(1, Vector(100, 0, 0), W_FL_CROUCH, 0x01);
      setup_waypoint(2, Vector(200, 0, 0), W_FL_CROUCH, 0x01);
      setup_route_matrix(3);
      shortest_path[0 * 3 + 1] = 500;
      from_to[0 * 3 + 1] = 1;
      shortest_path[0 * 3 + 2] = 100;
      from_to[0 * 3 + 2] = 2;
      int exclude[] = {-1};
      int idx = WaypointFindNearestGoal(pEntity, 0, W_FL_CROUCH, 0x01, exclude);
      ASSERT_INT(idx, 2);
   }
   PASS();

   TEST("FindNearestGoal(Vector&, edict_t*, float, int flags)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(1, Vector(100, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(2, Vector(1000, 0, 0), W_FL_CROUCH, 0);
      Vector src(90, 0, 0);
      int idx = WaypointFindNearestGoal(src, pEntity, 9999.0, W_FL_CROUCH);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("FindNearestGoal(edict_t*, src, flags, exclude[])");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(1, Vector(100, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(2, Vector(200, 0, 0), W_FL_CROUCH, 0);
      setup_route_matrix(3);
      shortest_path[0 * 3 + 1] = 100;
      from_to[0 * 3 + 1] = 1;
      shortest_path[0 * 3 + 2] = 200;
      from_to[0 * 3 + 2] = 2;
      int exclude[] = {1, -1};
      int idx = WaypointFindNearestGoal(pEntity, 0, W_FL_CROUCH, exclude);
      ASSERT_INT(idx, 2);
   }
   PASS();

   TEST("FindNearestGoal(edict_t*, src, flags, itemflags)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(1, Vector(100, 0, 0), W_FL_CROUCH, 0x02);
      setup_waypoint(2, Vector(200, 0, 0), W_FL_CROUCH, 0x02);
      setup_route_matrix(3);
      shortest_path[0 * 3 + 1] = 500;
      from_to[0 * 3 + 1] = 1;
      shortest_path[0 * 3 + 2] = 100;
      from_to[0 * 3 + 2] = 2;
      int idx = WaypointFindNearestGoal(pEntity, 0, W_FL_CROUCH, 0x02);
      ASSERT_INT(idx, 2);
   }
   PASS();

   TEST("FindNearestGoal(edict_t*, src, flags)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(1, Vector(100, 0, 0), W_FL_CROUCH, 0);
      setup_route_matrix(2);
      shortest_path[0 * 2 + 1] = 100;
      from_to[0 * 2 + 1] = 1;
      int idx = WaypointFindNearestGoal(pEntity, 0, W_FL_CROUCH);
      ASSERT_INT(idx, 1);
   }
   PASS();

   // --- WaypointFindRandomGoal wrappers ---

   TEST("FindRandomGoal(edict_t*, flags, itemflags, exclude[])");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0x01);
      setup_waypoint(1, Vector(100, 0, 0), W_FL_CROUCH, 0x01);
      setup_waypoint(2, Vector(200, 0, 0), W_FL_JUMP, 0);
      int exclude[] = {0, -1};
      int idx = WaypointFindRandomGoal(pEntity, W_FL_CROUCH, 0x01, exclude);
      ASSERT_INT(idx, 1);
   }
   PASS();

   TEST("FindRandomGoal(edict_t*, flags)");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      int idx = WaypointFindRandomGoal(pEntity, W_FL_CROUCH);
      ASSERT_INT(idx, 0);
   }
   PASS();

   TEST("FindRandomGoal(edict_t*, flags, exclude[])");
   reset_waypoint_state();
   {
      edict_t *pEntity = mock_alloc_edict();
      setup_waypoint(0, Vector(0, 0, 0), W_FL_CROUCH, 0);
      setup_waypoint(1, Vector(100, 0, 0), W_FL_CROUCH, 0);
      int exclude[] = {0, -1};
      int idx = WaypointFindRandomGoal(pEntity, W_FL_CROUCH, exclude);
      ASSERT_INT(idx, 1);
   }
   PASS();

   return 0;
}

// ============================================================
// main
// ============================================================

// ============================================================
// Tests: connecting water waypoints to land
// ============================================================

// World made of open boxes, everything else is solid. Water below z=0.
typedef struct { float mins[3]; float maxs[3]; } open_box_t;

static const open_box_t *pool_boxes;
static int pool_num_boxes;

static qboolean pool_is_open(const float *p, float half_width, float half_height)
{
   for (int i = 0; i < pool_num_boxes; i++)
   {
      const open_box_t &b = pool_boxes[i];

      if (p[0] - half_width >= b.mins[0] && p[0] + half_width <= b.maxs[0] &&
          p[1] - half_width >= b.mins[1] && p[1] + half_width <= b.maxs[1] &&
          p[2] - half_height >= b.mins[2] && p[2] + half_height <= b.maxs[2])
         return TRUE;
   }

   return FALSE;
}

static void pool_trace(const float *v1, const float *v2, float half_width, float half_height, TraceResult *ptr)
{
   Vector src(v1[0], v1[1], v1[2]);
   Vector delta = Vector(v2[0], v2[1], v2[2]) - src;
   int steps = (int)(delta.Length() / 2.0f) + 1;

   memset(ptr, 0, sizeof(*ptr));
   ptr->flFraction = 1.0f;
   ptr->vecEndPos = src + delta;

   for (int i = 0; i <= steps; i++)
   {
      Vector pos = src + delta * ((float)i / steps);

      if (pool_is_open((const float *)pos, half_width, half_height))
         continue;

      ptr->fStartSolid = (i == 0);
      ptr->flFraction = (i == 0) ? 0.0f : (float)(i - 1) / steps;
      ptr->vecEndPos = src + delta * ptr->flFraction;
      ptr->vecPlaneNormal = Vector(0, 0, 1);
      return;
   }
}

static void pool_trace_hull(const float *v1, const float *v2, int fNoMonsters, int hullNumber,
                            edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)pentToSkip;
   if (hullNumber == point_hull)
      pool_trace(v1, v2, 0.0f, 0.0f, ptr);
   else
      pool_trace(v1, v2, 16.0f, (hullNumber == head_hull) ? 18.0f : 36.0f, ptr);
}

static void pool_trace_line(const float *v1, const float *v2, int fNoMonsters, int hullNumber,
                            edict_t *pentToSkip, TraceResult *ptr)
{
   (void)fNoMonsters; (void)hullNumber; (void)pentToSkip;
   pool_trace(v1, v2, 0.0f, 0.0f, ptr);
}

static int pool_contents(const float *p)
{
   if (!pool_is_open(p, 0.0f, 0.0f))
      return CONTENTS_SOLID;
   return (p[2] < 0.0f) ? CONTENTS_WATER : CONTENTS_EMPTY;
}

static void setup_pool(const open_box_t *boxes, int count)
{
   reset_waypoint_state();
   gpGlobals->mapname = (string_t)(long)"testmap";
   pool_boxes = boxes;
   pool_num_boxes = count;
   mock_trace_hull_fn = pool_trace_hull;
   mock_trace_line_fn = pool_trace_line;
   mock_point_contents_fn = pool_contents;
}

// flooded tunnel with corner, opens to shaft next to room that has floor at z=8
static const open_box_t tunnel_to_room[] = {
   { {-50, -50, -100}, {50, 350, -20} },
   { {-50, 250, -100}, {300, 350, -20} },
   { {200, -100, -100}, {300, 350, 200} },
   { {200, -100, 8}, {900, 100, 200} },
};

static void setup_room_waypoints(void)
{
   setup_waypoint(0, Vector(0, 0, -60), 0, 0);
   setup_waypoint(1, Vector(500, 0, 44), 0, 0);
   setup_waypoint(2, Vector(700, 0, 44), 0, 0);
   setup_path(1, 2);
   setup_path(2, 1);
}

static qboolean waypoint_route_exists(int src, int dest)
{
   static qboolean visited[MAX_WAYPOINTS];

   WaypointVisitRoutes(src, visited);
   return visited[dest];
}

static int num_water_searches;

static int pool_contents_count_searches(const float *p)
{
   // neighbour of the start of third search
   if (p[0] == 3200.0f + SWIM_GRID && p[1] == 0.0f && p[2] == -60.0f)
      num_water_searches++;
   return pool_contents(p);
}

static int test_WaypointConnectWater(void)
{
   printf("WaypointConnectWater:\n");

   TEST("route is added through bends to land");
   setup_pool(tunnel_to_room, 4);
   setup_room_waypoints();
   ASSERT_FALSE(waypoint_route_exists(0, 1));
   WaypointAddSpawnObjects();
   ASSERT_TRUE(num_waypoints > 3);
   ASSERT_TRUE(waypoint_route_exists(0, 1));
   ASSERT_TRUE(g_waypoint_repaired);
   ASSERT_FALSE(g_waypoint_updated);
   ASSERT_INT(WaypointSlowFloydsState(), 0);
   {
      // last one is on the edge of the pool, others are in water
      int last = num_waypoints - 1;
      ASSERT_INT(POINT_CONTENTS(waypoints[last].origin), CONTENTS_EMPTY);
      ASSERT_TRUE(waypoints[last].origin.z >= 26.0f);
      for (int i = 3; i < last; i++)
         ASSERT_INT(POINT_CONTENTS(waypoints[i].origin), CONTENTS_WATER);

      for (int i = 0; i < num_waypoints; i++)
      {
         int path_index = -1, next;
         while ((next = WaypointFindPath(path_index, i)) != -1)
            ASSERT_TRUE((waypoints[i].origin - waypoints[next].origin).Length() <= REACHABLE_RANGE);
      }
   }
   PASS();

   TEST("checked only once after loading waypoints");
   {
      int count = num_waypoints;
      num_waypoints = 3;
      memset(&paths[0], 0, sizeof(paths[0]));
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, 3);
      ASSERT_TRUE(count > 3);
   }
   PASS();

   TEST("low tunnel gets crouch waypoints");
   {
      static const open_box_t low_tunnel[] = {
         { {-50, -50, -100}, {50, 350, -60} },
         { {-50, 250, -100}, {300, 350, -60} },
         { {200, -100, -100}, {300, 350, 200} },
         { {200, -100, 8}, {900, 100, 200} },
      };
      setup_pool(low_tunnel, 4);
      setup_room_waypoints();
      waypoints[0].origin.z = -80;
      WaypointAddSpawnObjects();
      ASSERT_TRUE(waypoint_route_exists(0, 1));
      ASSERT_TRUE(waypoints[3].flags & W_FL_CROUCH);
   }
   PASS();

   TEST("route ends to water waypoint that already leads to land");
   setup_pool(tunnel_to_room, 4);
   setup_room_waypoints();
   setup_waypoint(3, Vector(250, 300, -60), 0, 0);
   setup_path(3, 1);
   WaypointAddSpawnObjects();
   ASSERT_TRUE(waypoint_route_exists(0, 3));
   for (int i = 4; i < num_waypoints; i++)
      ASSERT_INT(POINT_CONTENTS(waypoints[i].origin), CONTENTS_WATER);
   PASS();

   TEST("nothing added when water waypoint has route to land");
   setup_pool(tunnel_to_room, 4);
   setup_room_waypoints();
   setup_path(0, 1);
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 3);
   ASSERT_FALSE(g_waypoint_updated);
   PASS();

   TEST("closed pool and too high edge are left alone");
   {
      static const open_box_t closed_pool[] = {
         { {-100, -100, -100}, {100, 100, 200} },
         { {100, -100, 60}, {900, 100, 200} },
      };
      setup_pool(closed_pool, 2);
      setup_waypoint(0, Vector(-50, 0, -60), 0, 0);
      setup_waypoint(1, Vector(50, 0, -60), 0, 0);
      setup_waypoint(2, Vector(300, 0, 96), 0, 0);
      setup_waypoint(3, Vector(0, 0, 0), W_FL_DELETED, 0);
      setup_waypoint(4, Vector(40, 40, -60), W_FL_AIMING, 0);
      setup_path(0, 1);
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, 5);
      ASSERT_FALSE(g_waypoint_updated);
   }
   PASS();

   TEST("no-op without autowaypointing, water or land");
   setup_pool(tunnel_to_room, 4);
   setup_room_waypoints();
   g_auto_waypoint = FALSE;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 3);
   g_auto_waypoint = TRUE;
   waypoints[0].flags = W_FL_DELETED;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 3);
   setup_pool(tunnel_to_room, 4);
   setup_waypoint(0, Vector(0, 0, -60), 0, 0);
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 1);
   PASS();

   TEST("stops when out of free waypoints");
   setup_pool(tunnel_to_room, 4);
   setup_room_waypoints();
   for (int i = 3; i < MAX_WAYPOINTS - 1; i++)
      setup_waypoint(i, Vector(0, 0, 0), W_FL_AIMING, 0);
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, MAX_WAYPOINTS - 1);  // no part of route
   ASSERT_FALSE(g_waypoint_repaired);
   PASS();

   TEST("places of deleted waypoints are used");
   setup_pool(tunnel_to_room, 4);
   setup_room_waypoints();
   for (int i = 3; i < MAX_WAYPOINTS; i++)
      setup_waypoint(i, Vector(0, 0, 0), (i < 40) ? W_FL_DELETED : W_FL_AIMING, 0);
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, MAX_WAYPOINTS);
   ASSERT_TRUE(waypoint_route_exists(0, 1));
   PASS();

   TEST("large waters without way out are not searched forever");
   {
      static const open_box_t large_pools[] = {
         { {-600, -600, -300}, {600, 600, 200} },
         { {1000, -600, -300}, {2200, 600, 200} },
         { {3000, -200, -100}, {3400, 200, 200} },
         { {5000, 0, 0}, {5400, 400, 200} },
      };
      setup_pool(large_pools, 3);
      setup_waypoint(0, Vector(0, 0, -100), 0, 0);
      setup_waypoint(1, Vector(1600, 0, -100), 0, 0);
      setup_waypoint(2, Vector(3200, 0, -60), 0, 0);
      setup_waypoint(3, Vector(5200, 200, 36), 0, 0);
      pool_num_boxes = 4;
      num_water_searches = 0;
      mock_point_contents_fn = pool_contents_count_searches;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, 4);
      ASSERT_INT(num_water_searches, 0);  // the third pool was not searched
   }
   PASS();

   return 0;
}

static int test_swim_search_limits(void)
{
   printf("Swim search limits:\n");

   swim_search_t swim;
   swim.nodes = (swim_node_t *)calloc(SWIM_MAX_NODES, sizeof(swim_node_t));
   swim.hash = (int *)calloc(SWIM_HASH_SIZE, sizeof(int));
   swim.num_nodes = 0;
   swim.v_origin = Vector(0, 0, 0);

   TEST("same position is added only once");
   ASSERT_TRUE(SwimAddNode(swim, 0, 0, 0, -1));
   ASSERT_FALSE(SwimAddNode(swim, 0, 0, 0, -1));
   ASSERT_INT(swim.num_nodes, 1);
   PASS();

   TEST("too long route is rejected");
   {
      static const open_box_t solid[] = { { {0, 0, 0}, {0, 0, 0} } };
      swim_route_t route;

      setup_pool(solid, 1);
      for (int i = 1; i <= SWIM_MAX_ROUTE; i++)
         SwimAddNode(swim, i, 0, 0, i - 1);
      route.has_bank = FALSE;
      route.origin[0] = Vector(0, 0, 0);
      ASSERT_FALSE(SwimBuildRoute(swim, swim.num_nodes - 1, route));
   }
   PASS();

   TEST("full search does not accept new positions");
   swim.num_nodes = SWIM_MAX_NODES;
   ASSERT_FALSE(SwimAddNode(swim, 0, 0, 1000, 0));
   ASSERT_INT(swim.num_nodes, SWIM_MAX_NODES);
   PASS();

   free(swim.nodes);
   free(swim.hash);
   return 0;
}

// ============================================================
// Tests: ladders
// ============================================================

// room with floor at z=10, upper floor at z=170 behind the ladder that is at x=0
static const open_box_t ladder_room[] = {
   { {-400, -100, 10}, {0, 100, 300} },
   { {-100, -100, 170}, {400, 100, 300} },
};

static edict_t *setup_ladder_room(void)
{
   setup_pool(ladder_room, 2);
   setup_waypoint(0, Vector(-200, 0, 46), 0, 0);
   setup_waypoint(1, Vector(200, 0, 206), 0, 0);
   return mock_alloc_ladder(Vector(-4, -16, 10), Vector(0, 16, 170));
}

static qboolean ladder_has_route(int from, int to)
{
   static qboolean visited[MAX_WAYPOINTS];

   WaypointVisitRoutes(from, visited);
   return visited[to];
}

static int count_ladder_waypoints(void)
{
   int count = 0;
   for (int i = 0; i < num_waypoints; i++)
      if (WaypointIsNavigable(i) && (waypoints[i].flags & W_FL_LADDER))
         count++;
   return count;
}

static int test_WaypointConnectLadders(void)
{
   printf("WaypointConnectLadders:\n");

   edict_t *pLadder;

   TEST("lift next to ladder is not part of the ladder");
   const int lift_flags[] = { 0, W_FL_LIFT_START, W_FL_LIFT_END };
   for (int i = 0; i < 3; i++)
   {
      setup_ladder_room();
      setup_waypoint(2, Vector(-20, 0, 120), lift_flags[i], 0);
      ASSERT_TRUE(WaypointConnectLadders());
      ASSERT_INT(!!(waypoints[2].flags & W_FL_LADDER), !i);
   }
   PASS();

   TEST("ladder without waypoints connects floors both ways");
   setup_ladder_room();
   ASSERT_FALSE(ladder_has_route(0, 1));
   WaypointAddSpawnObjects();
   ASSERT_INT(count_ladder_waypoints(), 4);
   ASSERT_TRUE(ladder_has_route(0, 1));
   ASSERT_TRUE(ladder_has_route(1, 0));
   ASSERT_TRUE(g_waypoint_repaired);
   ASSERT_FALSE(g_waypoint_updated);
   for (int i = 0; i < num_waypoints; i++)
      if (waypoints[i].flags & W_FL_LADDER)
      {
         ASSERT_FLOAT_NEAR(waypoints[i].origin.x, -20.0f, 0.1f);
         ASSERT_FLOAT_NEAR(waypoints[i].origin.y, 0.0f, 0.1f);
      }
   PASS();

   TEST("nothing more is added on next map load");
   {
      int count = num_waypoints;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, count);
      g_ladders_checked = FALSE;
      g_waypoint_repaired = FALSE;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, count);
      ASSERT_FALSE(g_waypoint_repaired);
   }
   PASS();

   TEST("existing ladder waypoints get connected to upper floor");
   setup_ladder_room();
   setup_waypoint(2, Vector(-20, 0, 46), W_FL_LADDER, 0);
   setup_waypoint(3, Vector(-20, 0, 110), W_FL_LADDER, 0);
   setup_waypoint(4, Vector(-20, 0, 170), W_FL_LADDER, 0);
   setup_waypoint(5, Vector(50, 0, 206), 0, 0);
   for (int i = 0; i < 6; i++)
      WaypointMakePathsWith(i);
   ASSERT_FALSE(ladder_has_route(0, 1));
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 6);
   ASSERT_TRUE(ladder_has_route(0, 1));
   ASSERT_TRUE(ladder_has_route(1, 0));
   PASS();

   TEST("missing ladder flag is set only for waypoints off the floor");
   setup_ladder_room();
   setup_waypoint(2, Vector(-20, 0, 46), 0, 0);
   setup_waypoint(3, Vector(-20, 0, 110), 0, 0);
   setup_waypoint(4, Vector(-20, 0, 180), W_FL_CROUCH, 0);
   setup_waypoint(5, Vector(-20, 0, 110), W_FL_AIMING, 0);
   WaypointAddSpawnObjects();
   ASSERT_INT(waypoints[2].flags, 0);
   ASSERT_INT(waypoints[3].flags, W_FL_LADDER);
   ASSERT_INT(waypoints[4].flags, W_FL_CROUCH | W_FL_LADDER);
   ASSERT_INT(waypoints[5].flags, W_FL_AIMING);
   ASSERT_TRUE(ladder_has_route(1, 3));
   PASS();

   TEST("floor beside the ladder and ladder rising above it");
   pLadder = setup_ladder_room();
   pLadder->v.absmax.z = 260;
   pLadder->v.size.z = 250;
   WaypointAddSpawnObjects();
   ASSERT_TRUE(ladder_has_route(0, 1));
   ASSERT_TRUE(ladder_has_route(1, 0));
   PASS();

   TEST("ladder without room for climber is skipped");
   pLadder = setup_ladder_room();
   pLadder->v.absmin = Vector(1000, 1000, 10);
   pLadder->v.absmax = Vector(1004, 1032, 170);
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 2);
   PASS();

   TEST("no-op without autowaypointing, paths or waypoints");
   setup_ladder_room();
   g_auto_waypoint = FALSE;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 2);
   g_auto_waypoint = TRUE;
   g_path_waypoint_enable = FALSE;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 2);
   g_path_waypoint_enable = TRUE;
   num_waypoints = 0;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 0);
   PASS();

   TEST("stops when out of free waypoints");
   setup_ladder_room();
   for (int i = 2; i < MAX_WAYPOINTS - 1; i++)
      setup_waypoint(i, Vector(0, 0, 0), W_FL_AIMING, 0);
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, MAX_WAYPOINTS);
   ASSERT_INT(count_ladder_waypoints(), 1);
   PASS();

   return 0;
}

static int test_WaypointRepairSave(void)
{
   printf("Saving after repairs at map start:\n");

   enter_temp_dir();

   TEST("repairs alone are not saved automatically");
   setup_ladder_room();
   g_waypoint_paths = TRUE;
   setup_path(0, 0);
   setup_path(1, 1);
   WaypointAddSpawnObjects();
   ASSERT_TRUE(num_waypoints > 2);
   unlink("valve/addons/jk_botti/waypoints/testmap.wpt");
   WaypointAutoSave();
   ASSERT_FALSE(WaypointLoad(NULL));
   PASS();

   TEST("items found from the map are saved without repairs");
   setup_ladder_room();
   g_waypoint_paths = TRUE;
   setup_path(0, 0);
   setup_path(1, 1);
   spawnpoints[0].origin = Vector(-300, 0, 46);
   spawnpoints[0].flags = W_FL_WEAPON;
   num_spawnpoints = 1;
   WaypointAddSpawnObjects();
   ASSERT_TRUE(num_waypoints > 3);
   ASSERT_TRUE(ladder_has_route(2, 1));
   ASSERT_FALSE(g_waypoint_updated);
   WaypointAutoSave();
   ASSERT_TRUE(WaypointLoad(NULL));
   ASSERT_INT(num_waypoints, 3);
   ASSERT_INT(waypoints[2].flags, W_FL_WEAPON);
   ASSERT_INT(count_ladder_waypoints(), 0);
   ASSERT_FALSE(ladder_has_route(2, 1));
   PASS();

   TEST("command saves also repairs");
   setup_ladder_room();
   WaypointAddSpawnObjects();
   {
      int count = num_waypoints;
      WaypointSave();
      ASSERT_TRUE(WaypointLoad(NULL));
      ASSERT_INT(num_waypoints, count);
      ASSERT_TRUE(ladder_has_route(0, 1));
   }
   PASS();

   TEST("saving at map end does not remove repairs saved with command");
   setup_ladder_room();
   g_waypoint_paths = TRUE;
   spawnpoints[0].origin = Vector(-300, 0, 46);
   spawnpoints[0].flags = W_FL_WEAPON;
   num_spawnpoints = 1;
   WaypointAddSpawnObjects();
   ASSERT_PTR_NOT_NULL(unrepaired_waypoints);
   {
      int count = num_waypoints;
      WaypointSave();
      ASSERT_PTR_NULL(unrepaired_waypoints);
      WaypointAutoSave();
      ASSERT_INT(num_waypoints, count);
      ASSERT_TRUE(WaypointLoad(NULL));
      ASSERT_INT(num_waypoints, count);
      ASSERT_TRUE(ladder_has_route(0, 1));
   }
   PASS();

   TEST("restored waypoints are not marked as repaired when saving fails");
   setup_ladder_room();
   g_waypoint_updated = TRUE;
   WaypointAddSpawnObjects();
   ASSERT_TRUE(g_waypoint_repaired);
   g_waypoint_testing = TRUE;
   WaypointAutoSave();
   g_waypoint_testing = FALSE;
   ASSERT_INT(num_waypoints, 2);
   ASSERT_FALSE(g_waypoint_repaired);
   ASSERT_TRUE(g_waypoint_updated);
   PASS();

   TEST("items that only change flags do not cancel saving of lifts");
   for (int lift_added = 0; lift_added < 2; lift_added++)
   {
      setup_pool(ladder_room, 2);
      setup_waypoint(0, Vector(-200, 0, 46), 0, 0);
      setup_waypoint(1, Vector(-300, 0, 46), 0, 0);
      g_lifts_added = lift_added;
      g_waypoint_updated = lift_added;
      spawnpoints[0].origin = Vector(-300, 0, 46);
      spawnpoints[0].flags = W_FL_WEAPON;
      num_spawnpoints = 1;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, 2);
      ASSERT_INT(waypoints[1].flags, W_FL_WEAPON);
      ASSERT_INT(g_waypoint_updated, lift_added);
   }
   PASS();

   TEST("nothing to save again after saving");
   setup_ladder_room();
   WaypointAddSpawnObjects();
   WaypointSave();
   unlink("valve/addons/jk_botti/waypoints/testmap.wpt");
   WaypointSave();
   WaypointAutoSave();
   ASSERT_FALSE(WaypointLoad(NULL));
   PASS();

   TEST("no repairs for waypoints made after map start");
   setup_ladder_room();
   num_waypoints = 0;
   WaypointAddSpawnObjects();
   setup_waypoint(0, Vector(-200, 0, 46), 0, 0);
   setup_waypoint(1, Vector(200, 0, 206), 0, 0);
   g_waypoint_updated = TRUE;
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 2);
   ASSERT_TRUE(g_waypoint_updated);
   PASS();

   TEST("clearing waypoints forgets the backup");
   setup_ladder_room();
   g_waypoint_updated = TRUE;
   WaypointAddSpawnObjects();
   ASSERT_PTR_NOT_NULL(unrepaired_waypoints);
   WaypointInit();
   ASSERT_PTR_NULL(unrepaired_waypoints);
   PASS();

   TEST("other changes are saved, without repairs updated state is kept");
   setup_pool(ladder_room, 2);
   setup_waypoint(0, Vector(-200, 0, 46), 0, 0);
   setup_waypoint(1, Vector(-300, 0, 46), 0, 0);
   setup_path(0, 1);
   setup_path(1, 0);
   g_waypoint_updated = TRUE;
   WaypointAddSpawnObjects();
   ASSERT_TRUE(g_waypoint_updated);
   WaypointAutoSave();
   ASSERT_TRUE(WaypointLoad(NULL));
   ASSERT_INT(num_waypoints, 2);
   PASS();

   TEST("route matrix is saved only when it matches with the file");
   for (int repaired = 0; repaired < 2; repaired++)
   {
      setup_pool(ladder_room, 2);
      setup_waypoint(0, Vector(-200, 0, 46), 0, 0);
      setup_waypoint(1, Vector(-300, 0, 46), 0, 0);
      setup_path(0, 1);
      WaypointRouteInit(TRUE);
      g_waypoint_repaired = repaired;
      while (WaypointSlowFloyds() != -1)
         ;
      ASSERT_TRUE(wp_matrix_initialized);
      ASSERT_INT(wp_matrix_save_on_mapend, !repaired);
   }
   PASS();

   TEST("matrix is not saved after waypoints are cleared");
   wp_matrix_save_on_mapend = TRUE;
   WaypointInit();
   ASSERT_FALSE(wp_matrix_save_on_mapend);
   PASS();

   leave_temp_dir();
   return 0;
}

static int test_ladder_geometry(void)
{
   printf("Ladder geometry:\n");

   TEST("climber stands clear of vertical ladder");
   {
      ladder_side_t side;
      ASSERT_TRUE(LadderFindSide(setup_ladder_room(), side));
      ASSERT_FLOAT_NEAR(side.v_out.x, -1.0f, 0.001f);
      Vector v_origin = LadderClimbOrigin(side, 100.0f);
      ASSERT_FLOAT_NEAR(v_origin.x, -20.0f, 0.01f);
      ASSERT_FLOAT_NEAR(v_origin.z, 100.0f, 0.01f);
   }
   PASS();

   TEST("waypoints of very low ladder have valid positions");
   {
      ladder_side_t side;
      side.pEdict = setup_ladder_room();
      side.v_out = side.v_normal = Vector(-1, 0, 0);
      side.v_hit = Vector(-4, 0, 200);
      side.pEdict->v.absmin.z = 200;
      side.pEdict->v.absmax.z = 201;
      ASSERT_INT(WaypointAddLadder(side), 2);
      for (int i = 2; i < num_waypoints; i++)
         ASSERT_FLOAT_NEAR(waypoints[i].origin.z, 238.0f, 0.1f);
   }
   PASS();

   TEST("floors on opposite sides of ladder are different places");
   {
      static const open_box_t upper_floor[] = {
         { {-400, -100, 170}, {400, 100, 300} },
      };
      static const open_box_t split_floor[] = {
         { {-400, -100, 170}, {0, 100, 300} },
         { {0, -100, 170}, {400, 100, 300} },
      };

      for (int split = 0; split < 2; split++)
      {
         setup_pool(split ? split_floor : upper_floor, split ? 2 : 1);
         setup_waypoint(0, Vector(100, 0, 206), 0, 0);
         setup_waypoint(1, Vector(0, 0, 206), W_FL_LADDER, 0);
         setup_path(0, 1);
         setup_path(1, 0);
         ASSERT_TRUE(WaypointLadderIsLinked(Vector(0, 0, 206), Vector(40, 0, 206)));
         ASSERT_INT(WaypointLadderIsLinked(Vector(0, 0, 206), Vector(-60, 0, 206)), !split);
      }
   }
   PASS();

   TEST("climber follows tilted ladder");
   {
      ladder_side_t side;
      side.pEdict = NULL;
      side.v_out = Vector(1, 0, 0);
      side.v_normal = Vector(0.8f, 0, 0.6f);
      side.v_hit = Vector(0, 0, 100);
      Vector v_low = LadderClimbOrigin(side, 100.0f);
      Vector v_high = LadderClimbOrigin(side, 180.0f);
      ASSERT_FLOAT_NEAR(v_low.x, (16.0f * 0.8f + 36.0f * 0.6f) / 0.8f, 0.01f);
      ASSERT_FLOAT_NEAR(v_low.x - v_high.x, 60.0f, 0.01f);
      // lowest corner of player touches the surface
      Vector v_corner = v_high - Vector(16, 0, 36);
      ASSERT_FLOAT_NEAR(DotProduct(v_corner - side.v_hit, side.v_normal), 0.0f, 0.01f);
   }
   PASS();

   return 0;
}

static void autoway_player_at(edict_t *pEntity, const Vector &v_origin, int movetype, int flags)
{
   gpGlobals->time += 0.1f;
   pEntity->v.origin = v_origin;
   pEntity->v.movetype = movetype;
   pEntity->v.flags = flags;
   WaypointAutowaypointing(g_engfuncs.pfnIndexOfEdict(pEntity) - 1, pEntity);
}

static int test_WaypointAutowayLadder(void)
{
   printf("WaypointAutowayLadder:\n");

   edict_t *pEntity;

   TEST("player climbing up connects floors both ways");
   setup_ladder_room();
   pEntity = mock_alloc_edict();
   gpGlobals->time = 10.0f;
   for (int x = -200; x <= -20; x += 20)
      autoway_player_at(pEntity, Vector(x, 0, 46), MOVETYPE_WALK, FL_ONGROUND);
   for (int z = 56; z <= 206; z += 15)
      autoway_player_at(pEntity, Vector(-20, 0, z), MOVETYPE_FLY, 0);
   for (int x = 10; x <= 200; x += 20)
      autoway_player_at(pEntity, Vector(x, 0, 206), MOVETYPE_WALK, FL_ONGROUND);
   ASSERT_TRUE(ladder_has_route(0, 1));
   ASSERT_TRUE(ladder_has_route(1, 0));
   ASSERT_TRUE(g_waypoint_updated);
   PASS();

   TEST("player climbing down connects floors both ways");
   setup_ladder_room();
   pEntity = mock_alloc_edict();
   gpGlobals->time = 10.0f;
   for (int x = 200; x >= 10; x -= 20)
      autoway_player_at(pEntity, Vector(x, 0, 206), MOVETYPE_WALK, FL_ONGROUND);
   for (int z = 200; z >= 50; z -= 15)
      autoway_player_at(pEntity, Vector(-20, 0, z), MOVETYPE_FLY, 0);
   for (int x = -20; x >= -200; x -= 20)
      autoway_player_at(pEntity, Vector(x, 0, 46), MOVETYPE_WALK, FL_ONGROUND);
   ASSERT_TRUE(ladder_has_route(0, 1));
   ASSERT_TRUE(ladder_has_route(1, 0));
   PASS();

   TEST("no connection when falling, ducking or after a while");
   setup_ladder_room();
   pEntity = mock_alloc_edict();
   setup_waypoint(2, Vector(-20, 0, 180), W_FL_LADDER, 0);
   gpGlobals->time = 10.0f;
   {
      int idx = g_engfuncs.pfnIndexOfEdict(pEntity) - 1;
      const Vector v_from[3] = { Vector(-20, 0, 206), Vector(-20, 0, 206), Vector(-20, 0, 206) };
      const Vector v_to[3] = { Vector(-40, 0, 46), Vector(20, 0, 206), Vector(20, 0, 206) };

      for (int i = 0; i < 3; i++)
      {
         players[idx].f_ladder_check_time = -1.0f;
         pEntity->v.origin = v_from[i];
         pEntity->v.movetype = MOVETYPE_FLY;
         pEntity->v.flags = 0;
         WaypointAutowayLadder(idx, pEntity);

         // state is kept while in the air
         pEntity->v.movetype = MOVETYPE_WALK;
         WaypointAutowayLadder(idx, pEntity);
         ASSERT_TRUE(players[idx].was_on_ladder);

         gpGlobals->time += (i == 2) ? 1.0f : 0.1f;
         pEntity->v.origin = v_to[i];
         pEntity->v.flags = FL_ONGROUND | ((i == 1) ? FL_DUCKING : 0);
         WaypointAutowayLadder(idx, pEntity);
         ASSERT_INT(num_waypoints, 3);
         ASSERT_FALSE(players[idx].was_on_ladder);
      }

      // ducking before getting on the ladder
      pEntity->v.origin = Vector(-40, 0, 28);
      pEntity->v.flags = FL_ONGROUND | FL_DUCKING;
      WaypointAutowayLadder(idx, pEntity);
      gpGlobals->time += 0.1f;
      pEntity->v.origin = Vector(-20, 0, 60);
      pEntity->v.movetype = MOVETYPE_FLY;
      pEntity->v.flags = 0;
      WaypointAutowayLadder(idx, pEntity);
      ASSERT_INT(num_waypoints, 3);
   }
   ASSERT_FALSE(g_waypoint_updated);
   PASS();

   TEST("no connection when out of free waypoints");
   setup_ladder_room();
   for (int i = 2; i < MAX_WAYPOINTS; i++)
      setup_waypoint(i, Vector(0, 0, 0), W_FL_AIMING, 0);
   ASSERT_FALSE(WaypointLinkLadder(Vector(-20, 0, 206), Vector(20, 0, 206), 0));
   PASS();

   return 0;
}

static int test_WaypointFindNearestLand(void)
{
   printf("WaypointFindNearestLand:\n");

   setup_pool(tunnel_to_room, 4);
   setup_waypoint(0, Vector(250, 0, -60), 0, 0);
   setup_waypoint(1, Vector(700, 0, 44), 0, 0);          // land, far
   setup_waypoint(2, Vector(500, 0, 44), 0, 0);          // land, near
   setup_waypoint(3, Vector(250, 0, 20), 0, 0);          // above water
   setup_waypoint(4, Vector(400, 0, 150), 0, 0);         // no floor below
   setup_waypoint(5, Vector(350, 0, 44), W_FL_LADDER, 0);
   setup_waypoint(6, Vector(250, 200, -60), 0, 0);       // in water
   setup_route_matrix(7);
   for (int i = 1; i < 7; i++)
      shortest_path[i] = 100;

   TEST("nearest waypoint with dry floor is selected");
   shortest_path[1] = 500;
   shortest_path[2] = 300;
   ASSERT_INT(WaypointFindNearestLand(0), 2);
   PASS();

   TEST("current waypoint is selected when it is on land");
   ASSERT_INT(WaypointFindNearestLand(1), 1);
   PASS();

   TEST("no route to land");
   shortest_path[1] = shortest_path[2] = WAYPOINT_UNREACHABLE;
   ASSERT_INT(WaypointFindNearestLand(0), -1);
   PASS();

   return 0;
}

// Two rooms: waypoints 0 and 1 in the first, 2 and 3 in the second. Teleport of the first room
// goes to (1000, 0) in the second.
static edict_t *setup_teleport(const Vector &v_min, const Vector &v_max, const char *target)
{
   edict_t *e = setup_entity("trigger_teleport", Vector(0, 0, 0));
   e->v.solid = SOLID_TRIGGER;
   e->v.absmin = v_min;
   e->v.absmax = v_max;
   e->v.target = (string_t)(long)target;
   return e;
}

static edict_t *setup_teleport_dest(const char *name, const Vector &v_origin)
{
   edict_t *e = setup_entity("info_teleport_destination", v_origin);
   e->v.targetname = (string_t)(long)name;
   return e;
}

static void setup_teleport_rooms(void)
{
   reset_waypoint_state();
   box_world_reset();
   TeleportsReset();
   g_waypoint_paths = TRUE;
   gpGlobals->deathmatch = 1;

   add_box(-400, -400, -64, 2000, 400, 0);
   add_box(600, -400, 0, 620, 400, 400);

   setup_waypoint(0, Vector(0, 0, 36), 0, 0);
   setup_waypoint(1, Vector(300, 0, 36), 0, 0);
   setup_waypoint(2, Vector(1200, 0, 36), 0, 0);
   setup_waypoint(3, Vector(1500, 0, 36), 0, 0);
   for (int i = 0; i < 4; i += 2)
   {
      setup_path(i, i + 1);
      setup_path(i + 1, i);
   }

   setup_teleport_dest("dest", Vector(1000, 0, 0));
}

static void setup_teleport_room(void)
{
   setup_teleport_rooms();
   setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "dest");
}

static void load_teleports_again(void)
{
   g_teleports_checked = FALSE;
   g_waypoint_updated = FALSE;
   g_waypoint_repaired = FALSE;
}

static int count_teleport_waypoints(void)
{
   int count = 0;
   for (int i = 0; i < num_waypoints; i++)
      if (WaypointIsNavigable(i) && (waypoints[i].flags & W_FL_TELEPORT))
         count++;
   return count;
}

static int test_teleport_autosave(void)
{
   printf("Autowaypointing turned on after teleport repairs:\n");

   enter_temp_dir();

   // lifts are added before repairs, player can add waypoints after them
   for (int i = 0; i < 4; i++)
   {
      const qboolean has_lift = i & 1, is_edited = i & 2;
      static const char *const names[] = { "teleports are not saved", "lifts are saved without teleports",
         "waypoints made after repairs are saved", "waypoints made after lifts and repairs are saved" };

      TEST(names[i]);
      setup_teleport_room();
      gpGlobals->mapname = (string_t)(long)"testmap";
      unlink("valve/addons/jk_botti/waypoints/testmap.wpt");
      g_auto_waypoint = FALSE;
      g_waypoint_updated = has_lift;
      spawnpoints[0].origin = Vector(1500, 100, 36);
      spawnpoints[0].flags = W_FL_WEAPON | W_FL_SPAWNADD;
      num_spawnpoints = 1;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, 6);
      ASSERT_TRUE(g_waypoint_repaired);

      if (is_edited)
      {
         setup_waypoint(6, Vector(0, -100, 36), 0, 0);
         setup_path(6, 0);
         g_waypoint_updated = TRUE;
      }

      g_auto_waypoint = TRUE;
      WaypointAddSpawnObjects();
      ASSERT_INT(num_waypoints, is_edited ? 8 : 7);
      ASSERT_TRUE(waypoints[num_waypoints - 1].flags & W_FL_WEAPON);
      ASSERT_INT(count_teleport_waypoints(), 1);

      WaypointAutoSave();
      ASSERT_INT(WaypointLoad(NULL), has_lift || is_edited);
      if (has_lift && !is_edited)
      {
         ASSERT_INT(num_waypoints, 4);
         ASSERT_INT(count_teleport_waypoints(), 0);
      }
      if (is_edited)
         ASSERT_INT(num_waypoints, 8);
      PASS();
   }

   unlink("valve/addons/jk_botti/waypoints/testmap.wpt");
   leave_temp_dir();
   return 0;
}

static int test_WaypointConnectTeleports(void)
{
   printf("WaypointConnectTeleports:\n");

   TEST("teleport gets route to its destination");
   setup_teleport_room();
   ASSERT_FALSE(ladder_has_route(0, 3));
   WaypointAddSpawnObjects();
   ASSERT_INT(num_waypoints, 6);
   ASSERT_INT(waypoints[4].flags, W_FL_TELEPORT);
   ASSERT_INT(waypoints[5].flags, 0);
   ASSERT_FLOAT_NEAR(waypoints[5].origin.x, 1000.0f, 0.1f);
   ASSERT_FLOAT_NEAR(waypoints[5].origin.z, 36.0f, 0.1f);
   ASSERT_TRUE(WaypointHasPath(0, 4));
   ASSERT_TRUE(WaypointHasPath(1, 4));
   ASSERT_TRUE(WaypointHasPath(4, 5));
   ASSERT_INT(WaypointNumberOfPaths(4), 1);
   ASSERT_TRUE(WaypointHasPath(5, 2));
   ASSERT_TRUE(ladder_has_route(0, 3));
   ASSERT_FALSE(ladder_has_route(3, 0));
   ASSERT_TRUE(g_waypoint_repaired);
   ASSERT_FALSE(g_waypoint_updated);
   PASS();

   TEST("going through teleport is not counted as distance");
   while (WaypointSlowFloyds() != -1)
      ;
   ASSERT_FLOAT(WaypointDistanceFromTo(4, 5), 1.0f);
   ASSERT_TRUE(WaypointDistanceFromTo(0, 3) < 900.0f);
   ASSERT_INT(WaypointRouteFromTo(0, 3), 4);
   ASSERT_INT(WaypointRouteFromTo(4, 3), 5);
   PASS();

   TEST("nothing changes on next map load");
   load_teleports_again();
   ASSERT_FALSE(WaypointRepair());
   ASSERT_INT(num_waypoints, 6);
   ASSERT_FALSE(g_waypoint_updated || g_waypoint_repaired);
   ASSERT_FALSE(WaypointRepair());
   PASS();

   TEST("teleport is not a place to go or to start from");
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = waypoints[4].origin + Vector(0, -10, 0);
      ASSERT_INT(WaypointFindNearest(pEntity, 50.0f), -1);
      ASSERT_TRUE(WaypointFindReachable(pEntity, 400.0f) != 4);

      // showing waypoints does not affect bots
      g_waypoint_on = TRUE;
      ASSERT_INT(WaypointFindNearest(pEntity, 50.0f), -1);
      ASSERT_TRUE(WaypointFindReachable(pEntity, 400.0f) != 4);
      g_waypoint_on = FALSE;

      int exclude[] = { -1 }, found[8];
      ASSERT_TRUE(WaypointFindNearestGoal(pEntity, 0, 0, 0, exclude, 0.0f, NULL) != 4);
      int count = WaypointFindRandomGoal(found, 8, pEntity, 0, 0, exclude);
      ASSERT_INT(count, 5);
      for (int i = 0; i < count; i++)
         ASSERT_TRUE(found[i] != 4);
      ASSERT_TRUE(WaypointFindNearestLand(0) != 4);
   }
   PASS();

   TEST("waypoint at the destination is reused");
   setup_teleport_room();
   setup_waypoint(4, Vector(1010, 10, 36), 0, 0);
   setup_path(4, 2);
   WaypointConnectTeleports();
   ASSERT_INT(num_waypoints, 6);
   ASSERT_TRUE(WaypointHasPath(5, 4));
   PASS();

   TEST("waypoint behind a thin wall is not used for the destination");
   setup_teleport_room();
   add_box(1019, -400, 0, 1021, 400, 200);
   setup_waypoint(4, Vector(1040, 0, 36), 0, 0);
   setup_waypoint(5, Vector(900, 0, 36), 0, 0);
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 1);
   ASSERT_FALSE(WaypointHasPath(6, 4));
   ASSERT_TRUE(WaypointHasPath(6, 7));
   PASS();

   TEST("destination under water");
   setup_teleport_rooms();
   setup_teleport_dest("pool", Vector(1000, 200, 100));
   setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "pool");
   mock_point_contents_fn = [](const float *v) { return v[0] > 620.0f ? CONTENTS_WATER : CONTENTS_EMPTY; };
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_FLOAT_NEAR(waypoints[5].origin.z, 137.0f, 0.1f);
   PASS();

   TEST("disabled path waypointing");
   setup_teleport_room();
   g_path_waypoint_enable = FALSE;
   ASSERT_FALSE(WaypointRepair());
   ASSERT_INT(num_waypoints, 4);
   PASS();

   TEST("teleports are connected without autowaypointing");
   setup_teleport_room();
   g_auto_waypoint = FALSE;
   ASSERT_TRUE(WaypointRepair());
   ASSERT_INT(count_teleport_waypoints(), 1);
   ASSERT_FALSE(g_ladders_checked);
   ASSERT_FALSE(WaypointRepair());
   PASS();

   TEST("autowaypointing turned on later");
   g_auto_waypoint = TRUE;
   g_waypoint_updated = TRUE;
   ASSERT_FALSE(WaypointRepair());
   ASSERT_TRUE(g_ladders_checked);
   ASSERT_TRUE(g_waypoint_repaired);
   ASSERT_INT(num_unrepaired_waypoints, num_waypoints);
   PASS();

   TEST("teleport that can be locked is not used");
   setup_teleport_rooms();
   TeleportAddMaster(setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "dest"), "dest");
   setup_path(0, 1);
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(num_waypoints, 4);
   PASS();

   return 0;
}

static int test_teleport_no_route(void)
{
   TEST("destination without a way forward is not connected");
   setup_teleport_room();
   waypoints[2].origin.x = 1600;
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(num_waypoints, 4);
   ASSERT_INT(count_teleport_waypoints(), 0);
   ASSERT_FALSE(g_waypoint_updated);
   PASS();

   TEST("isolated room with few waypoints");
   setup_teleport_room();
   ASSERT_TRUE(WaypointConnectTeleports());
   setup_teleport_room();
   for (int i = 4; i < 44; i++)
      setup_waypoint(i, Vector(-300, 0, 36), 0, 0);
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(num_waypoints, 44);
   PASS();

   TEST("only exit is through teleport that is removed");
   setup_teleport_rooms();
   waypoints[2].origin.x = waypoints[3].origin.x = 1900;
   setup_teleport_dest("hole", Vector(-300, -300, 0));
   add_box(-250, -400, 0, -240, 400, 400);
   setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "dest");
   setup_teleport(Vector(1150, -100, 0), Vector(1200, 100, 100), "hole");
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 0);
   ASSERT_INT(num_waypoints, 4);
   PASS();

   TEST("teleport too far from waypoints");
   setup_teleport_room();
   waypoints[0].origin.y = waypoints[1].origin.y = -390;
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(num_waypoints, 4);
   PASS();

   TEST("teleport that lost its route is removed");
   setup_teleport_room();
   setup_waypoint(4, Vector(182, 232, 36), W_FL_TELEPORT, 0);
   setup_path(0, 4);
   waypoints[2].origin.x = 1600;
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_FALSE(WaypointHasPath(0, 4));
   ASSERT_INT(count_teleport_waypoints(), 0);
   ASSERT_INT(waypoints[4].flags, (int)W_FL_DELETED);
   PASS();

   TEST("no free waypoints");
   setup_teleport_room();
   for (int i = 4; i < MAX_WAYPOINTS; i++)
      setup_waypoint(i, Vector(0, 0, 3000), W_FL_AIMING, 0);
   ASSERT_FALSE(WaypointConnectTeleports());
   waypoints[4].flags = W_FL_DELETED;
   ASSERT_FALSE(WaypointConnectTeleports());
   load_teleports_again();
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(waypoints[4].flags, (int)W_FL_DELETED);
   PASS();

   return 0;
}

static int test_teleport_chain(void)
{
   TEST("teleport to other teleport");
   setup_teleport_rooms();
   setup_teleport_dest("second", Vector(-300, -300, 0));
   setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "second");
   setup_teleport(Vector(-332, -332, 0), Vector(-268, -268, 100), "dest");
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 2);
   ASSERT_TRUE(WaypointHasPath(4, 5));
   ASSERT_TRUE(WaypointHasPath(5, 6));
   PASS();

   TEST("teleports to each other");
   setup_teleport_rooms();
   setup_teleport_dest("first", Vector(180, 230, 0));
   setup_teleport_dest("second", Vector(-300, -300, 0));
   setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "second");
   setup_teleport(Vector(-332, -332, 0), Vector(-268, -268, 100), "first");
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 0);
   PASS();

   TEST("chain without a way forward");
   setup_teleport_rooms();
   waypoints[2].origin.x = 1600;
   setup_teleport_dest("second", Vector(-300, -300, 0));
   setup_teleport(Vector(-332, -332, 0), Vector(-268, -268, 100), "dest");
   setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "second");
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 0);
   ASSERT_INT(num_waypoints, 4);
   PASS();

   return 0;
}

static int test_teleport_shapes(void)
{
   TEST("teleport on a wall");
   setup_teleport_rooms();
   add_box(100, 210, 0, 200, 400, 200);
   setup_teleport(Vector(130, 208, 0), Vector(170, 212, 100), "dest");
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 1);
   ASSERT_TRUE(waypoints[4].origin.y < 194.0f);
   PASS();

   TEST("waypoints at equal distance");
   setup_teleport_rooms();
   add_box(170, -100, 0, 190, 100, 400);
   add_box(170, -100, 0, 500, -80, 400);
   setup_waypoint(0, Vector(80, 0, 36), 0, 0);
   setup_waypoint(1, Vector(380, 0, 36), 0, 0);
   setup_teleport(Vector(200, -20, 0), Vector(260, 20, 100), "dest");
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 1);
   ASSERT_FALSE(WaypointHasPath(0, 4));
   ASSERT_TRUE(WaypointHasPath(1, 4));
   PASS();

   TEST("teleport in the air");
   setup_teleport_rooms();
   setup_teleport(Vector(150, 200, 90), Vector(214, 264, 110), "dest");
   ASSERT_FALSE(WaypointConnectTeleports());
   PASS();

   TEST("teleport on the bottom of a pit");
   setup_teleport_rooms();
   num_boxes = 0;
   add_box(-400, -400, -64, 2000, 100, 0);
   add_box(-400, 100, -300, 2000, 400, -100);
   add_box(600, -400, 0, 620, 400, 400);
   setup_teleport(Vector(-400, 100, -100), Vector(600, 400, -90), "dest");
   setup_waypoint(4, Vector(100, 90, 36), 0, 0);
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 1);
   ASSERT_TRUE(WaypointHasPath(4, 5));
   ASSERT_TRUE(waypoints[5].origin.z < -50.0f);
   PASS();

   TEST("overlapping teleports with different destinations are not used");
   setup_teleport_room();
   setup_teleport_dest("other", Vector(1000, 100, 0));
   setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "other");
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(num_waypoints, 4);
   PASS();

   return 0;
}

// Upper floor from x -400 to 0, and a lower floor from there to 800
static void setup_ledge(float height, float gap = 0)
{
   reset_waypoint_state();
   box_world_reset();
   g_waypoint_paths = TRUE;
   add_box(-400, -200, -600, 0, 200, height);
   add_box(gap, -200, -600, 800, 200, 0);
   add_box(-400, -200, -700, 800, 200, -600);
   setup_waypoint(0, Vector(-100, 0, height + 36), 0, 0);
   setup_waypoint(1, Vector(200, 0, 36), 0, 0);
   setup_path(0, 1);
}

static int fall_water_contents(const float *v)
{
   return (v[2] < 10 && v[0] > 20) ? CONTENTS_WATER : CONTENTS_EMPTY;
}

static int test_WaypointFallHurts(void)
{
   printf("WaypointFallHurts:\n");

   const struct { const char *name; float height, gap; qboolean hurts; } cases[] = {
      { "no ledge",                                       0,   0, FALSE },
      { "ledge that does not hurt",                     205,   0, FALSE },
      { "ledge that hurts",                             215,   0, TRUE },
      { "narrow gap, bot jumps over it",                  0,  64, FALSE },
      { "wide gap, bot falls to the bottom",              0, 280, TRUE },
      { "gap to a lower floor, jump makes landing hurt", 180, 64, TRUE },
      { "gap to a little lower floor",                  100,  64, FALSE },
   };

   for (const auto &c : cases)
   {
      TEST(c.name);
      setup_ledge(c.height, c.gap);
      if (c.gap > 200)
         waypoints[1].origin.x = c.gap + 20;
      ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), c.hurts);
      PASS();
   }

   TEST("narrow floor on the way, bot falls past it");
   setup_ledge(300);
   add_box(0, -200, 0, 40, 200, 150);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), TRUE);
   PASS();

   TEST("wide floor on the way, bot falls past it");
   setup_ledge(300);
   add_box(0, -200, 0, 120, 200, 150);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), TRUE);
   PASS();

   TEST("floor in the middle stops the fall");
   setup_ledge(300);
   add_box(0, -200, 0, 240, 200, 150);
   waypoints[1].origin.x = 290;
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), FALSE);
   PASS();

   TEST("floor under a low ceiling stops the fall");
   setup_ledge(300);
   add_box(0, -200, 0, 240, 200, 150);
   add_box(20, -200, 230, 280, 200, 500);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, Vector(290, 0, 36), 0, 800), FALSE);
   PASS();

   TEST("waypoint is in a low place under the floor");
   setup_ledge(0);
   add_box(-400, -200, 60, 800, 200, 300);
   ASSERT_INT(WaypointFallHurts(Vector(-100, 0, 336), Vector(200, 0, 36), 0, 800), TRUE);
   PASS();

   TEST("straight down");
   setup_ledge(0);
   add_box(-400, -200, 250, 0, 200, 300);
   ASSERT_INT(WaypointFallHurts(Vector(10, 0, 336), Vector(10, 0, 36), 0, 800), TRUE);
   PASS();

   TEST("place inside a wall does not make the gap narrower");
   setup_ledge(0, 280);
   waypoints[1].origin.x = 300;
   add_box(140, -200, 20, 150, 200, 50);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), TRUE);
   PASS();

   TEST("bot jumps over a gap with uneven bottom");
   setup_ledge(0, 96);
   add_box(0, -200, -600, 40, 200, -100);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), FALSE);
   PASS();

   TEST("second ledge hurts");
   setup_ledge(300);
   add_box(0, -200, 0, 200, 200, 250);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, Vector(290, 0, 36), 0, 800), TRUE);
   PASS();

   TEST("bot just reaches the other side of the gap");
   setup_ledge(0, 255);
   waypoints[1].origin.x = 242;
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), FALSE);
   PASS();

   TEST("bot walks down thin stairs above the straight line");
   setup_ledge(0);
   for (int i = 0; i < 4; i++)
      add_box(i ? i * 48 - 48 : -400, -200, 237 - i * 15, i * 48, 200, 245 - i * 15);
   ASSERT_INT(WaypointFallHurts(Vector(-10, 0, 281), Vector(170, 0, 36), 0, 800), FALSE);
   PASS();

   TEST("wide gap at the end of a path longer than 400 units");
   setup_ledge(0, 280);
   ASSERT_INT(WaypointFallHurts(Vector(-390, 0, 36), Vector(300, 0, 36), 0, 800), TRUE);
   PASS();

   TEST("floor in the middle of a path longer than 400 units");
   setup_ledge(300);
   add_box(0, -200, 0, 240, 200, 150);
   ASSERT_INT(WaypointFallHurts(Vector(-390, 0, 336), Vector(290, 0, 36), 0, 800), FALSE);
   PASS();

   TEST("gravity");
   setup_ledge(300);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 400), FALSE);
   setup_ledge(150);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 1200), TRUE);
   PASS();

   TEST("way up");
   setup_ledge(300);
   ASSERT_INT(WaypointFallHurts(waypoints[1].origin, waypoints[0].origin, 0, 800), FALSE);
   PASS();

   TEST("water at the bottom");
   setup_ledge(300);
   mock_point_contents_fn = fall_water_contents;
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, 0, 800), FALSE);
   PASS();

   TEST("ladder");
   setup_ledge(300);
   ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, W_FL_LADDER, 800), FALSE);
   PASS();

   TEST("waypoints near the floor");
   for (int i = 0; i < 2; i++)
   {
      setup_ledge(300);
      waypoints[0].origin.z -= 17;
      waypoints[1].origin.z -= 17;
      ASSERT_INT(WaypointFallHurts(waypoints[0].origin, waypoints[1].origin, i ? W_FL_CROUCH : 0, 800), TRUE);
   }
   PASS();

   return 0;
}

static void calculate_routes(void)
{
   WaypointRouteInit(TRUE);
   while (WaypointSlowFloyds() != -1) {}
}

static int test_fall_distance(void)
{
   printf("Extra distance of falls:\n");

   TEST("only way down is still used");
   setup_ledge(250);
   calculate_routes();
   ASSERT_INT(WaypointRouteFromTo(0, 1), 1);
   ASSERT_FLOAT_NEAR(WaypointDistanceFromTo(0, 1), 390 + WAYPOINT_FALL_DISTANCE, 1.0f);
   PASS();

   TEST("other way that is little longer is taken");
   setup_ledge(250);
   setup_waypoint(2, Vector(-100, 180, 286), 0, 0);
   setup_waypoint(3, Vector(-50, 180, 200), W_FL_LADDER, 0);
   setup_waypoint(4, Vector(50, 180, 36), 0, 0);
   setup_path(0, 2);
   setup_path(2, 3);
   setup_path(3, 4);
   setup_path(4, 1);
   calculate_routes();
   ASSERT_INT(WaypointRouteFromTo(0, 1), 2);
   PASS();

   TEST("waypoint is added during calculation");
   setup_ledge(250);
   WaypointRouteInit(TRUE);
   WaypointSlowFloyds();
   shortest_path[1 * 2 + 0] = 400;
   setup_waypoint(2, Vector(200, 100, 36), 0, 0);
   setup_path(0, 2);
   while (WaypointSlowFloyds() != -1) {}
   ASSERT_FLOAT(WaypointDistanceFromTo(1, 0), 400);
   PASS();

   TEST("too long path stays out of routes");
   setup_ledge(300);
   calculate_routes();
   ASSERT_INT(WaypointRouteFromTo(0, 1), WAYPOINT_UNREACHABLE);
   PASS();

   TEST("bot without route goes to a waypoint where fall does not hurt");
   for (int i = 0; i < 2; i++)
   {
      setup_ledge(250);
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 287);
      waypoints[0].origin.x = -340;
      waypoints[0].flags = i ? W_FL_DELETED : 0;
      ASSERT_INT(WaypointFindReachable(pEntity, REACHABLE_RANGE), i);
   }
   PASS();

   TEST("bot without route: nearest waypoint is safe in low gravity");
   {
      setup_ledge(250);
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(10, 0, 287);
      waypoints[0].origin.x = -340;
      mock_cvar_sv_gravity_val = 400;
      ASSERT_INT(WaypointFindReachable(pEntity, REACHABLE_RANGE), 1);
      mock_cvar_sv_gravity_val = 800;
   }
   PASS();

   TEST("teleport and lift do not get extra distance");
   const struct { int src_flags, dst_flags; } cases[] = { { W_FL_TELEPORT, 0 }, { 0, W_FL_TELEPORT }, { W_FL_LIFT_START, W_FL_LIFT_END } };
   for (const auto &c : cases)
   {
      setup_ledge(250);
      waypoints[0].flags = c.src_flags;
      waypoints[1].flags = c.dst_flags;
      calculate_routes();
      ASSERT_TRUE(WaypointDistanceFromTo(0, 1) < WAYPOINT_FALL_DISTANCE);
   }
   PASS();

   return 0;
}

// Train stands between waypoints 0 and 1, way around it goes through 2 and 3.
static edict_t *setup_train(void)
{
   setup_ledge(0);
   setup_waypoint(2, Vector(-100, 150, 36), 0, 0);
   setup_waypoint(3, Vector(200, 150, 36), 0, 0);
   setup_path(0, 2);
   setup_path(2, 3);
   setup_path(3, 1);

   edict_t *train = setup_entity("func_tracktrain", Vector(50, 0, 20));
   train->v.solid = SOLID_BSP;
   train->v.absmin = Vector(0, -40, 5);
   train->v.absmax = Vector(100, 40, 45);
   gpGlobals->time = 10;
   return train;
}

static int test_train(void)
{
   printf("Train on the way:\n");

   TEST("other way is taken");
   setup_train();
   calculate_routes();
   ASSERT_INT(WaypointRouteFromTo(0, 1), 2);
   ASSERT_INT(WaypointRouteFromTo(2, 3), 3);
   PASS();

   TEST("way under the train is used when there are no others");
   setup_train();
   WaypointDeletePath(2, 3);
   calculate_routes();
   ASSERT_INT(WaypointRouteFromTo(0, 1), 1);
   ASSERT_FLOAT_NEAR(WaypointDistanceFromTo(0, 1), 300 + WAYPOINT_TRAIN_DISTANCE, 1.0f);
   PASS();

   TEST("moving or passable train and teleport are not avoided");
   for (int i = 0; i < 3; i++)
   {
      edict_t *train = setup_train();
      if (i == 0)
         train->v.velocity = Vector(0, 100, 0);
      else if (i == 1)
         train->v.solid = SOLID_NOT;
      else
         waypoints[0].flags = W_FL_TELEPORT;
      calculate_routes();
      ASSERT_INT(WaypointRouteFromTo(0, 1), 1);
   }
   PASS();

   TEST("train is not at its first stop when map starts");
   {
      edict_t *train = setup_train();
      const Vector v_offset(0, 1000, 0);
      train->v.absmin = train->v.absmin + v_offset;
      train->v.absmax = train->v.absmax + v_offset;
      gpGlobals->time = 1;
      WaypointRouteInit(TRUE);
      for (int i = 0; i < 100; i++)
         ASSERT_INT(WaypointSlowFloyds(), i == 0);
      train->v.absmin = train->v.absmin - v_offset;
      train->v.absmax = train->v.absmax - v_offset;
      gpGlobals->time = 2;
      while (WaypointSlowFloyds() != -1) {}
      ASSERT_INT(WaypointRouteFromTo(0, 1), 2);
   }
   PASS();

   TEST("nearest waypoint is not under a standing train");
   for (int i = 0; i < 2; i++)
   {
      edict_t *train = setup_train();
      waypoints[1].origin = Vector(-10, 0, 36);
      train->v.velocity.y = i * 100;
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(-40, 0, 36);
      ASSERT_INT(WaypointFindNearest(pEntity, REACHABLE_RANGE), i);
      ASSERT_INT(WaypointFindReachable(pEntity, REACHABLE_RANGE), i);
   }
   PASS();

   return 0;
}

static int test_teleport_cleanup(void)
{
   TEST("paths through teleport are removed");
   setup_teleport_rooms();
   setup_teleport(Vector(130, -400, 0), Vector(170, 400, 100), "dest");
   ASSERT_TRUE(WaypointHasPath(0, 1));
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_FALSE(WaypointHasPath(0, 1));
   ASSERT_FALSE(WaypointHasPath(1, 0));
   ASSERT_TRUE(WaypointHasPath(2, 3));
   ASSERT_TRUE(ladder_has_route(0, 3));
   PASS();

   TEST("old waypoint inside teleport is taken to use");
   setup_teleport_room();
   setup_waypoint(4, Vector(182, 232, 36), 0, 0);
   setup_path(0, 4);
   setup_path(4, 0);
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(waypoints[4].flags, W_FL_TELEPORT);
   ASSERT_FALSE(WaypointHasPath(4, 0));
   ASSERT_TRUE(WaypointHasPath(0, 4));
   ASSERT_TRUE(WaypointHasPath(4, 5));
   PASS();

   TEST("destination was moved since waypoints were saved");
   setup_teleport_room();
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_TRUE(WaypointHasPath(4, 5));
   {
      edict_t *pDest = NULL;
      while (!FNullEnt(pDest = UTIL_FindEntityByClassname(pDest, "info_teleport_destination")))
         pDest->v.origin = Vector(1400, 100, 0);
   }
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_FALSE(WaypointHasPath(4, 5));
   ASSERT_INT(WaypointNumberOfPaths(4), 1);
   ASSERT_TRUE(WaypointHasPath(4, 6));
   ASSERT_FALSE(WaypointConnectTeleports());
   PASS();

   TEST("old waypoint inside two teleports with different destinations");
   setup_teleport_room();
   setup_teleport_dest("other", Vector(1400, 100, 0));
   setup_teleport(Vector(214, 200, 0), Vector(278, 264, 100), "other");
   setup_waypoint(4, Vector(214, 232, 36), W_FL_TELEPORT, 0);
   setup_path(0, 4);
   setup_path(4, 2);
   setup_path(4, 3);
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 2);
   for (int i = 0; i < num_waypoints; i++)
      if (WaypointIsTeleport(i))
         ASSERT_INT(WaypointNumberOfPaths(i), 1);
   ASSERT_TRUE(waypoints[4].flags == (int)W_FL_DELETED || waypoints[4].origin.x != 214.0f);
   PASS();

   TEST("floor of a ladder is not in teleport");
   setup_ladder_room();
   TeleportsReset();
   setup_waypoint(2, Vector(-60, 0, 46), W_FL_TELEPORT, 0);
   WaypointConnectLadders();
   ASSERT_INT(waypoints[2].flags, W_FL_TELEPORT);
   ASSERT_INT(WaypointNumberOfPaths(2), 0);
   for (int i = 0; i < num_waypoints; i++)
      if (waypoints[i].flags & W_FL_LADDER)
         ASSERT_FALSE(WaypointHasPath(2, i));
   PASS();

   TEST("unmarked waypoint in teleport next to a ladder");
   setup_ladder_room();
   {
      int count[2];
      for (int i = 0; i < 2; i++)
      {
         setup_ladder_room();
         TeleportsReset();
         if (i == 1)
         {
            setup_teleport_dest("dest", Vector(300, 0, 170));
            setup_teleport(Vector(-70, 40, 10), Vector(-60, 50, 80), "dest");
            setup_waypoint(2, Vector(-60, 30, 46), 0, 0);
         }
         ASSERT_TRUE(WaypointRepair());
         ASSERT_TRUE(ladder_has_route(0, 1));
         ASSERT_TRUE(ladder_has_route(1, 0));
         count[i] = count_ladder_waypoints();
      }
      ASSERT_INT(count[0], count[1]);
      ASSERT_FALSE(waypoints[2].flags & W_FL_LADDER);
   }
   PASS();

   TEST("teleport is a way out of water");
   setup_teleport_room();
   waypoints[1].origin = Vector(-300, -300, 36);
   paths[0].last_idx_used = paths[1].last_idx_used = 0;
   mock_point_contents_fn = [](const float *v) { return (v[0] < 600.0f && v[2] < 80.0f) ? CONTENTS_WATER : CONTENTS_EMPTY; };
   ASSERT_FALSE(ladder_has_route(1, 3));
   ASSERT_TRUE(WaypointRepair());
   ASSERT_TRUE(ladder_has_route(0, 3));
   ASSERT_TRUE(ladder_has_route(1, 3));
   PASS();

   TEST("way forward from teleport comes from water repair");
   setup_teleport_room();
   waypoints[2].origin = Vector(1000, 0, 36);
   waypoints[3].origin = Vector(1300, 0, 36);
   paths[2].last_idx_used = paths[3].last_idx_used = 0;
   mock_point_contents_fn = [](const float *v) { return (v[0] > 620.0f && v[0] < 1250.0f && v[2] < 80.0f) ? CONTENTS_WATER : CONTENTS_EMPTY; };
   ASSERT_FALSE(WaypointConnectTeleports());
   ASSERT_INT(count_teleport_waypoints(), 0);
   ASSERT_TRUE(WaypointRepair());
   ASSERT_INT(count_teleport_waypoints(), 1);
   ASSERT_TRUE(ladder_has_route(0, 3));
   PASS();

   TEST("falling to the first one of teleports above each other");
   for (int i = 0; i < 2; i++)
   {
      setup_teleport_rooms();
      setup_teleport_dest("shaft", Vector(-300, -300, 300));
      setup_teleport_dest("other", Vector(1400, 100, 0));
      setup_teleport(Vector(150, 200, 0), Vector(214, 264, 100), "shaft");
      setup_teleport(Vector(-332, -332, i ? 200 : 0), Vector(-268, -268, i ? 220 : 100), i ? "other" : "dest");
      setup_teleport(Vector(-332, -332, i ? 0 : 200), Vector(-268, -268, i ? 100 : 220), i ? "dest" : "other");
      setup_waypoint(4, Vector(-300, -300, 240), W_FL_TELEPORT, 0);
      ASSERT_TRUE(WaypointConnectTeleports());
      for (int j = 0; j < num_waypoints; j++)
         if (WaypointIsTeleport(j) && waypoints[j].origin.x > 0)
            ASSERT_TRUE(WaypointHasPath(j, 4));
      ASSERT_TRUE(WaypointIsTeleport(4));
   }
   PASS();

   TEST("teleport that is not in the map anymore");
   setup_teleport_rooms();
   setup_waypoint(4, Vector(182, 232, 36), W_FL_TELEPORT, 0);
   setup_path(0, 4);
   setup_path(4, 2);
   ASSERT_TRUE(WaypointConnectTeleports());
   ASSERT_INT(waypoints[4].flags, 0);
   ASSERT_FALSE(WaypointHasPath(4, 2));
   ASSERT_TRUE(WaypointHasPath(4, 0));
   PASS();

   TEST("teleports are not used for autowaypointing");
   setup_teleport_room();
   WaypointConnectTeleports();
   {
      int onepath = -1;
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = Vector(180, 100, 36);
      players[ENTINDEX(pEntity) - 1].last_waypoint = -1;
      WaypointAutowayFindNearest(ENTINDEX(pEntity) - 1, pEntity, 200.0f, onepath);
      ASSERT_TRUE(onepath != 4);
   }
   PASS();

   TEST("teleport waypoint is drawn");
   setup_teleport_room();
   WaypointConnectTeleports();
   g_waypoint_on = TRUE;
   g_auto_waypoint = FALSE;
   gpGlobals->time = 100.0f;
   msg_begin_call_count = 0;
   g_engfuncs.pfnMessageBegin = counting_pfnMessageBegin;
   {
      edict_t *pEntity = mock_alloc_edict();
      pEntity->v.origin = waypoints[4].origin;
      for (int i = 0; i < num_waypoints; i++)
         wp_display_time[i] = (i == 4) ? 0.0f : 200.0f;
      WaypointThink(pEntity);
      ASSERT_TRUE(msg_begin_call_count > 0);
   }
   PASS();

   return 0;
}

int main()
{
   int rc = 0;

   rc |= test_WaypointConnectWater();
   rc |= test_swim_search_limits();
   rc |= test_WaypointFindNearestLand();

   rc |= test_WaypointIsRouteValid();
   rc |= test_WaypointFree();
   rc |= test_WaypointInit();
   rc |= test_WaypointAddDeletePath();
   rc |= test_WaypointFindPath();
   rc |= test_WaypointPathCounts();
   rc |= test_WaypointTrim();
   rc |= test_WaypointFindRandomGoal();
   rc |= test_WaypointFindNearestGoal();
   rc |= test_WaypointRouteMatrix();
   rc |= test_WaypointSaveLoad();
   rc |= test_WaypointLoadCorrupt();
   rc |= test_WaypointSaveFloydsMatrix();
   rc |= test_WaypointReachable();
   rc |= test_WaypointMakePathsWith();
   rc |= test_WaypointFixOldWaypoints();
   rc |= test_WaypointSearchItems();
   rc |= test_CollectMapSpawnItems();
   rc |= test_WaypointAddLift();
   rc |= test_WaypointFindNearest();
   rc |= test_WaypointFindReachable();
   rc |= test_WaypointFindItem();
   rc |= test_WaypointAdd();
   rc |= test_WaypointAddSpawnObjects();
   rc |= test_WaypointBlockList();
   rc |= test_WaypointSlowFloydsHelpers();
   rc |= test_WaypointDrawBeam();
   rc |= test_waypoint_searches_reset();
   rc |= test_WaypointRouteInit();
   rc |= test_WaypointAutowaypointing();
   rc |= test_WaypointThink();
   rc |= test_WaypointThinkBeamColors();
   rc |= test_CollectMapSpawnItemsExtra();
   rc |= test_WaypointSearchItemsExtra();
   rc |= test_WaypointFindNearestGoalItemFiltering();
   rc |= test_WaypointReachableWater();
   rc |= test_WaypointAutowayExtraBranches();
   rc |= test_WaypointConnectLadders();
   rc |= test_WaypointRepairSave();
   rc |= test_ladder_geometry();
   rc |= test_WaypointAutowayLadder();
   rc |= test_WaypointSaveError();
   rc |= test_WaypointAddLiftExtra();
   rc |= test_WaypointAddLiftRepair();
   rc |= test_WaypointInlineWrappers();
   rc |= test_WaypointConnectTeleports();
   rc |= test_teleport_autosave();
   rc |= test_teleport_no_route();
   rc |= test_teleport_chain();
   rc |= test_teleport_shapes();
   rc |= test_teleport_cleanup();
   rc |= test_WaypointFallHurts();
   rc |= test_fall_distance();
   rc |= test_train();

   cleanup_temp_dir();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return rc ? 1 : (tests_passed < tests_run ? 1 : 0);
}
