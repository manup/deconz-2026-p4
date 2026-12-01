#!/usr/bin/env python3
"""The paths of /config as a tree, each with its method.

    python3 diagrams/api-config-paths.py          # images/api-config-paths.png
Brief: api-config-paths.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 860
BH = 46
STEP = BH + 18          # one row of the tree
INDENT = 40
MCOL = 380              # the methods' column
TCOL = MCOL + 60        # what each method does

# (depth, path, method, what)
ROWS = [
    (0, '/api', None, None),
    (1, '/config', 'GET', 'the short configuration, no API key'),
    (1, '/<apikey>/config', 'GET', 'the configuration; a key not known: the short one'),
    (1, '/<apikey>/config', 'PUT', 'open or close joining, unlock'),
]

PATHS = ['src/rest/rest_config_api.c', 'src/rest/rest_actor.c', 'src/api_write/api_write_config.c']
SYMBOLS = ['RestConfigApi_Basic', 'RestConfigApi_Call', 'ApiWriteConfig_Put']


def build():
    f = figure.Fig(W, 400, 'THE PATHS OF /config',
                   'every path is deCONZ v2\'s')
    y = f.top + 8
    tops = {}
    for depth, path, method, what in ROWS:
        x = MX + depth * INDENT
        w = MCOL - S4 - x
        f.block(x, y, w, BH, path)
        if depth > 0:
            px, py = tops[depth - 1]
            lx = px + 18
            f.line([(lx, py), (lx, y + BH / 2.0), (x - 1, y + BH / 2.0)], 'f-rule')
        if depth not in tops or depth == 0:
            tops[depth] = (x, y + BH)
        if method:
            cy = y + (BH - 20) / 2.0
            f.chip(MCOL, cy, method, h=20)
            f.text(TCOL, cy + 14, what, 'f-sub')
            f.fits(what, 'f-sub', W - MX - TCOL, 'the row %r' % path)
        y += STEP

    ly = f.legend(y + 16, [('blk', 'a path'), ('tag', 'its method')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-config-paths', build, paths=PATHS, symbols=SYMBOLS))
