//
// JK_Botti - unit tests for posdata_list.h
//

#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test_common.h"

// Minimal stubs for HL SDK types (no engine deps)
typedef int qboolean;
#define TRUE 1
#define FALSE 0

struct Vector {
   float x, y, z;
};

// Asserts stop the server
static int assert_count = 0;
#define JKASSERT(x) do { if (x) assert_count++; } while(0)

#include "../posdata_list.h"

#define TEST_POOL_SIZE 4

static int test_add_single_node(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata basic operations:\n");

   TEST("add single node: latest and oldest point to it");
   posdata_t *node = posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f, &latest, &oldest);
   ASSERT_TRUE(node != NULL);
   posdata_link_as_latest(&latest, &oldest, node);
   ASSERT_PTR_EQ(latest, node);
   ASSERT_PTR_EQ(oldest, node);
   ASSERT_PTR_NULL(node->older);
   ASSERT_PTR_NULL(node->newer);
   PASS();

   return 0;
}

static int test_add_multiple_nodes(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata list ordering:\n");

   posdata_t *n0 = posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n0);

   posdata_t *n1 = posdata_get_slot(pool, TEST_POOL_SIZE, 2.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n1);

   posdata_t *n2 = posdata_get_slot(pool, TEST_POOL_SIZE, 3.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n2);

   TEST("oldest is first node added");
   ASSERT_PTR_EQ(oldest, n0);
   PASS();

   TEST("latest is last node added");
   ASSERT_PTR_EQ(latest, n2);
   PASS();

   TEST("forward traversal: oldest->newest via ->newer");
   ASSERT_PTR_EQ(n0->newer, n1);
   ASSERT_PTR_EQ(n1->newer, n2);
   ASSERT_PTR_NULL(n2->newer);
   PASS();

   TEST("backward traversal: newest->oldest via ->older");
   ASSERT_PTR_EQ(n2->older, n1);
   ASSERT_PTR_EQ(n1->older, n0);
   ASSERT_PTR_NULL(n0->older);
   PASS();

   return 0;
}

static int test_timetrim_basic(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata timetrim:\n");

   // Add 3 nodes at times 1.0, 2.0, 3.0
   posdata_t *n0 = posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n0);

   posdata_t *n1 = posdata_get_slot(pool, TEST_POOL_SIZE, 2.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n1);

   posdata_t *n2 = posdata_get_slot(pool, TEST_POOL_SIZE, 3.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n2);

   // Trim entries with time <= 1.5 (should remove n0 only)
   posdata_timetrim(&latest, &oldest, 1.5f);

   TEST("timetrim removes old entries");
   ASSERT_INT(n0->inuse, FALSE);
   PASS();

   TEST("timetrim preserves new entries");
   ASSERT_INT(n1->inuse, TRUE);
   ASSERT_INT(n2->inuse, TRUE);
   PASS();

   TEST("timetrim updates oldest pointer");
   ASSERT_PTR_EQ(oldest, n1);
   PASS();

   TEST("timetrim: oldest->older is NULL after trim");
   ASSERT_PTR_NULL(n1->older);
   PASS();

   TEST("timetrim: latest unchanged");
   ASSERT_PTR_EQ(latest, n2);
   PASS();

   return 0;
}

static int test_free_list(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata free_list:\n");

   posdata_t *n0 = posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n0);
   posdata_t *n1 = posdata_get_slot(pool, TEST_POOL_SIZE, 2.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n1);

   posdata_free_list(pool, TEST_POOL_SIZE, &latest, &oldest);

   TEST("free_list: latest is NULL");
   ASSERT_PTR_NULL(latest);
   PASS();

   TEST("free_list: oldest is NULL");
   ASSERT_PTR_NULL(oldest);
   PASS();

   TEST("free_list: all slots cleared");
   int any_inuse = 0;
   for (int i = 0; i < TEST_POOL_SIZE; i++)
      any_inuse |= pool[i].inuse;
   ASSERT_INT(any_inuse, 0);
   PASS();

   return 0;
}

// Regression test: posdata_get_slot stealing an in-use node creates
// a cycle in the linked list (issue #10).
static int test_steal_slot_no_cycle(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata_get_slot cycle regression (#10):\n");

   // Fill all slots
   for (int i = 0; i < TEST_POOL_SIZE; i++) {
      posdata_t *node = posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f + i, &latest, &oldest);
      posdata_link_as_latest(&latest, &oldest, node);
   }

   // All slots are full. Get another slot — this steals the oldest.
   posdata_t *stolen = posdata_get_slot(pool, TEST_POOL_SIZE, 5.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, stolen);

   // Traverse from latest via ->older. If count exceeds pool size, there is a cycle.
   TEST("steal slot: no cycle via ->older traversal");
   int count = 0;
   posdata_t *p = latest;
   while (p) {
      count++;
      if (count > TEST_POOL_SIZE) break;
      p = p->older;
   }
   if (count > TEST_POOL_SIZE) {
      printf("FAIL\n    cycle detected: traversed %d nodes (max %d)\n",
             count, TEST_POOL_SIZE);
      return 1;
   }
   PASS();

   // Also verify the list has the expected number of nodes
   TEST("steal slot: correct node count after steal");
   // After stealing, we should have (pool_size - 1) old nodes + 1 stolen = pool_size
   // But the stolen node was unlinked, so list should have pool_size nodes total
   count = 0;
   p = oldest;
   while (p) {
      count++;
      if (count > TEST_POOL_SIZE) break;
      p = p->newer;
   }
   // With the bug, count may be wrong or infinite. After fix, should be TEST_POOL_SIZE.
   ASSERT_INT(count, TEST_POOL_SIZE);
   PASS();

   return 0;
}

