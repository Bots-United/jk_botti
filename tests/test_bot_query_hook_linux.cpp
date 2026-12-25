//
// JK_Botti - tests for bot_query_hook_linux.cpp
//
// test_bot_query_hook_linux.cpp
//
// Uses #include approach to test static functions:
// construct_jmp_instruction, hook/unhook mechanics.
//

#include <stdlib.h>
#include <string.h>

// ============================================================
// Stubs for bot_query_hook.h symbols
// ============================================================

int bot_conntimes = 0;

void UTIL_ConsolePrintf(const char *fmt, ...) { (void)fmt; }

void BotReplaceConnectionTime(const char *name, float *timeslot)
{ (void)name; (void)timeslot; }

// sendto_hook is used by __replacement_sendto
#include <sys/types.h>
#include <sys/socket.h>
ssize_t sendto_hook(int socket, const void *message, size_t length, int flags,
                    const struct sockaddr *dest_addr, socklen_t dest_len)
{
   (void)socket; (void)message; (void)flags;
   (void)dest_addr; (void)dest_len;
   return (ssize_t)length;
}

#include <sys/mman.h>

// Record the range passed to mprotect
static unsigned long last_mprotect_addr = 0;
static size_t last_mprotect_len = 0;

static int recording_mprotect(void *addr, size_t len, int prot)
{
   last_mprotect_addr = (unsigned long)addr;
   last_mprotect_len = len;
   return mprotect(addr, len, prot);
}

// Lets tests choose the address that the hook sees as &sendto
typedef ssize_t (*test_sendto_t)(int, const void *, size_t, int,
                                 const struct sockaddr *, socklen_t);
static test_sendto_t test_sendto_entry = &sendto;

// Include the source under test
#define mprotect recording_mprotect
#define sendto (*test_sendto_entry)
#include "../bot_query_hook_linux.cpp"
#undef sendto
#undef mprotect

#include "test_common.h"

// ============================================================
// Tests for construct_jmp_instruction
// ============================================================

static int test_construct_jmp_basic(void)
{
   TEST("construct_jmp_instruction: jmp forward");

   unsigned char buf[BYTES_SIZE];
   memset(buf, 0, sizeof(buf));

   void *place = (void *)0x1000;
   void *target = (void *)0x2000;

   construct_jmp_instruction(buf, place, target);

   // jmp opcode
   ASSERT_INT(buf[0], 0xE9);

   // Check relative offset (relative to end of the jmp instruction = place + 5)
   unsigned long offset;
   memcpy(&offset, buf + 1, sizeof(offset));
   unsigned long expected = (unsigned long)target - ((unsigned long)place + BYTES_SIZE);
   ASSERT_TRUE(offset == expected);

   PASS();
   return 0;
}

static int test_construct_jmp_backward(void)
{
   TEST("construct_jmp_instruction: backward jump offset");

   unsigned char buf[BYTES_SIZE];
   memset(buf, 0, sizeof(buf));

   void *place = (void *)0x2000;
   void *target = (void *)0x1000;

   construct_jmp_instruction(buf, place, target);

   // jmp opcode
   ASSERT_INT(buf[0], 0xE9);

   unsigned long offset;
   memcpy(&offset, buf + 1, sizeof(offset));
   unsigned long expected = (unsigned long)target - ((unsigned long)place + BYTES_SIZE);
   ASSERT_TRUE(offset == expected);

   PASS();
   return 0;
}

static int test_has_endbr32(void)
{
   TEST("has_endbr32: detects landing pad");

   unsigned char with[]    = { 0xf3, 0x0f, 0x1e, 0xfb, 0x55 };
   unsigned char without[] = { 0x55, 0x89, 0xe5, 0x00, 0x00 };

   ASSERT_TRUE(has_endbr32(with) == true);
   ASSERT_TRUE(has_endbr32(without) == false);

   PASS();
   return 0;
}

// ============================================================
// Tests for hook/unhook state machine
// ============================================================

