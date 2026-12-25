#!/usr/bin/env python3
"""Tests for hlds_compare.py, run with: python3 -m unittest discover tools"""

import contextlib
import io
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from unittest import mock

import hlds_compare

STATS = ('stats: skill=1 alive=50.0 dist=%d nowpt=1.5 enemy=10.0 ladder=0.0 water=0.0 navto=1 stuck=0 items=2 '
         'jumps=0 jumpfail=0 combatjumps=0 lifts=%d liftfail=0 teleports=0 teleportfail=0 drops=0 dropfail=0 '
         'runjumps=0 runjumpfail=0')


def line(second, text):
    return 'L 12/23/2026 - 17:%02d:%02d: %s\n' % (second // 60, second % 60, text)


def player(second, number, action):
    return line(second, '"bot%d<%d><BOT><%d>" %s' % (number, number, number, action))


def server_log(kills=1, stats=True, finished=True):
    """Two bots, 30 + 60 seconds."""
    text = '[jk_botti] JK_Botti: plugin attaching\n'
    text += player(0, 1, 'entered the game') + player(30, 2, 'entered the game')
    for i in range(kills):
        text += player(35 + i, 1, 'killed "bot2<2><BOT><2>" with "shotgun"')
    text += player(40, 2, 'committed suicide with "worldspawn" (world)')
    text += player(60, 2, 'say "[TRACE] %s"' % (STATS % (1000, 0))) if stats else ''
    text += player(60, 2, 'disconnected')
    text += player(60, 1, 'say "[TRACE] %s"' % (STATS % (2000, 1))) if stats else ''
    return text + (line(60, 'Server shutdown') if finished else '')


class ParseTest(unittest.TestCase):
    def test_counts(self):
        result = hlds_compare.parse_log(server_log(kills=2).splitlines(True))
        self.assertTrue(result.started and result.finished)
        self.assertEqual(result.bot_seconds, 90)
        self.assertEqual(result.log['kills'], 2)
        self.assertEqual(result.weapons, {'shotgun': 2})
        self.assertEqual(result.suicides, {'worldspawn': 1})
        self.assertEqual(result.stats['dist'], 3000)
        self.assertEqual(result.rate('log', 'kills'), 80)
        self.assertEqual(result.rate('stats', 'lifts'), 40)

    def test_statistics_of_plugin(self):
        with open(os.path.join(hlds_compare.REPOSITORY, 'bot_stats.cpp')) as file:
            source = file.read()
        for _, kind, key in hlds_compare.METRICS:
            if kind == 'stats':
                self.assertRegex(source, r'[ "]%s=%%' % key)
                self.assertIn(' %s=' % key, STATS)

    def test_version_without_stats(self):
        result = hlds_compare.parse_log(server_log(stats=False).splitlines(True))
        self.assertIsNone(result.rate('stats', 'dist'))
        self.assertEqual(result.rate('log', 'suicides'), 40)

    def test_repeated_timeouts(self):
        text = player(0, 1, 'entered the game')
        for second in (5, 5, 5, 6, 7, 12):
            text += player(second, 1, 'say "[TRACE] nav timeout: wpt=1 goal=2"')
        text += player(5, 2, 'say "[TRACE] nav timeout: wpt=3 goal=-1"')
        self.assertEqual(hlds_compare.parse_log(text.splitlines(True)).log['nav_timeouts'], 3)

    def test_chat_is_ignored(self):
        text = player(0, 1, 'entered the game')
        text += player(1, 1, 'say "I killed "bot2<2><BOT><2>" with "shotgun""')
        text += player(1, 1, 'say_team "committed suicide with "gauss""')
        result = hlds_compare.parse_log(text.splitlines(True))
        self.assertEqual(sum(result.log.values()), 0)
        self.assertEqual(result.stats, {})

    def test_weapon_names(self):
        text = player(1, 1, 'killed "bot2<2><BOT><2>" with "gauss" (headshot)')
        text += player(1, 1, 'killed "with "x"<2><BOT><2>" with "crowbar"')
        text += player(1, 1, 'killed "bot2<2><BOT><2>"')
        text += player(1, 1, 'committed suicide with "world" (fell with style)')
        text += player(1, 1, 'committed suicide')
        result = hlds_compare.parse_log(text.splitlines(True))
        self.assertEqual(result.weapons, {'gauss': 1, 'crowbar': 1, 'unknown': 1})
        self.assertEqual(result.suicides, {'world': 1, 'unknown': 1})

    def test_load_error(self):
        result = hlds_compare.parse_log(["FATAL ERROR (shutting down): Mod_LoadModel: a.mdl not found\n", 'FATAL ERROR 2\n'])
        self.assertFalse(result.started)
        self.assertEqual(result.error, 'FATAL ERROR (shutting down): Mod_LoadModel: a.mdl not found')
        self.assertIsNone(result.rate('log', 'kills'))
        self.assertEqual(hlds_compare.parse_log(["map change failed: 'x' not found on server.\n"]).error,
                         "map change failed: 'x' not found on server.")


class ValueTest(unittest.TestCase):
    def test_mean(self):
        value = hlds_compare.mean_of([1, 2, 3])
        self.assertEqual(value.mean, 2)
        self.assertAlmostEqual(value.error, 0.57735, 4)
        self.assertEqual(value.freedom, 2)
        self.assertIsNone(hlds_compare.mean_of([5]).error)

    def test_maps_have_same_weight(self):
        value = hlds_compare.combine_maps([hlds_compare.Value(10, 3, 4), hlds_compare.Value(20, 4, 4)])
        self.assertEqual(value.mean, 15)
        self.assertAlmostEqual(value.error, 2.5)
        self.assertAlmostEqual(value.freedom, 25 ** 2 / (81 / 4 + 256 / 4))
        self.assertIsNone(hlds_compare.combine_maps([None, value]))
        self.assertIsNone(hlds_compare.combine_maps([hlds_compare.mean_of([5]), value]).error)

    def test_change(self):
        change = hlds_compare.format_change
        value = hlds_compare.Value
        self.assertEqual(change(value(10, 1, 20), value(20, 1, 20)), '+10.0 *')
        self.assertEqual(change(value(10, 1, 20), value(9, 1, 20)), '-1.0')
        # same difference and error, but only two servers
        self.assertEqual(change(value(10, 1, 1), value(14, 1, 1)), '+4.0')
        self.assertEqual(change(value(10, 1, 20), value(14, 1, 20)), '+4.0 *')
        self.assertEqual(change(value(0, 0, 1), value(5, 0, 1)), '+5.0')
        self.assertEqual(change(value(10, None, 0), value(20, 1, 20)), '+10.0')
        self.assertEqual(change(None, value(20, 1, 20)), '')

    def test_format(self):
        self.assertEqual(hlds_compare.format_value(None), '-')
        self.assertEqual(hlds_compare.format_value(hlds_compare.Value(12.34, 1.26, 3)), '12.3 +- 1.3')
        self.assertEqual(hlds_compare.format_value(hlds_compare.Value(12345.6, 100.2, 3)), '12346 +- 100')
        self.assertEqual(hlds_compare.format_value(hlds_compare.Value(5, None, 0)), '5.0')


class ReportTest(unittest.TestCase):
    def results(self, logs):
        return [hlds_compare.parse_log(log.splitlines(True)) for log in logs]

    def test_failed_map_is_left_out_of_total(self):
        good, bad = self.results([server_log()] * 2), self.results(['FATAL ERROR: x\n'] * 2)
        results = {'old': {'a': good, 'b': good, 'c': good}, 'new': {'a': good, 'b': good, 'c': bad}}
        report = hlds_compare.format_report(['old', 'new'], ['a', 'b', 'c'], results)
        total = report[report.index('all maps'):]
        self.assertRegex(total, r'kills +40\.0 \+- 0\.0 +40\.0 \+- 0\.0 +\+0\.0\n')
        self.assertNotIn('jumps', total)
        self.assertIn('old: 6 servers, 0.1 bot-hours\n  kills: shotgun 6\n  suicides: worldspawn 6', report)
        problems = hlds_compare.find_problems(['old', 'new'], ['a', 'b', 'c'], results)
        self.assertEqual(problems, ['new c server 1: no bots joined. FATAL ERROR: x',
                                    'new c server 2: no bots joined. FATAL ERROR: x'])

    def test_crash(self):
        results = {'x': {'a': self.results([server_log(finished=False)])}}
        self.assertEqual(hlds_compare.find_problems(['x'], ['a'], results), ['x a server 1: crashed or did not stop.'])

    def test_crashed_server_is_not_in_rates(self):
        crashed = server_log(kills=20, finished=False)
        results = {'x': {'a': self.results([server_log(), server_log(), crashed])}, 'y': {'a': self.results([crashed])}}
        self.assertEqual(hlds_compare.summarize(results['x']['a'], 'log', 'kills').mean, 40)
        self.assertEqual(hlds_compare.summarize(results['x']['a'], 'log', 'kills').freedom, 1)
        self.assertIsNone(hlds_compare.summarize(results['y']['a'], 'stats', 'dist'))
        report = hlds_compare.format_report(['x', 'y'], ['a'], results)
        self.assertIn('x: 2 of 3 servers, 0.1 bot-hours\n  kills: shotgun 2\n', report)
        self.assertIn('y: 0 of 1 servers, 0.0 bot-hours\n  kills: none\n', report)

    def test_server_without_map_is_not_used(self):
        results = {'x': {'a': self.results([server_log(), line(0, 'Server shutdown')])}}
        self.assertIn('x: 1 of 2 servers, ', hlds_compare.format_report(['x'], ['a'], results))


# Writes the log until asked to quit. Map 'crash' ends early, 'stuck' does not stop, 'leak' leaves a child running.
# Maps 'hang' and 'slow' do not get to the end of time with --fast, and 'hang' does not stop either.
FAKE_HLDS = '''#!/bin/sh
for map; do :; done
echo "$PWD" >> valve/addons/jk_botti/directory
echo x > new_file
echo 70 > steam_appid.txt
echo x >> valve/server.cfg
test -e valve/maps/$map.bsp || { echo "map change failed: '$map' not found on server."; read -r line; exit 0; }
cat valve/log_$(cat valve/addons/jk_botti/compare.so).txt
test -z "$FAST_CLOCK_DONE" || test $map = hang || test $map = slow || echo "$LD_PRELOAD $FAST_CLOCK_SECONDS" > "$FAST_CLOCK_DONE"
test $map = crash && kill -SEGV $$
if test $map = leak; then sleep 100 & echo $! > ../../child; exit 0; fi
if test $map = stuck || test $map = hang; then sleep 100 & echo $! > ../../child; wait; fi
read -r line
echo "L 12/23/2026 - 17:01:00: Server shutdown"
'''


class RunTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.directory)
        self.hlds = os.path.join(self.directory, 'hlds')
        self.output = os.path.join(self.directory, 'output')
        for name in ('maps', 'logs', 'addons/metamod', 'addons/jk_botti/waypoints'):
            os.makedirs(os.path.join(self.hlds, 'valve', name))
        for name in ('good', 'crash', 'stuck', 'leak', 'hang', 'slow'):
            self.write('valve/maps/%s.bsp' % name, '')
        self.write('valve/addons/jk_botti/jk_botti.cfg', 'own config')
        self.write('valve/addons/jk_botti/waypoints/good.wpt', 'installed')
        self.write('valve/qconsole.log', 'own log')
        self.write('valve/server.cfg', 'own server config')
        self.write('steam_appid.txt', 'own')
        self.write('valve/log_old.txt', server_log(kills=1, stats=False, finished=False))
        self.write('valve/log_new.txt', server_log(kills=3, finished=False))
        self.write('hlds_linux', FAKE_HLDS)
        os.chmod(os.path.join(self.hlds, 'hlds_linux'), 0o755)

    def write(self, name, text):
        with open(os.path.join(self.hlds, name), 'w') as file:
            file.write(text)

    def files(self):
        content = {}
        for path, _, names in os.walk(self.hlds):
            for name in names:
                with open(os.path.join(path, name)) as file:
                    content[os.path.join(path, name)] = file.read()
        return content

    def run_tool(self, *arguments):
        def export(_git, ref, directory):
            os.makedirs(os.path.join(directory, 'addons', 'jk_botti', 'waypoints'))
            for name in ('jk_botti_good.cfg', 'bot_names.txt'):
                with open(os.path.join(directory, 'addons', 'jk_botti', name), 'w') as file:
                    file.write(ref)

        def build(directory, _variant, _make_args, _log_path):
            path = os.path.join(directory, 'plugin')
            with open(path, 'w') as file:
                file.write(os.path.basename(directory))
            return path

        output = io.StringIO()
        with mock.patch.object(hlds_compare, 'export_version', export), \
                mock.patch.object(hlds_compare, 'build_version', build), \
                mock.patch.object(hlds_compare, 'QUIT_TIME', 1), contextlib.redirect_stdout(output):
            status = hlds_compare.main(['--hlds', self.hlds, '--time', '1', '--output', self.output] + list(arguments))
        return status, output.getvalue()

    def test_run(self):
        before = self.files()
        status, output = self.run_tool('--maps', 'good', '--servers', '2', '--jobs', '3', 'old=v1', 'new=.')
        self.assertEqual(status, 0, output)
        self.assertRegex(output, r'kills +40\.0 \+- 0\.0 +120\.0 \+- 0\.0 +\+80\.0')
        self.assertRegex(output, r'distance +- +120000 \+- 0\n')
        self.assertNotIn('Problems', output)
        self.assertEqual(self.files(), before)
        self.assertEqual(sorted(os.listdir(self.output)),
                         ['new.good.1.log', 'new.good.2.log', 'old.good.1.log', 'old.good.2.log', 'run.json'])

        report = io.StringIO()
        with contextlib.redirect_stdout(report):
            self.assertEqual(hlds_compare.main(['--report', self.output]), 0)
        self.assertTrue(output.endswith(report.getvalue()))

    def test_fast(self):
        with mock.patch.object(hlds_compare, 'build_fast_clock'), mock.patch.dict(os.environ, LD_PRELOAD='libc.so.6'):
            begin = time.monotonic()
            status, output = self.run_tool('--maps', 'good', '--servers', '2', '--fast', '--time', '1000', '--keep', 'old=v1')
        self.assertEqual(status, 0, output)
        self.assertLess(time.monotonic() - begin, 60)
        with open(os.path.join(self.output, 'work', 'old.good.2', 'fast_clock_done')) as file:
            self.assertEqual(file.read(), os.path.join(self.output, 'work', 'fast_clock.so') + ' libc.so.6 1000\n')

    def test_fast_server_that_does_not_get_ready(self):
        with mock.patch.object(hlds_compare, 'build_fast_clock'), mock.patch.object(hlds_compare, 'START_TIME', 1):
            begin = time.monotonic()
            status, output = self.run_tool('--maps', 'good,hang,slow', '--servers', '1', '--jobs', '3', '--fast',
                                           '--time', '60', 'old=v1')
        self.assertLess(time.monotonic() - begin, 45)
        self.assertEqual(status, 1)
        self.assertIn('Problems:\n  old hang server 1: crashed or did not stop.\n', output)
        self.assertTrue(output.endswith('whole --time:\n  old slow server 1\n'), output)
        self.assert_child_is_stopped()

    def test_problems(self):
        before = self.files()
        status, output = self.run_tool('--maps', 'good,crash,stuck,none', '--servers', '1', 'old=v1')
        self.assertEqual(status, 1)
        self.assertIn('old crash server 1: crashed or did not stop.', output)
        self.assertIn('old stuck server 1: crashed or did not stop.', output)
        self.assertIn("old none server 1: no bots joined. map change failed: 'none' not found on server.", output)
        self.assertNotIn('old good server', output)
        self.assert_child_is_stopped()
        self.assertEqual(self.files(), before)

    def test_child_of_ended_server_is_stopped(self):
        status, _ = self.run_tool('--maps', 'leak', '--servers', '1', 'old=v1')
        self.assertEqual(status, 1)
        self.assert_child_is_stopped()

    def assert_child_is_stopped(self):
        with open(os.path.join(self.output, 'child')) as file:
            state = '/proc/%s/stat' % file.read().strip()
        for _ in range(50):
            try:
                with open(state) as file:
                    if ' Z ' in file.read():
                        return
            # the read fails when the process ends after the open
            except (FileNotFoundError, ProcessLookupError):
                return
            time.sleep(0.1)
        self.fail('server is still running')

    def test_child_ends_during_check(self):
        for ends_before_open in (True, False):
            with self.subTest(ends_before_open=ends_before_open), subprocess.Popen(['sleep', '60']) as child:
                os.makedirs(self.output, exist_ok=True)
                with open(os.path.join(self.output, 'child'), 'w') as file:
                    file.write(str(child.pid))

                def end_child():
                    child.kill()
                    child.wait()

                def open_and_end(path):
                    if not path.startswith('/proc/'):
                        return io.open(path)
                    if ends_before_open:
                        end_child()
                    file = io.open(path)
                    end_child()
                    return file

                with mock.patch.object(sys.modules[__name__], 'open', open_and_end, create=True):
                    self.assert_child_is_stopped()

    def test_interrupted(self):
        sleep = time.sleep

        def interrupt(seconds):
            sleep(seconds)
            if os.path.exists(os.path.join(self.output, 'child')) and \
                    os.path.getsize(os.path.join(self.output, 'child')):
                raise KeyboardInterrupt

        with mock.patch.object(hlds_compare.time, 'sleep', interrupt):
            status, _ = self.run_tool('--maps', 'stuck', '--servers', '1', '--time', '50', 'old=v1')
        self.assertEqual(status, 1)
        self.assert_child_is_stopped()
        self.assertFalse(os.path.exists(os.path.join(self.output, 'work')))

    def test_waypoints(self):
        directory = os.path.join(self.directory, 'own')
        os.makedirs(directory)
        arguments = ('--maps', 'good', '--servers', '1', '--keep', '--waypoints', directory, 'old=v1')
        with self.assertRaisesRegex(SystemExit, 'good.wpt not found in'):
            self.run_tool(*arguments)
        with open(os.path.join(directory, 'good.wpt'), 'w') as file:
            file.write('own')
        self.run_tool(*arguments)
        path = os.path.join(self.output, 'work', 'old.good.1', 'valve', 'addons', 'jk_botti', 'waypoints', 'good.wpt')
        with open(path) as file:
            self.assertEqual(file.read(), 'own')

    def test_server_files(self):
        with open(os.path.join(self.directory, 'extra.cfg'), 'w') as file:
            file.write('botthinkfps 20\n')
        self.run_tool('--maps', 'good', '--servers', '1', '--bots', '3', '--skills', '2,4', '--keep',
                      '--config', os.path.join(self.directory, 'extra.cfg'), 'old=v1')
        server = os.path.join(self.output, 'work', 'old.good.1')
        botti = os.path.join(server, 'valve', 'addons', 'jk_botti')
        self.assertEqual(sorted(os.listdir(botti)),
                         ['bot_names.txt', 'compare.ini', 'compare.so', 'directory', 'jk_botti.cfg', 'waypoints'])
        with open(os.path.join(botti, 'jk_botti.cfg')) as file:
            config = file.read()
        self.assertIn('addbot "" "" 2\naddbot "" "" 4\naddbot "" "" 2\nmin_bots 3\nmax_bots 3\nbotthinkfps 20\n', config)
        with open(os.path.join(botti, 'waypoints', 'good.wpt')) as file:
            self.assertEqual(file.read(), 'installed')
        self.assertTrue(os.path.islink(os.path.join(server, 'valve', 'maps')))
        self.assertFalse(os.path.lexists(os.path.join(server, 'valve', 'qconsole.log')))
        self.assertFalse(os.path.lexists(os.path.join(server, 'valve', 'logs')))

    def test_arguments(self):
        for arguments in (['--hlds', self.hlds, 'x'], ['--maps', 'a', '--hlds', self.hlds],
                          ['--maps', 'a', '--hlds', self.hlds, '--servers', '0', 'x'],
                          ['--maps', 'a', '--hlds', self.hlds, '--bots', '33', 'x'],
                          ['--maps', 'a,', '--hlds', self.hlds, 'x'],
                          ['--maps', 'a,a', '--hlds', self.hlds, 'x'],
                          ['--maps', 'a', '--hlds', self.hlds, '--skills', '1,6', 'x']):
            with self.assertRaises(SystemExit), contextlib.redirect_stderr(io.StringIO()):
                hlds_compare.main(arguments)
        with self.assertRaisesRegex(SystemExit, 'different names'):
            hlds_compare.main(['--maps', 'a', '--hlds', self.hlds, 'a/b', 'a.b'])
        for version in ('=master', 'x='):
            with self.assertRaisesRegex(SystemExit, 'is empty'):
                hlds_compare.main(['--maps', 'a', '--hlds', self.hlds, version])
        with self.assertRaisesRegex(SystemExit, 'not found in'):
            hlds_compare.main(['--maps', 'a', '--hlds', self.directory, 'x'])
        self.assertEqual(hlds_compare.parse_version('.'), ('working-tree', '.'))
        self.assertEqual(hlds_compare.parse_version('base=origin/master'), ('base', 'origin/master'))


