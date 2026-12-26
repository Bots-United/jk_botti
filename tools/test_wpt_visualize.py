#!/usr/bin/env python3
"""Tests for experimental/wpt_visualize*.py, run with: python3 -m unittest discover tools"""

import gzip
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest

TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'experimental')
SVG = os.path.join(TOOLS, 'wpt_visualize.py')
HTML = os.path.join(TOOLS, 'wpt_visualize_3d.py')

LADDER = 1 << 3
TELEPORT = 1 << 16

# flags, x, y, z
WAYPOINTS = [(0, 0, 0, 0), (LADDER, 100, 0, 50), (TELEPORT, 0, 200, 0)]


def wpt_data(waypoints=WAYPOINTS, magic=b'jkbotti\0', version=5, count=None):
    data = magic + struct.pack('<4i32s', version, 3, 0,
                               len(waypoints) if count is None else count, b'testmap')
    for waypoint in waypoints:
        data += struct.pack('<i3f4i', *waypoint, 0, 0, 0, 0)
    return data


def matrix_data(paths, count=len(WAYPOINTS), version=b'D'):
    from_to = [d if (s, d) in paths else 0xffff for s in range(count) for d in range(count)]
    array = f'<{count * count}H'
    return (b'jkbotti_matrix' + version + b'\0' + struct.pack(array, *[0] * (count * count)) +
            b'jkbotti_matrixB\0' + struct.pack(array, *from_to))


def bsp_data(version=30, surfedges=(1, 2), edges=((0, 0), (0, 1), (1, 2)), firstedge=0,
             lump_offset=0):
    """One face with edges between points at height 0, 0 and 90."""
    lumps = {3: struct.pack('<9f', 0, 0, 0, 50, 0, 0, 50, 50, 90),
             7: struct.pack('<hhihh8x', 0, 0, firstedge, 2, 0),
             12: b''.join(struct.pack('<2H', *e) for e in edges),
             13: struct.pack(f'<{len(surfedges)}i', *surfedges)}
    header, body = struct.pack('<I', version), b''
    for i in range(15):
        lump = lumps.get(i, b'')
        header += struct.pack('<2I', 124 + len(body) + lump_offset, len(lump))
        body += lump
    return header + body


class WptVisualizeTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = tmp.name
        self.wpt = self.write('a.wpt', gzip.compress(wpt_data()))
        self.matrix = self.write('a.matrix', gzip.compress(matrix_data({(0, 1), (1, 0), (2, 0)})))
        self.bsp = self.write('a.bsp', bsp_data())

    def write(self, name, data):
        path = os.path.join(self.dir, name)
        with open(path, 'wb') as f:
            f.write(data)
        return path

    def run_tool(self, tool, *args):
        return subprocess.run([sys.executable, '-W', 'always::ResourceWarning', tool, *args],
                              capture_output=True, text=True)

    def draw(self, tool, *args):
        result = self.run_tool(tool, *args)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn('ResourceWarning', result.stderr)
        return result.stdout

    def check_error(self, tool, text, *args):
        result = self.run_tool(tool, *args)
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn('Traceback', result.stderr)
        self.assertNotIn('ResourceWarning', result.stderr)
        self.assertIn(text, result.stderr)
        self.assertEqual(result.stdout, '')

    def circles(self, *args):
        """Position and outline colour of every waypoint."""
        svg = self.draw(SVG, self.wpt, '--wpt', '0', *args)
        return [(float(x), float(y), stroke) for x, y, stroke in
                re.findall(r'<circle cx="(.*?)" cy="(.*?)" .*?stroke="(.*?)"', svg)]

    def bsp_line_count(self, *args):
        svg = self.draw(SVG, self.wpt, self.matrix, self.bsp, '--wpt', '0', *args)
        return svg.count('stroke-width="0.5"')

    def test_top_view_is_xy(self):
        a, b, c = self.circles('--top')
        self.assertEqual(self.circles(), [a, b, c])
        self.assertGreater(b[0], a[0])
        self.assertEqual(b[1], a[1])
        self.assertEqual(c[0], a[0])
        self.assertLess(c[1], a[1])

    def test_side_view_is_xz(self):
        a, b, c = self.circles('--side')
        self.assertEqual(a[:2], (400, 400))
        self.assertGreater(b[0], a[0])
        self.assertLess(b[1], a[1])
        self.assertEqual(c[:2], a[:2])

    def test_one_way_paths(self):
        html = self.draw(HTML, self.wpt, self.matrix, '--wpt', '0')
        paths = json.loads(re.search(r'const P = (.*);', html).group(1))
        self.assertEqual(sorted(paths), [[0, 0, 0, 100, 0, 50], [0, 200, 0, 0, 0, 0]])
        svg = self.draw(SVG, self.wpt, self.matrix, '--wpt', '0')
        self.assertEqual(svg.count('stroke="#555"'), 2)

    def test_z_range(self):
        self.assertEqual(self.bsp_line_count(), 2)
        self.assertEqual(self.bsp_line_count('--z-range=-10,10'), 1)
        self.assertEqual(self.bsp_line_count('--z-range=80,100'), 0)

    def test_highlight_on_ladder(self):
        self.assertEqual([c[2] for c in self.circles()], ['#ff0', '#0ff', '#fff'])
        self.assertEqual(self.circles('--wpt', '1')[1][2], '#ff0')

    def test_teleport_name(self):
        for tool in (SVG, HTML):
            self.assertIn('2 [teleport]', self.draw(tool, self.wpt, '--wpt', '0'))

    def test_files_not_gzipped(self):
        wpt = self.write('raw.wpt', wpt_data())
        matrix = self.write('raw.matrix', matrix_data({(0, 1)}))
        for tool in (SVG, HTML):
            self.draw(tool, wpt, matrix, self.bsp, '--wpt', '0')

    def test_matrix_versions(self):
        for version in (b'A', b'C', b'D'):
            matrix = self.write('version.matrix', matrix_data({(0, 1)}, version=version))
            for tool in (SVG, HTML):
                with self.subTest(version=version, tool=tool):
                    self.draw(tool, self.wpt, matrix, '--wpt', '0')

    def test_bad_wpt_file(self):
        good = wpt_data()
        for text, data in (('not a jk_botti waypoint file', b''),
                           ('not a jk_botti waypoint file', wpt_data(magic=b'xkbotti\0')),
                           ('unsupported waypoint file version', wpt_data(version=4)),
                           ('bad number of waypoints', wpt_data(count=-1)),
                           ('bad number of waypoints', wpt_data([WAYPOINTS[0]] * 1025)),
                           ('bad number of waypoints', good[:-1]),
                           ('end-of-stream', gzip.compress(good)[:-20])):
            path = self.write('bad.wpt', data)
            for tool in (SVG, HTML):
                with self.subTest(text=text, tool=tool):
                    self.check_error(tool, text, path, '--wpt', '0')

    def test_bad_matrix_file(self):
        good = matrix_data({(0, 1)})
        for text, data in (('not a jk_botti matrix file', b'x' + good[1:]),
                           ('not a jk_botti matrix file', matrix_data({(0, 1)}, version=b'B')),
                           ('matrix is not for 3 waypoints', good[:-1]),
                           ('matrix is not for 3 waypoints', matrix_data({(0, 1)}, 4))):
            path = self.write('bad.matrix', data)
            for tool in (SVG, HTML):
                with self.subTest(text=text, tool=tool):
                    self.check_error(tool, text, self.wpt, path, '--wpt', '0')

    def test_bad_bsp_file(self):
        for text, data in (('not a GoldSrc BSP', bsp_data(version=29)),
                           ('not a GoldSrc BSP', bsp_data()[:60]),
                           ('outside of the file', bsp_data(lump_offset=1000)),
                           ('out of range', bsp_data(surfedges=(1, 3))),
                           ('out of range', bsp_data(surfedges=(1, -3))),
                           ('out of range', bsp_data(edges=((0, 0), (0, 1), (1, 3)))),
                           ('out of range', bsp_data(firstedge=1)),
                           ('out of range', bsp_data(firstedge=-1))):
            path = self.write('bad.bsp', data)
            for tool in (SVG, HTML):
                with self.subTest(text=text, tool=tool):
                    self.check_error(tool, text, self.wpt, self.matrix, path, '--wpt', '0')

    def test_bad_options(self):
        for number in ('3', '-1'):
            for tool in (SVG, HTML):
                with self.subTest(number=number, tool=tool):
                    self.check_error(tool, 'does not exist', self.wpt, '--wpt', number)
        for option in ('--radius=0', '--radius=-5', '--radius=nan', '--radius=inf'):
            for tool in (SVG, HTML):
                with self.subTest(option=option, tool=tool):
                    self.check_error(tool, '--radius', self.wpt, '--wpt', '0', option)
        for text, option in (('--center', '--center=1,2'), ('--z-range', '--z-range=1'),
                             ('--z-range', '--z-range=a,b')):
            with self.subTest(option=option):
                self.check_error(SVG, text, self.wpt, '--wpt', '0', option)


if __name__ == '__main__':
    unittest.main()