static int test_unhook_when_not_hooked(void)
{
   TEST("unhook_sendto_function: not hooked -> true");

   is_sendto_hook_setup = false;
   ASSERT_TRUE(unhook_sendto_function() == true);
   ASSERT_TRUE(is_sendto_hook_setup == false);

   PASS();
   return 0;
}

static int test_hook_sendto(void)
{
   TEST("hook_sendto_function: hooks sendto and writes JMP");

   is_sendto_hook_setup = false;
   sendto_original = NULL;
   memset(sendto_new_bytes, 0, sizeof(sendto_new_bytes));
   memset(sendto_old_bytes, 0, sizeof(sendto_old_bytes));

   bool ok = hook_sendto_function();
   ASSERT_TRUE(ok);
   ASSERT_TRUE(is_sendto_hook_setup);

   // sendto_original should be non-null (resolved &sendto)
   ASSERT_TRUE(sendto_original != NULL);

   // sendto_original is the patch site (past endbr32 if present); it now holds
   // our 5-byte JMP forwarder.
   ASSERT_INT(((unsigned char *)sendto_original)[0], 0xE9);

   // The old bytes should have been saved
   // We can verify by unhooking and checking restoration
   ASSERT_TRUE(unhook_sendto_function());
   ASSERT_TRUE(is_sendto_hook_setup == false);

   // After unhook, sendto should have its original first bytes restored
   ASSERT_INT(memcmp((void *)sendto_original, sendto_old_bytes, BYTES_SIZE), 0);

   PASS();
   return 0;
}

static int test_hook_already_hooked(void)
{
   TEST("hook_sendto_function: already hooked -> true immediately");

   is_sendto_hook_setup = false;
   ASSERT_TRUE(hook_sendto_function());
   ASSERT_TRUE(is_sendto_hook_setup);

   // Second call should return true without re-hooking
   ASSERT_TRUE(hook_sendto_function());

   // Cleanup
   unhook_sendto_function();

   PASS();
   return 0;
}

