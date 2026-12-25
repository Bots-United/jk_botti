/*
 * Clock for running HLDS faster than real time, for LD_PRELOAD. Used by hlds_compare.py.
 *
 * When the main thread sleeps, clock is moved forward instead of waiting. After FAST_CLOCK_SECONDS clock
 * runs at normal speed and file FAST_CLOCK_DONE is created. Other threads see the same clock, but really
 * sleep: they are not part of the game, and have to give processor time to it.
 *
 * gcc -m32 -O2 -shared -fPIC -o fast_clock.so fast_clock.c -ldl
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define SECOND 1000000000LL
#define MAX_SECONDS 100000000LL   /* 3 years: sums fit in int64_t, and the clock in 32-bit time_t */

enum { REAL_SPEED, FAST, FINISHED };

static int state = REAL_SPEED;
static int64_t start[4];   /* indexed by clock_index() */
static int64_t forward;    /* from start */
static int64_t finished;   /* real monotonic clock when limit was reached */
static int64_t limit;
static const char *done_path;
static __thread int is_main = -1;

typedef int (*select_t)(int, fd_set *, fd_set *, fd_set *, struct timeval *);
static select_t next_select;

static int64_t real_clock(clockid_t id)
{
   struct timespec ts;

   syscall(SYS_clock_gettime, id, &ts);
   return ts.tv_sec * SECOND + ts.tv_nsec;
}

/* -1 for clocks that are not changed */
static int clock_index(clockid_t id)
{
   switch (id)
   {
      case CLOCK_REALTIME:
      case CLOCK_REALTIME_COARSE:
         return 0;
      case CLOCK_MONOTONIC:
      case CLOCK_MONOTONIC_COARSE:
         return 1;
      case CLOCK_MONOTONIC_RAW:
         return 2;
      case CLOCK_BOOTTIME:
         return 3;
      default:
         return -1;
   }
}

static int64_t duration(int64_t seconds, int64_t ns)
{
   return seconds < MAX_SECONDS ? seconds * SECOND + ns : MAX_SECONDS * SECOND;
}

static int is_main_thread(void)
{
   if (is_main < 0)
      is_main = syscall(SYS_gettid) == getpid();
   return is_main;
}

static int is_fast(void)
{
   return __atomic_load_n(&state, __ATOMIC_ACQUIRE) == FAST && is_main_thread();
}

/* The thread that called fork() is the main thread of the new process. */
static void after_fork(void)
{
   is_main = 1;
}

static select_t find_select(void)
{
   select_t found = (select_t)dlsym(RTLD_NEXT, "select");

   __atomic_store_n(&next_select, found, __ATOMIC_RELAXED);
   return found;
}

/* Only the main thread calls this, but its signal handler can interrupt this and call it too. */
static void move_forward(int64_t ns)
{
   int64_t moved = __atomic_add_fetch(&forward, ns, __ATOMIC_RELAXED);
   int64_t not_set = 0;
   int saved_errno = errno;
   int fd;

   if (moved < limit)
      return;

   __atomic_compare_exchange_n(&finished, &not_set, real_clock(CLOCK_MONOTONIC), 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
   __atomic_store_n(&state, FINISHED, __ATOMIC_RELEASE);

   if (done_path && (fd = open(done_path, O_CREAT | O_WRONLY, 0644)) >= 0)
      close(fd);
   errno = saved_errno;
}

__attribute__((constructor)) static void fast_clock_init(void)
{
   const char *seconds = getenv("FAST_CLOCK_SECONDS");

   /* here because dlsym() is not safe in a signal handler, select() is */
   find_select();

   if (!seconds || atoll(seconds) <= 0)
      return;

   limit = duration(atoll(seconds), 0);
   done_path = getenv("FAST_CLOCK_DONE");
   start[0] = real_clock(CLOCK_REALTIME);
   start[1] = real_clock(CLOCK_MONOTONIC);
   start[2] = real_clock(CLOCK_MONOTONIC_RAW);
   start[3] = real_clock(CLOCK_BOOTTIME);
   pthread_atfork(NULL, NULL, after_fork);
   __atomic_store_n(&state, FAST, __ATOMIC_RELEASE);
}

int clock_gettime(clockid_t id, struct timespec *ts)
{
   int index = clock_index(id);
   int64_t ns;

   if (__atomic_load_n(&state, __ATOMIC_ACQUIRE) == REAL_SPEED || index < 0)
      return syscall(SYS_clock_gettime, id, ts);

   /* loop that waits by reading the clock has to end */
   if (is_fast())
      move_forward(1000);

   ns = start[index];
   if (__atomic_load_n(&state, __ATOMIC_ACQUIRE) == FINISHED)
      ns += real_clock(CLOCK_MONOTONIC) - finished;
   ns += __atomic_load_n(&forward, __ATOMIC_RELAXED);

   ts->tv_sec = ns / SECOND;
   ts->tv_nsec = ns % SECOND;
   return 0;
}

int gettimeofday(struct timeval *restrict tv, void *restrict zone)
{
   struct timespec ts;

   (void)zone;
   clock_gettime(CLOCK_REALTIME, &ts);
   tv->tv_sec = ts.tv_sec;
   tv->tv_usec = ts.tv_nsec / 1000;
   return 0;
}

time_t time(time_t *result)
{
   struct timespec ts;

   clock_gettime(CLOCK_REALTIME, &ts);
   if (result)
      *result = ts.tv_sec;
   return ts.tv_sec;
}

int nanosleep(const struct timespec *wanted, struct timespec *left)
{
   /* kernel returns the error for bad time */
   if (!is_fast() || !wanted || wanted->tv_sec < 0 || wanted->tv_nsec < 0 || wanted->tv_nsec >= SECOND)
      return syscall(SYS_nanosleep, wanted, left);

   move_forward(duration(wanted->tv_sec, wanted->tv_nsec));
   return 0;
}

int usleep(useconds_t us)
{
   struct timespec ts = { us / 1000000, us % 1000000 * 1000 };

   return nanosleep(&ts, NULL);
}

unsigned int sleep(unsigned int seconds)
{
   struct timespec ts = { seconds < INT32_MAX ? seconds : INT32_MAX, 0 };   /* time_t can be 32-bit */

   nanosleep(&ts, NULL);
   return 0;
}

int select(int count, fd_set *restrict readable, fd_set *restrict writable, fd_set *restrict failed, struct timeval *restrict timeout)
{
   select_t real_select = __atomic_load_n(&next_select, __ATOMIC_RELAXED);
   struct timeval now = { 0, 0 };
   int ready;

   /* other libraries can call this before our constructor is run */
   if (!real_select)
      real_select = find_select();

   if (!timeout || timeout->tv_sec < 0 || timeout->tv_usec < 0 || !is_fast())
      return real_select(count, readable, writable, failed, timeout);

   ready = real_select(count, readable, writable, failed, &now);
   if (ready == 0)
   {
      int64_t ns = duration(timeout->tv_sec, 0) + duration(timeout->tv_usec / 1000000, timeout->tv_usec % 1000000 * 1000);

      move_forward(ns < MAX_SECONDS * SECOND ? ns : MAX_SECONDS * SECOND);
      *timeout = now;
   }
   return ready;
}
