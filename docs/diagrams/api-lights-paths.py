#!/usr/bin/env python3
"""The paths of /lights as a tree, each with its method.

    python3 diagrams/api-lights-paths.py --root <deconz-2026-p4>     # images/api-lights-paths.png
Brief: api-lights-paths.brief.md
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
TCOL = MCOL + 60        # what each method does

# (depth, path, method, what)
ROWS = [
    (0, '/api/<apikey>/lights', 'GET', 'every light, by its id'),
    (1, '/<id>', 'GET', 'one light'),
    (1, '/<id>', 'PUT', 'rename it'),
    (2, '/state', 'PUT', 'switch, dim, colour, alert'),
    (2, '/config', 'PUT', 'how it starts, works while off'),
]

PATHS = ['src/rest/rest_lights.c', 'src/rest/rest_lights_api.c', 'src/api_path/api_path.c']
SYMBOLS = ['lights', 'state', 'config']


def build():
    f = figure.Fig(W, 460, 'THE PATHS OF /lights',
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
    sys.exit(figure.main('api-lights-paths', build, paths=PATHS, symbols=SYMBOLS))