# Repository with files a (changed) and b (deleted), and a version 'v1'
FAKE_GIT = '''#!/bin/sh
case "$1 $2" in
   "archive v1") cd version && exec tar -c . ;;
   "archive broken") printf %1000s x; exit 141 ;;   # stopped by SIGPIPE
   "ls-files -coz") printf 'a\\0b\\0sub/c\\0' ;;
   *) exit 128 ;;
esac
'''


CLOCK_USER = r'''
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static double start;

static double monotonic(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static double today(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec / 1e6; }

static void *worker(void *seen)
{
   usleep(300000);
   *(double *)seen = monotonic() - start;
   return NULL;
}

int main(int argc, char **argv)
{
   double start_today = today(), seen, used;
   struct timeval timeout = { 0, 200000 }, long_timeout = { 1000, 0 }, bad_timeout = { -1, 0 };
   struct timespec ts = { 0, 100000000 }, bad = { 0, -1 };
   time_t seconds = time(NULL);
   int fds[2], failed;
   fd_set set;
   pthread_t thread;

   (void)argc;
   start = monotonic();
   for (int i = 0; i < 100; i++)
      usleep(1000);
   select(0, NULL, NULL, NULL, &timeout);
   sleep(atoi(argv[1]));
   used = monotonic();
   while (monotonic() < used + 0.1);
   printf("%.1f %.1f %d", monotonic() - start, today() - start_today, time(NULL) - seconds >= atoi(argv[1]));
   nanosleep(&ts, NULL);
   printf(" %.1f %d\n", monotonic() - start, (int)timeout.tv_usec);

   used = monotonic();
   errno = 0;
   failed = nanosleep(&bad, NULL) == -1 && errno == EINVAL;
   errno = 0;
   failed += select(0, NULL, NULL, NULL, &bad_timeout) == -1 && errno == EINVAL;
   if (pipe(fds) || write(fds[1], "x", 1) != 1)
      return 1;
   FD_ZERO(&set);
   FD_SET(fds[0], &set);
   printf("%d %d", failed, select(fds[0] + 1, &set, NULL, NULL, &long_timeout));
   used = monotonic() - used;
   printf(" %d\n", used >= 0 && used < 1);

   pthread_create(&thread, NULL, worker, &seen);
   pthread_join(thread, NULL);
   printf("%.1f\n", seen);
   return 0;
}
'''


