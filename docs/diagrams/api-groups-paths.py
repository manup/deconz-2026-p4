#!/usr/bin/env python3
"""The paths of /groups as a tree, each with its method.

    python3 diagrams/api-groups-paths.py --root <deconz-2026-p4>     # images/api-groups-paths.png
Brief: api-groups-paths.brief.md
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
    (0, '/api/<apikey>/groups', 'GET', 'every group, by its id'),
    (0, '/api/<apikey>/groups', 'POST', 'make a group'),
    (1, '/<id>', 'GET', 'one group; /groups/0 the All group'),
    (1, '/<id>', 'PUT', 'its name, lights, class, hidden'),
    (1, '/<id>', 'DELETE', 'delete it'),
    (2, '/action', 'PUT', 'switch its lights at once'),
    (2, '/scenes', 'GET', 'its scenes, by their id'),
    (2, '/scenes', 'POST', 'make a scene of its lights'),
    (3, '/<sid>', 'GET', 'one scene, each light\'s state'),
    (3, '/<sid>', 'PUT', 'rename it'),
    (3, '/<sid>', 'DELETE', 'delete it'),
    (4, '/store', 'PUT', 'take its lights\' state anew'),
    (4, '/recall', 'PUT', 'recall it; next, prev'),
]

PATHS = ['src/rest/rest_groups.c', 'src/rest/rest_groups_api.c']
SYMBOLS = ['scenes', 'recall', 'store', 'action']


def build():
    f = figure.Fig(W, 1000, 'THE PATHS OF /groups',
                   'every path is legacy deCONZ\'s')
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
    sys.exit(figure.main('api-groups-paths', build, paths=PATHS, symbols=SYMBOLS))
