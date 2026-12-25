#!/usr/bin/env python3
"""
Compare versions of jk_botti by running bot-only matches on headless HLDS.

Builds each version, runs several servers per version and map for a fixed time,
and prints what bots did per bot-hour. Results of single servers vary a lot, so
the spread between servers is printed too.

HLDS installation is not modified. Each server runs in its own temporary
directory, which has copies of small files, links to the rest and own files of
jk_botti.

Usage:
    hlds_compare.py --hlds DIR --maps crossfire,stalkyard master .
    hlds_compare.py --report DIR

Version is anything that git understands, or '.' for the working tree. The
others are compared to the first one. Use 'name=version' to select the name that
is printed. Metamod has to be installed in HLDS. Linux only.

With --fast servers do not wait for the clock, and --time is in seconds of the
game. Starting takes about a second, after that game runs over 100 times faster
on a free processor. Server that is less than 5 times faster than the clock can be
stopped before --time. --binary has to be the server itself, not a script that runs
other programs before it. Bots get stuck more in long games, so use the same time
when results are compared.
"""

import argparse
import collections
import datetime
import json
import math
import os
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time

REPOSITORY = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CROSS_COMPILER = 'i686-linux-gnu-'
COMPILER_32BIT = ['gcc', '-m32']
FAST_CLOCK = os.path.join(REPOSITORY, 'tools', 'fast_clock.c')
START_TIME = 120  # seconds for --fast server to run without getting ready
FAST_SPEED = 5  # slowest --fast server that is waited for, game seconds in a second
QUIT_TIME = 15  # seconds for server to stop by itself
COPY_SIZE = 1024 * 1024  # larger files are linked

# Name, source ('log' or 'stats'), key. Statistics are written by the plugin at map end, older versions do not have them.
METRICS = [
    ('kills', 'log', 'kills'),
    ('suicides', 'log', 'suicides'),
    ('nav timeouts', 'log', 'nav_timeouts'),
    ('distance', 'stats', 'dist'),
    ('alive s', 'stats', 'alive'),
    ('no waypoint s', 'stats', 'nowpt'),
    ('enemy s', 'stats', 'enemy'),
    ('ladder s', 'stats', 'ladder'),
    ('water s', 'stats', 'water'),
    ('stuck', 'stats', 'stuck'),
    ('items', 'stats', 'items'),
    ('jumps', 'stats', 'jumps'),
    ('jumps failed', 'stats', 'jumpfail'),
    ('combat jumps', 'stats', 'combatjumps'),
    ('lifts', 'stats', 'lifts'),
    ('lifts failed', 'stats', 'liftfail'),
    ('teleports', 'stats', 'teleports'),
    ('teleports failed', 'stats', 'teleportfail'),
    ('drops', 'stats', 'drops'),
    ('drops failed', 'stats', 'dropfail'),
    ('normal jumps', 'stats', 'runjumps'),
    ('normal jumps failed', 'stats', 'runjumpfail'),
]

LOG_LINE = re.compile(r'^L (\d\d/\d\d/\d{4} - \d\d:\d\d:\d\d): (.*)$')
PLAYER_LINE = re.compile(r'^"(.*?)<(\d+)><[^<>]*><[^<>]*>" (.*)$')
WEAPON = re.compile(r'.* with "([^"]*)"')
LOAD_ERROR = re.compile(r'FATAL ERROR.*|map change failed.*|.*[Mm]od_LoadModel.*not found.*')


class Result:
    """What happened on one server."""

    def __init__(self):
        self.started = False
        self.finished = False
        self.error = ''
        self.bot_seconds = 0.0
        self.log = collections.Counter()
        self.stats = collections.Counter()
        self.has_stats = False
        self.weapons = collections.Counter()
        self.suicides = collections.Counter()

    def rate(self, source, key):
        """Count per bot-hour, None when not known."""
        if self.bot_seconds <= 0 or (source == 'stats' and not self.has_stats):
            return None
        return getattr(self, source)[key] * 3600.0 / self.bot_seconds