# Prints how much the clock moved in one test, and result of the test. Has syscall() and dlsym() for the library.
CLOCK_EDGES = r'''
#define _GNU_SOURCE
#include <dlfcn.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int symbols_searched, interrupt;
static double in_handler;

static double seconds(clockid_t id) { struct timespec t; clock_gettime(id, &t); return t.tv_sec + t.tv_nsec / 1e9; }

long syscall(long number, ...)
{
   static long (*next)(long, ...);
   struct timespec *ts;
   long id, result;
   va_list list;

   /* library uses at most two arguments */
   va_start(list, number);
   id = va_arg(list, long);
   ts = va_arg(list, struct timespec *);
   va_end(list);
   if (!next)
      next = (long (*)(long, ...))dlvsym(RTLD_NEXT, "syscall", sizeof(long) == 8 ? "GLIBC_2.2.5" : "GLIBC_2.0");
   if (number == SYS_clock_gettime && (id == CLOCK_MONOTONIC_RAW || id == CLOCK_BOOTTIME))
   {
      result = next(number, CLOCK_MONOTONIC, ts);
      ts->tv_sec += id == CLOCK_BOOTTIME ? 2000 : 1000;
   }
   else
      result = next(number, id, ts);
   if (number == SYS_clock_gettime && interrupt)
   {
      interrupt = 0;
      raise(SIGALRM);
   }
   return result;
}

static int no_select(int count, fd_set *r, fd_set *w, fd_set *f, struct timeval *t)
{
   (void)count, (void)r, (void)w, (void)f, (void)t;
   return 0;
}

void *dlsym(void *restrict handle, const char *restrict name)
{
   (void)handle, (void)name;
   symbols_searched++;
   return (void *)no_select;
}

static void handler(int number)
{
   (void)number;
   sleep(100);
   in_handler = seconds(CLOCK_MONOTONIC);
}

static void *fork_in_thread(void *moved)
{
   double start = seconds(CLOCK_MONOTONIC);
   int status;
   pid_t child = fork();

   if (child == 0)
   {
      sleep(2);
      _exit(seconds(CLOCK_MONOTONIC) - start + 0.5);
   }
   waitpid(child, &status, 0);
   *(int *)moved = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
   return NULL;
}

int main(int argc, char **argv)
{
   double start = seconds(CLOCK_MONOTONIC);
   struct timespec longest = { LONG_MAX, 0 };
   struct timeval longest_timeout = { LONG_MAX, LONG_MAX };
   int result = 0;
   pthread_t thread;

   (void)argc;
   if (!strcmp(argv[1], "limit"))
      sleep(100);
   else if (!strcmp(argv[1], "nanosleep"))
      nanosleep(&longest, NULL);
   else if (!strcmp(argv[1], "sleep"))
      sleep(UINT_MAX);
   else if (!strcmp(argv[1], "select"))
   {
      result = symbols_searched;
      select(0, NULL, NULL, NULL, &longest_timeout);
      result = symbols_searched - result;
   }
   else if (!strcmp(argv[1], "clocks"))
      result = seconds(CLOCK_MONOTONIC_RAW) - start > 999 && seconds(CLOCK_BOOTTIME) - start > 1999;
   else if (!strcmp(argv[1], "signal"))
   {
      signal(SIGALRM, handler);
      interrupt = 1;
      sleep(10);
      result = in_handler > start && seconds(CLOCK_MONOTONIC) >= in_handler;
   }
   else if (!strcmp(argv[1], "fork"))
   {
      pthread_create(&thread, NULL, fork_in_thread, &result);
      pthread_join(thread, NULL);
   }
   printf("%.0f %d\n", seconds(CLOCK_MONOTONIC) - start, result);
   return 0;
}
'''