// Regression test: posdata_timetrim dereferences NULL when trimming the
// last remaining node (issue #10, secondary bug).
static int test_timetrim_remove_last_no_crash(void)
{
   printf("posdata_timetrim NULL deref regression (#10):\n");

   TEST("timetrim removing last node: no crash");

   // Run in a subprocess to catch SIGSEGV from the NULL dereference.
   pid_t pid = fork();
   if (pid == 0) {
      posdata_t pool[TEST_POOL_SIZE];
      posdata_t *latest = NULL, *oldest = NULL;
      memset(pool, 0, sizeof(pool));

      // Add one node at time 1.0
      posdata_t *node = posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f, &latest, &oldest);
      posdata_link_as_latest(&latest, &oldest, node);

      // Trim with cutoff >= node's time (removes the only node)
      posdata_timetrim(&latest, &oldest, 1.0f);

      // Verify list is empty
      if (latest != NULL || oldest != NULL)
         _exit(1);

      _exit(0);
   }

   int status;
   waitpid(pid, &status, 0);
   if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
      printf("FAIL\n    child process crashed or returned error (status: 0x%x)\n", status);
      return 1;
   }
   PASS();

   return 0;
}

static int test_future_time_clamp(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata future time clamp:\n");

   // Add a node at time 5.0
   posdata_t *n0 = posdata_get_slot(pool, TEST_POOL_SIZE, 5.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n0);
   n0->time = 100.0f;  // simulate a future time

   // get_slot with current_time=10.0 should clamp the future node's time
   posdata_t *n1 = posdata_get_slot(pool, TEST_POOL_SIZE, 10.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n1);

   TEST("future time clamped to current_time");
   ASSERT_TRUE(n0->time <= 10.0f);
   PASS();

   return 0;
}

static int test_timetrim_empty_list(void)
{
   posdata_t *latest = NULL, *oldest = NULL;

   printf("posdata timetrim on empty list:\n");

   TEST("timetrim on empty list: no crash");
   posdata_timetrim(&latest, &oldest, 5.0f);
   ASSERT_PTR_NULL(latest);
   ASSERT_PTR_NULL(oldest);
   PASS();

   return 0;
}

static int test_timetrim_all_removed(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata timetrim removes all entries:\n");

   // Add 3 nodes at times 1.0, 2.0, 3.0
   posdata_t *n0 = posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n0);
   posdata_t *n1 = posdata_get_slot(pool, TEST_POOL_SIZE, 2.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n1);
   posdata_t *n2 = posdata_get_slot(pool, TEST_POOL_SIZE, 3.0f, &latest, &oldest);
   posdata_link_as_latest(&latest, &oldest, n2);

   // Trim all entries (cutoff >= all times)
   posdata_timetrim(&latest, &oldest, 10.0f);

   TEST("all removed: latest is NULL");
   ASSERT_PTR_NULL(latest);
   PASS();

   TEST("all removed: oldest is NULL");
   ASSERT_PTR_NULL(oldest);
   PASS();

   TEST("all removed: all slots freed");
   ASSERT_INT(n0->inuse, FALSE);
   ASSERT_INT(n1->inuse, FALSE);
   ASSERT_INT(n2->inuse, FALSE);
   PASS();

   TEST("all removed: no assert");
   ASSERT_INT(assert_count, 0);
   PASS();

   return 0;
}

static int test_time_step_backwards(void)
{
   posdata_t pool[TEST_POOL_SIZE];
   posdata_t *latest = NULL, *oldest = NULL;
   memset(pool, 0, sizeof(pool));

   printf("posdata time order when time steps backwards:\n");

   for (int i = 0; i < 3; i++)
      posdata_link_as_latest(&latest, &oldest, posdata_get_slot(pool, TEST_POOL_SIZE, 1.0f + i, &latest, &oldest));

   // first slot is free, the rest are in use
   posdata_timetrim(&latest, &oldest, 1.5f);
   posdata_link_as_latest(&latest, &oldest, posdata_get_slot(pool, TEST_POOL_SIZE, 2.5f, &latest, &oldest));

   TEST("no node is newer than the latest one");
   int count = 0;
   for (posdata_t *node = latest; node; node = node->older, count++)
      ASSERT_TRUE(!node->older || node->older->time <= node->time);
   ASSERT_INT(count, 3);
   ASSERT_TRUE(latest->time == 2.5f && latest->older->time == 2.5f && oldest->time == 2.0f);
   PASS();

   return 0;
}

int main(void)
{
   int rc = 0;

   printf("=== posdata_list tests ===\n\n");

   rc |= test_add_single_node();
   printf("\n");
   rc |= test_add_multiple_nodes();
   printf("\n");
   rc |= test_timetrim_basic();
   printf("\n");
   rc |= test_free_list();
   printf("\n");
   rc |= test_steal_slot_no_cycle();
   printf("\n");
   rc |= test_timetrim_remove_last_no_crash();
   printf("\n");
   rc |= test_future_time_clamp();
   printf("\n");
   rc |= test_timetrim_empty_list();
   printf("\n");
   rc |= test_timetrim_all_removed();
   printf("\n");
   rc |= test_time_step_backwards();

   printf("\n%d/%d tests passed.\n", tests_passed, tests_run);

   if (rc || tests_passed != tests_run) {
      printf("SOME TESTS FAILED!\n");
      return 1;
   }

   printf("All tests passed.\n");
   return 0;
}
