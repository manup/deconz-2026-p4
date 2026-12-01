#!/usr/bin/env python3
"""The paths of /alarmsystems as a tree, each with its method.

    python3 diagrams/api-alarmsystems-paths.py --root <deconz-2026-p4>     # images/api-alarmsystems-paths.png
Brief: api-alarmsystems-paths.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 780
BH = 46
STEP = BH + 18          # one row of the tree
INDENT = 40
MCOL = 420              # the methods' column
TCOL = MCOL + 84        # what each method does

# (depth, path, method, what)
ROWS = [
    (0, '/api/<apikey>/alarmsystems', 'GET', 'the system, by its id'),
    (0, '/api/<apikey>/alarmsystems', 'POST', '501: none is made'),
    (1, '/<id>', 'GET', 'the system'),
    (1, '/<id>', 'PUT', 'rename it'),
    (2, '/config', 'PUT', 'its code, its delays'),
    (2, '/disarm, /arm_stay', 'PUT', 'arm or disarm by its code'),
    (2, '/arm_night, /arm_away', 'PUT', 'arm by its code'),
    (2, '/device/<uniqueid>', 'PUT', 'add a device'),
    (2, '/device/<uniqueid>', 'DELETE', 'remove it'),
]

PATHS = ['src/rest/rest_alarmsystems.c', 'src/rest/rest_alarmsystems_api.c', 'src/api_write/api_write_alarm.c',
         'src/api_path/api_path.c']
SYMBOLS = ['alarmsystems', 'arm_stay', 'arm_night', 'arm_away', 'disarm']


def build():
    f = figure.Fig(W, 720, 'THE PATHS OF /alarmsystems',
                   'every path is deCONZ v2\'s')
    y = f.top + 8
    tops = {}
    for depth, path, method, what in ROWS:
        x = MX + depth * INDENT
        w = MCOL - S4 - x
        f.block(x, y, w, BH, path)
        # the tree line from the nearest row above of one depth less
        if depth > 0:
            px, py = tops[depth - 1]
            lx = px + 18
            f.line([(lx, py), (lx, y + BH / 2.0), (x - 1, y + BH / 2.0)], 'f-rule')
        tops[depth] = (x, y + BH)
        cy = y + (BH - 20) / 2.0
        f.chip(MCOL, cy, method, h=20)
        f.text(TCOL, cy + 14, what, 'f-sub')
        f.fits(what, 'f-sub', W - MX - TCOL, 'the row %r' % path)
        y += STEP

    ly = f.legend(y + 16, [('blk', 'a path'), ('tag', 'its method')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-alarmsystems-paths', build, paths=PATHS, symbols=SYMBOLS))