def weapon_of(action):
    match = WEAPON.match(action)
    return match.group(1) if match else 'unknown'


def parse_log(lines):
    """Read output of one server."""
    result = Result()
    joined = {}
    last_timeout = {}
    now = None

    for line in lines:
        match = LOG_LINE.match(line.rstrip('\r\n'))
        if not match:
            error = LOAD_ERROR.search(line)
            if error and not result.error:
                result.error = error.group(0).strip()
            continue

        now = datetime.datetime.strptime(match.group(1), '%m/%d/%Y - %H:%M:%S')
        text = match.group(2)

        # map failing to load leaves server running without players
        if text.startswith('Server shutdown'):
            result.finished = True

        match = PLAYER_LINE.match(text)
        if not match:
            continue

        player, action = match.group(2), match.group(3)

        # chat can have anything in it
        if action.startswith('say ') or action.startswith('say_team '):
            trace = re.match(r'say(?:_team)? "\[TRACE\] (.*)"', action)
            if trace and trace.group(1).startswith('nav timeout:'):
                # can repeat on every frame until bot finds a waypoint
                last = last_timeout.get(player)
                if last is None or (now - last).total_seconds() > 1:
                    result.log['nav_timeouts'] += 1
                last_timeout[player] = now
            elif trace and trace.group(1).startswith('stats: '):
                result.has_stats = True
                for key, value in re.findall(r'(\w+)=(-?[\d.]+)', trace.group(1)):
                    result.stats[key] += float(value)
        elif action.startswith('entered the game'):
            result.started = True
            joined.setdefault(player, now)
        elif action.startswith('disconnected'):
            if player in joined:
                result.bot_seconds += (now - joined.pop(player)).total_seconds()
        elif action.startswith('killed "'):
            result.log['kills'] += 1
            result.weapons[weapon_of(action)] += 1
        elif action.startswith('committed suicide'):
            result.log['suicides'] += 1
            result.suicides[weapon_of(action)] += 1

    for start in joined.values():
        result.bot_seconds += (now - start).total_seconds()

    return result


Value = collections.namedtuple('Value', 'mean error freedom')  # standard error and its degrees of freedom

# Limits of Student's t-distribution for 95 % confidence, by degrees of freedom
T_LIMITS = [(1, 12.71), (2, 4.30), (3, 3.18), (4, 2.78), (5, 2.57), (6, 2.45), (7, 2.36), (8, 2.31), (10, 2.23),
            (12, 2.18), (15, 2.13), (20, 2.09), (30, 2.04), (60, 2.00)]


def mean_of(values):
    """Mean of numbers, error is None when there is only one."""
    mean = sum(values) / len(values)
    if len(values) < 2:
        return Value(mean, None, 0)
    variance = sum((value - mean) ** 2 for value in values) / (len(values) - 1)
    return Value(mean, math.sqrt(variance / len(values)), len(values) - 1)


def combine(items, factors):
    """Sum of independent values multiplied with factors, by Welch-Satterthwaite equation."""
    if not items or any(item is None for item in items):
        return None
    mean = sum(item.mean * factor for item, factor in zip(items, factors))
    if any(item.error is None for item in items):
        return Value(mean, None, 0)
    variances = [(item.error * factor) ** 2 for item, factor in zip(items, factors)]
    total = sum(variances)
    parts = sum(variance ** 2 / item.freedom for variance, item in zip(variances, items) if variance > 0)
    return Value(mean, math.sqrt(total), total ** 2 / parts if parts > 0 else 0)


def combine_maps(items):
    """Mean over maps, each has the same weight."""
    return combine(items, [1.0 / len(items)] * len(items))


def is_significant(value):
    """Is it unlikely that value is really zero?"""
    if not value.error or value.freedom < 1:
        return False
    limit = [t for freedom, t in T_LIMITS if freedom <= value.freedom][-1]
    return abs(value.mean) > limit * value.error


def usable(results):
    """Crashed servers have run for different times and miss statistics."""
    return [result for result in results if result.started and result.finished]