class FastClockTests:
    compiler = None

    def setUp(self):
        self.directory = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.directory)
        self.library = os.path.join(self.directory, 'fast_clock.so')
        self.program = os.path.join(self.directory, 'program')
        self.done = os.path.join(self.directory, 'done')
        with mock.patch.object(hlds_compare.shutil, 'which', return_value=None), \
                mock.patch.object(hlds_compare, 'COMPILER_32BIT', [self.compiler, '-Wall', '-Wextra', '-Werror']):
            hlds_compare.build_fast_clock(self.library)
        self.build_program(CLOCK_USER)

    def build_program(self, source):
        with open(self.program + '.c', 'w') as file:
            file.write(source)
        subprocess.run([self.compiler, '-rdynamic', '-o', self.program, self.program + '.c', '-pthread', '-ldl'], check=True)

    def run_program(self, seconds, **environment):
        begin = time.monotonic()
        output = subprocess.run([self.program, str(seconds)], stdout=subprocess.PIPE, check=True, universal_newlines=True, timeout=20,
                                env=dict(os.environ, LD_PRELOAD=self.library, FAST_CLOCK_DONE=self.done, **environment)).stdout
        return output.splitlines(), time.monotonic() - begin

    def test_does_not_wait(self):
        (clock, calls, worker), real_time = self.run_program(3600, FAST_CLOCK_SECONDS='10000')
        self.assertEqual(clock, '3600.4 3600.4 1 3600.5 0')
        self.assertEqual(calls, '2 1 1')
        # sleep of the other thread does not move the clock, but takes time
        self.assertEqual(worker, '3600.5')
        self.assertGreater(real_time, 0.3)
        self.assertLess(real_time, 5)
        self.assertFalse(os.path.exists(self.done))

    def test_not_used_with_bad_limit(self):
        for seconds in ('-1', '0', 'x', ''):
            (clock, _, _), real_time = self.run_program(0, FAST_CLOCK_SECONDS=seconds)
            self.assertRegex(clock, r'^\d\.\d \d\.\d 1 \d\.\d 0$')
            self.assertGreater(real_time, 0.7)
            self.assertFalse(os.path.exists(self.done))

    def test_normal_speed_after_limit(self):
        (clock, calls, worker), real_time = self.run_program(3600, FAST_CLOCK_SECONDS='3600')
        self.assertRegex(clock, r'^3600\.\d 3600\.\d 1 3600\.\d 0$')
        self.assertEqual(calls, '2 1 1')
        self.assertGreater(float(worker), 3600.75)
        self.assertGreater(real_time, 0.5)
        self.assertTrue(os.path.exists(self.done))

    def test_not_used_without_limit(self):
        (clock, calls, _), real_time = self.run_program(0)
        self.assertRegex(clock, r'^\d\.\d \d\.\d 1 \d\.\d 0$')
        self.assertEqual(calls, '2 1 1')
        self.assertGreater(real_time, 0.8)
        self.assertFalse(os.path.exists(self.done))

    def run_edge(self, name, seconds):
        self.build_program(CLOCK_EDGES)
        (result,), real_time = self.run_program(name, FAST_CLOCK_SECONDS=seconds)
        self.assertLess(real_time, 5)
        return [int(value) for value in result.split()]

    def test_very_long_times(self):
        self.assertEqual(self.run_edge('limit', '10000000000'), [100, 0])
        self.assertFalse(os.path.exists(self.done))
        for name in ('nanosleep', 'sleep', 'select'):
            with self.subTest(name):
                self.assertEqual(self.run_edge(name, '1000')[0], 100000000)

    def test_select_does_not_search_symbols(self):
        self.assertEqual(self.run_edge('select', '1000')[1], 0)

    def test_clocks_keep_their_difference(self):
        self.assertEqual(self.run_edge('clocks', '1000'), [0, 1])

    def test_signal_at_limit(self):
        self.assertEqual(self.run_edge('signal', '10'), [110, 1])

    def test_fork_in_other_thread(self):
        self.assertEqual(self.run_edge('fork', '1000'), [0, 2])


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class NativeFastClockTest(FastClockTests, unittest.TestCase):
    compiler = 'gcc'