// Hooks a fake sendto at `offset` from the start of the middle one of three
// pages, and checks which pages were made writable. The first page is unmapped.
static int check_hook_pages(long offset, long first_page, size_t num_pages)
{
   unsigned char *pages = (unsigned char *)mmap(NULL, PAGE_SIZE * 3,
      PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
   ASSERT_TRUE(pages != MAP_FAILED);
   memset(pages, 0x90, PAGE_SIZE * 3);
   ASSERT_INT(mprotect(pages, PAGE_SIZE * 3, PROT_READ|PROT_EXEC), 0);
   ASSERT_INT(munmap(pages, PAGE_SIZE), 0);

   unsigned char *entry = pages + PAGE_SIZE + offset;

   is_sendto_hook_setup = false;
   test_sendto_entry = (test_sendto_t)entry;
   bool ok = hook_sendto_function();
   test_sendto_entry = &sendto;

   ASSERT_TRUE(ok);
   ASSERT_PTR_EQ((void *)sendto_original, (void *)entry);
   ASSERT_INT(entry[0], 0xE9);
   ASSERT_INT((int)(last_mprotect_addr - (unsigned long)pages), (int)(first_page * PAGE_SIZE));
   ASSERT_INT((int)last_mprotect_len, (int)(num_pages * PAGE_SIZE));

   ASSERT_TRUE(unhook_sendto_function());
   ASSERT_INT(entry[0], 0x90);

   munmap(pages + PAGE_SIZE, PAGE_SIZE * 2);
   return 0;
}

static int test_hook_page_aligned_entry(void)
{
   TEST("hook_sendto_function: entry at start of page");
   if (check_hook_pages(0, 1, 1))
      return 1;
   PASS();
   return 0;
}

static int test_hook_entry_at_page_end(void)
{
   TEST("hook_sendto_function: 8 byte window at end of page");
   if (check_hook_pages((long)PAGE_SIZE - 8, 1, 1))
      return 1;
   PASS();
   return 0;
}

static int test_hook_entry_crosses_page(void)
{
   TEST("hook_sendto_function: 8 byte window crosses page end");
   if (check_hook_pages((long)PAGE_SIZE - 7, 1, 2))
      return 1;
   PASS();
   return 0;
}

// Hooks through a PLT entry `jmp *got`, with or without endbr32 before it
static int check_hook_follows_plt(bool endbr)
{
   static void *got;
   unsigned char *page = (unsigned char *)mmap(NULL, PAGE_SIZE,
      PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
   ASSERT_TRUE(page != MAP_FAILED);
   memset(page, 0x90, PAGE_SIZE);

   unsigned char endbr32[ENDBR32_SIZE] = { 0xf3, 0x0f, 0x1e, 0xfb };
   unsigned char plt[ENDBR32_SIZE + 6];
   size_t plt_size = 0;
   void **got_addr = &got;

   if (endbr)
   {
      memcpy(plt, endbr32, ENDBR32_SIZE);
      plt_size += ENDBR32_SIZE;
   }
   plt[plt_size++] = 0xff;
   plt[plt_size++] = 0x25;
   memcpy(plt + plt_size, &got_addr, sizeof(got_addr));
   plt_size += sizeof(got_addr);
   memcpy(page, plt, plt_size);

   unsigned char *target = page + 64;
   memcpy(target, endbr32, ENDBR32_SIZE);
   got = target;

   is_sendto_hook_setup = false;
   test_sendto_entry = (test_sendto_t)page;
   bool ok = hook_sendto_function();
   test_sendto_entry = &sendto;

   ASSERT_TRUE(ok);
   ASSERT_PTR_EQ((void *)sendto_original, (void *)(target + ENDBR32_SIZE));
   ASSERT_INT(target[ENDBR32_SIZE], 0xE9);
   ASSERT_INT(memcmp(page, plt, plt_size), 0);

   ASSERT_TRUE(unhook_sendto_function());
   munmap(page, PAGE_SIZE);
   return 0;
}

static int test_hook_follows_plt(void)
{
   TEST("hook_sendto_function: follows PLT entry");
   if (check_hook_follows_plt(false))
      return 1;
   PASS();
   return 0;
}

static int test_hook_follows_endbr32_plt(void)
{
   TEST("hook_sendto_function: follows PLT entry with endbr32");
   if (check_hook_follows_plt(true))
      return 1;
   PASS();
   return 0;
}

static int test_call_original_sendto_via_sendmsg(void)
{
   TEST("call_original_sendto: uses sendmsg internally");

   // call_original_sendto uses sendmsg to bypass the hook.
   // We can't easily test the actual system call, but we can verify
   // it doesn't crash and returns something reasonable with an invalid socket.
   // Use socket -1 which should fail with -1.
   unsigned char buf[] = "test";
   ssize_t ret = call_original_sendto(-1, buf, sizeof(buf), 0, NULL, 0);

   // With invalid socket, sendmsg should return -1
   ASSERT_INT((int)ret, -1);

   PASS();
   return 0;
}

// ============================================================
// main
// ============================================================

int main(void)
{
   int fail = 0;

   printf("test_bot_query_hook_linux:\n");

   fail |= test_construct_jmp_basic();
   fail |= test_construct_jmp_backward();
   fail |= test_has_endbr32();
   fail |= test_unhook_when_not_hooked();
   fail |= test_hook_sendto();
   fail |= test_hook_already_hooked();
   fail |= test_hook_page_aligned_entry();
   fail |= test_hook_entry_at_page_end();
   fail |= test_hook_entry_crosses_page();
   fail |= test_hook_follows_plt();
   fail |= test_hook_follows_endbr32_plt();
   fail |= test_call_original_sendto_via_sendmsg();

   printf("\n%d/%d tests passed\n", tests_passed, tests_run);
   return fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