def summarize(results, source, key):
    """Value for servers with the same version and map, None when not known."""
    values = [result.rate(source, key) for result in usable(results)]
    values = [value for value in values if value is not None]
    return mean_of(values) if values else None


def format_value(item):
    if item is None:
        return '-'
    digits = 0 if abs(item.mean) >= 1000 else 1
    text = '%.*f' % (digits, item.mean)
    return text if item.error is None else '%s +- %.*f' % (text, digits, item.error)


def format_change(base, item):
    """Difference to the first version, with * when it is not likely to be random."""
    change = combine([item, base], [1.0, -1.0])
    if change is None:
        return ''
    return '%+.*f' % (0 if abs(base.mean) >= 1000 else 1, change.mean) + (' *' if is_significant(change) else '')


def format_table(title, versions, columns):
    """One row per metric. columns has a list of values for each version."""
    rows = [[title, versions[0]]]
    for version in versions[1:]:
        rows[0] += [version, 'change']

    for index, (name, _, _) in enumerate(METRICS):
        items = [columns[version][index] for version in versions]
        # nothing to tell about lifts when there are none
        if all(item is None or item.mean == 0 for item in items):
            continue
        row = [name, format_value(items[0])]
        for item in items[1:]:
            row += [format_value(item), format_change(items[0], item)]
        rows.append(row)

    widths = [max(len(row[i]) for row in rows) for i in range(len(rows[0]))]
    return '\n'.join('  '.join(cell.ljust(width) for cell, width in zip(row, widths)).rstrip() for row in rows)


def format_counts(title, counter):
    return '%s: %s' % (title, ', '.join('%s %d' % item for item in counter.most_common(10)) or 'none')


def format_report(versions, maps, results):
    """results[version][map] is a list of server results."""
    text = []
    tables = {}

    for map_name in maps:
        tables[map_name] = {version: [summarize(results[version][map_name], source, key) for _, source, key in METRICS]
                            for version in versions}
        text.append(format_table(map_name, versions, tables[map_name]))

    # map that did not work with some version would make others look different
    good_maps = [map_name for map_name in maps
                 if all(any(result.bot_seconds > 0 for result in usable(results[version][map_name]))
                        for version in versions)]
    if len(good_maps) > 1:
        columns = {version: [combine_maps([tables[map_name][version][i] for map_name in good_maps])
                             for i in range(len(METRICS))] for version in versions}
        text.append(format_table('all maps', versions, columns))

    for version in versions:
        everything = [result for map_name in maps for result in results[version][map_name]]
        used = usable(everything)
        weapons = sum((result.weapons for result in used), collections.Counter())
        suicides = sum((result.suicides for result in used), collections.Counter())
        servers = '%d' % len(used) if len(used) == len(everything) else '%d of %d' % (len(used), len(everything))
        text.append('%s: %s servers, %.1f bot-hours\n  %s\n  %s' % (
            version, servers, sum(result.bot_seconds for result in used) / 3600.0,
            format_counts('kills', weapons), format_counts('suicides', suicides)))

    text.append('Values are per bot-hour, +- is standard error between servers. Changes that are not likely to be\n'
                'random have *, but about one in twenty has it also when nothing has changed.')
    return '\n\n'.join(text)


def find_problems(versions, maps, results):
    problems = []
    for version in versions:
        for map_name in maps:
            for number, result in enumerate(results[version][map_name], 1):
                name = '%s %s server %d' % (version, map_name, number)
                if not result.started:
                    problems.append(('%s: no bots joined. %s' % (name, result.error)).strip())
                elif not result.finished:
                    problems.append(('%s: crashed or did not stop. %s' % (name, result.error)).strip())
    return problems


def log_name(version, map_name, number):
    return '%s.%s.%d.log' % (version, map_name, number)