@unittest.skipUnless(shutil.which('i686-linux-gnu-gcc'), 'needs i686-linux-gnu-gcc')
class ServerFastClockTest(FastClockTests, unittest.TestCase):
    compiler = 'i686-linux-gnu-gcc'


class FastClockBuildTest(unittest.TestCase):
    def test_build_fails(self):
        for compiler in ('false', 'no-such-compiler'):
            with mock.patch.object(hlds_compare.shutil, 'which', return_value=None), \
                    mock.patch.object(hlds_compare, 'COMPILER_32BIT', [compiler]):
                with self.assertRaisesRegex(SystemExit, 'cannot build'):
                    hlds_compare.build_fast_clock('unused.so')


class BuildTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.directory)
        self.source = os.path.join(self.directory, 'source')
        self.target = os.path.join(self.directory, 'target')
        for name, text in (('a', 'new'), ('sub/c', 'c'), ('version/a', 'old'), ('version/b', 'b'), ('git', FAKE_GIT)):
            path = os.path.join(self.source, name)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'w') as file:
                file.write(text)
        self.git = [os.path.join(self.source, 'git')]
        os.chmod(self.git[0], 0o755)

    def export(self, ref):
        with mock.patch.object(hlds_compare, 'REPOSITORY', self.source):
            hlds_compare.export_version(self.git, ref, self.target)
        content = {}
        for path, _, names in os.walk(self.target):
            for name in names:
                with open(os.path.join(path, name)) as file:
                    content[os.path.relpath(os.path.join(path, name), self.target)] = file.read()
        return content

    def test_export(self):
        self.assertEqual(self.export('v1'), {'a': 'old', 'b': 'b'})

    def test_export_working_tree(self):
        self.assertEqual(self.export('.'), {'a': 'new', 'sub/c': 'c'})

    def test_export_unknown_version(self):
        with self.assertRaisesRegex(SystemExit, 'cannot export version nothing'):
            self.export('nothing')

    def test_export_broken_archive(self):
        with self.assertRaisesRegex(SystemExit, 'cannot unpack version broken: tar: '):
            self.export('broken')

    def test_export_without_tar(self):
        processes = []
        popen = subprocess.Popen

        def start(command, **arguments):
            if command[0] == 'tar':
                raise FileNotFoundError('tar')
            processes.append(popen(command, **arguments))
            return processes[-1]

        with mock.patch.object(hlds_compare.subprocess, 'Popen', start), self.assertRaises(FileNotFoundError):
            self.export('v1')
        self.assertIsNotNone(processes[0].returncode)

    def test_build(self):
        log = os.path.join(self.directory, 'log')
        with open(os.path.join(self.source, 'Makefile'), 'w') as file:
            file.write('_build:\n\techo $(CXX) > jk_botti_mm_$(VARIANT)_i386.so\n')
        with mock.patch.object(os, 'cpu_count', lambda: None):
            plugin = hlds_compare.build_version(self.source, 'sse3', 'CXX="g++ -m32"', log)
        with open(plugin) as file:
            self.assertEqual(file.read(), 'g++ -m32\n')
        with self.assertRaisesRegex(SystemExit, 'build failed, see'):
            hlds_compare.build_version(os.path.join(self.source, 'sub'), 'sse3', '', log)


if __name__ == '__main__':
    unittest.main()