def print_report(directory, late=()):
    """Print results from saved logs, returns False if some servers had problems.

    late has version, map and number of servers that did not run for the whole time.
    """
    with open(os.path.join(directory, 'run.json')) as file:
        run = json.load(file)
    versions, maps = run['versions'], run['maps']

    results = {version: {map_name: [] for map_name in maps} for version in versions}
    for version in versions:
        for map_name in maps:
            for number in range(1, run['servers'] + 1):
                path = os.path.join(directory, log_name(version, map_name, number))
                with open(path, encoding='utf-8', errors='replace') as file:
                    results[version][map_name].append(parse_log(file))

    print(format_report(versions, maps, results))
    problems = find_problems(versions, maps, results)
    if problems:
        print('\nProblems:\n  ' + '\n  '.join(problems))
    # others are not in the rates, and are listed as problems
    late = [job for job in late if usable([results[job[0]][job[1]][job[2] - 1]])]
    if late:
        print('\nDid not run for the whole --time:\n  ' + '\n  '.join('%s %s server %d' % job for job in late))
    return not problems and not late


def parse_version(text):
    """Returns name and git ref."""
    name, separator, ref = text.partition('=')
    if not separator:
        name, ref = ('working-tree' if text == '.' else text), text
    return re.sub(r'[^\w-]', '_', name), ref


def export_version(git, ref, directory):
    """Copy files of the version, working tree is copied without ignored files."""
    os.makedirs(directory)
    if ref != '.':
        archive = subprocess.Popen(git + ['archive', ref], cwd=REPOSITORY, stdout=subprocess.PIPE)
        try:
            unpacked = subprocess.run(['tar', '-x', '-C', directory], stdin=archive.stdout, stderr=subprocess.PIPE)
        finally:
            archive.stdout.close()
            status = archive.wait()
        # git is stopped by closed pipe when tar fails
        if unpacked.returncode and status in (0, -signal.SIGPIPE, 128 + signal.SIGPIPE):
            raise SystemExit('cannot unpack version %s: %s' % (ref, os.fsdecode(unpacked.stderr).strip()))
        if status:
            raise SystemExit('cannot export version %s' % ref)
        return

    files = subprocess.run(git + ['ls-files', '-coz', '--exclude-standard'], cwd=REPOSITORY,
                           stdout=subprocess.PIPE, check=True).stdout
    for name in os.fsdecode(files).split('\0'):
        source = os.path.join(REPOSITORY, name)
        # deleted files are still in the list
        if name and os.path.lexists(source):
            target = os.path.join(directory, name)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            shutil.copy2(source, target, follow_symlinks=False)


def default_variant():
    with open('/proc/cpuinfo') as file:
        flags = re.search(r'^flags\s*:(.*)$', file.read(), re.MULTILINE)
    flags = flags.group(1).split() if flags else []
    return 'avx2fma' if 'avx2' in flags and 'fma' in flags else 'sse3'


def default_make_args():
    if not shutil.which(CROSS_COMPILER + 'g++'):
        return ''
    return 'CXX={0}g++ CC={0}gcc AR="{0}ar rc" RANLIB={0}ranlib'.format(CROSS_COMPILER)


def build_version(directory, variant, make_args, log_path):
    """Returns path of the plugin."""
    command = ['nice', 'make', '-j%d' % (os.cpu_count() or 1), 'VARIANT=' + variant] + shlex.split(make_args) + ['_build']
    with open(log_path, 'wb') as log:
        status = subprocess.run(command, cwd=directory, stdout=log, stderr=subprocess.STDOUT).returncode
    plugin = os.path.join(directory, 'jk_botti_mm_%s_i386.so' % variant)
    if status or not os.path.exists(plugin):
        raise SystemExit('build failed, see %s' % log_path)
    return plugin


def build_fast_clock(path):
    """32-bit library, like the server."""
    compiler = [CROSS_COMPILER + 'gcc'] if shutil.which(CROSS_COMPILER + 'gcc') else COMPILER_32BIT
    command = compiler + ['-O2', '-shared', '-fPIC', '-o', path, FAST_CLOCK, '-ldl']
    try:
        subprocess.run(command, check=True)
    except (OSError, subprocess.CalledProcessError) as error:
        raise SystemExit('cannot build %s: %s' % (FAST_CLOCK, error))


def link_files(source, target, skip):
    """Make directory with everything in source except logs.

    Server writes to some of its files, like steam_appid.txt, so small ones are copied.
    """
    os.makedirs(target)
    for name in os.listdir(source):
        if name in skip or name == 'logs' or name.endswith('.log'):
            continue
        path = os.path.join(source, name)
        if os.path.isfile(path) and os.path.getsize(path) <= COPY_SIZE:
            shutil.copy2(path, os.path.join(target, name))
        else:
            os.symlink(path, os.path.join(target, name))


def bot_config(bots, skills, autowaypoint, extra):
    lines = ['pause 3', 'bot_trace 1', 'autowaypoint %d' % autowaypoint, 'bot_conntimes 0', 'team_balancetype 0']
    lines += ['bot_%s_percent 0' % name for name in ('chat', 'taunt', 'whine', 'endgame', 'logo')]
    lines += ['addbot "" "" %s' % skills[i % len(skills)] for i in range(bots)]
    lines += ['min_bots %d' % bots, 'max_bots %d' % bots]
    return '\n'.join(lines + extra) + '\n'


SERVER_CONFIG = '''hostname jk_botti_compare
sv_lan 1
mp_timelimit 0
mp_fraglimit 0
mp_teamplay 0
mp_footsteps 1
sys_ticrate 100
mp_logfile 0
mp_logecho 1
log on
'''


def create_server(hlds, game, target, version_directory, plugin, map_name, config, waypoints):
    """Make directory where server can run without changing the installation."""
    game_source = os.path.join(hlds, game)
    game_target = os.path.join(target, game)
    addons = os.path.join(game_target, 'addons')
    botti = os.path.join(addons, 'jk_botti')

    link_files(hlds, target, [game])
    link_files(game_source, game_target, ['addons', 'compare.cfg'])
    link_files(os.path.join(game_source, 'addons'), addons, ['jk_botti'])

    # config, names and chat of the version
    shutil.copytree(os.path.join(version_directory, 'addons', 'jk_botti'), botti,
                    ignore=lambda path, names: [name for name in names if name in ('dlls', 'waypoints') or
                                                re.match(r'jk_botti_.*\.cfg$', name)])
    os.makedirs(os.path.join(botti, 'waypoints'))
    for directory in (waypoints, os.path.join(version_directory, 'addons', 'jk_botti', 'waypoints'),
                      os.path.join(game_source, 'addons', 'jk_botti', 'waypoints')):
        path = os.path.join(directory, map_name + '.wpt') if directory else ''
        if os.path.exists(path):
            shutil.copy(path, os.path.join(botti, 'waypoints'))
            break

    shutil.copy(plugin, os.path.join(botti, 'compare.so'))
    for path, text in ((os.path.join(botti, 'compare.ini'), 'linux addons/jk_botti/compare.so\n'),
                       (os.path.join(botti, 'jk_botti.cfg'), config),
                       (os.path.join(game_target, 'compare.cfg'), SERVER_CONFIG)):
        with open(path, 'w') as file:
            file.write(text)


def done_path(directory):
    return os.path.join(directory, 'fast_clock_done')


def start_server(directory, args, map_name, port, log, fast_clock=None):
    command = [os.path.join('.', args.binary), '-game', args.game, '-insecure', '-nomaster', '-noipx',
               '-maxplayers', str(min(32, args.bots + 2)), '+ip', '127.0.0.1', '-port', str(port),
               '+localinfo', 'mm_gamedll', args.gamedll,
               '+localinfo', 'mm_pluginsfile', 'addons/jk_botti/compare.ini',
               '+servercfgfile', 'compare.cfg', '+map', map_name]
    environment = dict(os.environ)
    environment['LD_LIBRARY_PATH'] = '.:' + environment.get('LD_LIBRARY_PATH', '')
    # engine needs executable stack, new glibc does not allow it without this
    environment.setdefault('GLIBC_TUNABLES', 'glibc.rtld.execstack=2')
    if fast_clock:
        preload = ' '.join(filter(None, (fast_clock, environment.get('LD_PRELOAD'))))
        environment.update(LD_PRELOAD=preload, FAST_CLOCK_SECONDS=str(args.time), FAST_CLOCK_DONE=done_path(directory))
    return subprocess.Popen(command, cwd=directory, env=environment, bufsize=0, stdin=subprocess.PIPE,
                            stdout=log, stderr=subprocess.STDOUT, start_new_session=True)


def has_exited(process):
    """Process stays as a zombie, so its number is not reused before kill_server()."""
    return os.waitid(os.P_PID, process.pid, os.WEXITED | os.WNOHANG | os.WNOWAIT) is not None


def kill_server(process):
    """Binary can be a script that starts the server."""
    try:
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass


def run_servers(jobs, run_time, max_running, start, is_done=lambda job: False):
    """Run each job until is_done(job), at most run_time seconds. start(job, slot) returns process, slots are not shared."""
    waiting = list(jobs)
    running = {}  # slot: [process, time to quit, asked to quit, job]

    try:
        while waiting or running:
            for slot in range(max_running):
                if waiting and slot not in running:
                    job = waiting.pop(0)
                    running[slot] = [start(job, slot), time.monotonic() + run_time, False, job]

            time.sleep(0.1)

            for slot, item in list(running.items()):
                process, end, is_quitting, job = item
                if has_exited(process):
                    # server can be left running by a script, and would keep the port
                    kill_server(process)
                    process.wait()
                    process.stdin.close()
                    del running[slot]
                elif is_quitting and time.monotonic() > end + QUIT_TIME:
                    kill_server(process)
                elif not is_quitting and (time.monotonic() > end or is_done(job)):
                    item[1:3] = time.monotonic(), True
                    try:
                        process.stdin.write(b'quit\n')
                    except BrokenPipeError:
                        pass
    finally:
        for process, _, _, _ in running.values():
            kill_server(process)
            process.wait()
            process.stdin.close()


def compare(args):
    hlds = os.path.abspath(args.hlds)
    if not os.path.exists(os.path.join(hlds, args.binary)):
        raise SystemExit('%s not found in %s' % (args.binary, hlds))

    versions = [parse_version(text) for text in args.versions]
    names = [name for name, _ in versions]
    if len(set(names)) != len(names):
        raise SystemExit('versions must have different names, use name=version')
    if not all(name and ref for name, ref in versions):
        raise SystemExit('version or its name is empty')

    for map_name in args.maps:
        if args.waypoints and not os.path.exists(os.path.join(args.waypoints, map_name + '.wpt')):
            raise SystemExit('%s.wpt not found in %s' % (map_name, args.waypoints))

    output = args.output or os.path.join(REPOSITORY, 'tmp', time.strftime('compare_%Y%m%d_%H%M%S'))
    output = os.path.abspath(output)
    os.makedirs(output)
    work = os.path.join(output, 'work')

    extra = []
    if args.config:
        with open(args.config) as file:
            extra = file.read().splitlines()
    config = bot_config(args.bots, args.skills, args.autowaypoint, extra)

    try:
        fast_clock = None
        if args.fast:
            os.makedirs(work)
            fast_clock = os.path.join(work, 'fast_clock.so')
            build_fast_clock(fast_clock)

        plugins = {}
        for name, ref in versions:
            print('building %s' % name, flush=True)
            directory = os.path.join(work, 'src', name)
            export_version(shlex.split(args.git), ref, directory)
            plugins[name] = build_version(directory, args.variant, args.make_args,
                                          os.path.join(output, 'build.%s.log' % name))

        # versions are mixed, so that load of the computer is the same for all
        jobs = [(name, map_name, number) for number in range(1, args.servers + 1)
                for map_name in args.maps for name in names]
        max_running = min(args.jobs, len(jobs))

        def server_directory(job):
            return os.path.join(work, '%s.%s.%d' % job)

        def start(job, slot):
            name, map_name, number = job
            directory = server_directory(job)
            create_server(hlds, args.game, directory, os.path.join(work, 'src', name), plugins[name], map_name,
                          config, args.waypoints)
            with open(os.path.join(output, log_name(name, map_name, number)), 'wb') as log:
                return start_server(directory, args, map_name, args.port + slot, log, fast_clock)

        late = []
        if args.fast:
            print('running %d servers, %d at the same time' % (len(jobs), max_running), flush=True)
            run_servers(jobs, START_TIME + args.time / FAST_SPEED, max_running, start,
                        lambda job: os.path.exists(done_path(server_directory(job))))
            late = [job for job in jobs if not os.path.exists(done_path(server_directory(job)))]
        else:
            print('running %d servers, %d at the same time, about %d s' %
                  (len(jobs), max_running, math.ceil(len(jobs) / max_running) * args.time), flush=True)
            run_servers(jobs, args.time, max_running, start)
    finally:
        if not args.keep:
            shutil.rmtree(work, ignore_errors=True)

    with open(os.path.join(output, 'run.json'), 'w') as file:
        json.dump({'versions': names, 'maps': args.maps, 'servers': args.servers}, file)

    print('logs are in %s\n' % output)
    return print_report(output, late)


def parse_args(arguments):
    def positive(text):
        value = int(text)
        if value < 1:
            raise ValueError
        return value

    def names(text):
        values = text.split(',')
        if not all(values) or len(set(values)) != len(values):
            raise ValueError
        return values

    def skill_levels(text):
        values = text.split(',')
        if not all(value in ('1', '2', '3', '4', '5') for value in values):
            raise ValueError
        return values

    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('versions', nargs='*', metavar='VERSION')
    parser.add_argument('--report', metavar='DIR', help='print results of an earlier run')
    parser.add_argument('--hlds', metavar='DIR', help='HLDS installation')
    parser.add_argument('--maps', type=names, help='names separated with comma')
    parser.add_argument('--servers', type=positive, default=8, help='servers for each version and map (default 8)')
    parser.add_argument('--time', type=positive, default=120, help='seconds that each server runs (default 120)')
    parser.add_argument('--fast', action='store_true', help='do not wait for the clock, --time is in the game')
    parser.add_argument('--jobs', type=positive, default=os.cpu_count() or 1,
                        help='servers at the same time (default is number of processors)')
    parser.add_argument('--bots', type=positive, default=6, help='bots on each server, up to 32 (default 6)')
    parser.add_argument('--skills', type=skill_levels, default=['1', '2', '3', '4', '5'],
                        help='skill levels of bots (default 1,2,3,4,5)')
    parser.add_argument('--autowaypoint', type=int, choices=(0, 1), default=1)
    parser.add_argument('--config', metavar='FILE', help='lines added to jk_botti.cfg')
    parser.add_argument('--waypoints', metavar='DIR',
                        help='waypoint files of all maps, instead of files of the version or installation')
    parser.add_argument('--output', metavar='DIR', help='new directory for logs (default is in tmp/)')
    parser.add_argument('--keep', action='store_true', help='keep built versions and directories of servers')
    parser.add_argument('--port', type=positive, default=27100, help='first port (default 27100)')
    parser.add_argument('--variant', default=default_variant(), help='build variant (default %(default)s)')
    parser.add_argument('--make-args', default=default_make_args(), help='for selecting compiler')
    parser.add_argument('--git', default='git', help='git command (default git)')
    parser.add_argument('--game', default='valve')
    parser.add_argument('--gamedll', default='dlls/hl.so', help='path of game dll in the game directory')
    parser.add_argument('--binary', default='hlds_linux')

    args = parser.parse_args(arguments)
    if not args.report and not (args.versions and args.hlds and args.maps):
        parser.error('--hlds, --maps and versions are needed')
    if args.bots > 32:
        parser.error('server has room for 32 bots')
    return args


def main(arguments=None):
    args = parse_args(arguments)
    # servers have to be stopped, they do not get signals of the terminal
    for number in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(number, lambda *_: sys.exit(1))
    try:
        return 0 if (print_report(args.report) if args.report else compare(args)) else 1
    except KeyboardInterrupt:
        return 1


if __name__ == '__main__':
    sys.exit(main())
