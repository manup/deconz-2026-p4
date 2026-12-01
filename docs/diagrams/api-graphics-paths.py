#!/usr/bin/env python3
"""The paths of /graphics as a tree, each with its methods; every one new.

    python3 diagrams/api-graphics-paths.py          # images/api-graphics-paths.png
Brief: api-graphics-paths.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 780
INDENT = 40
MCOL = 420              # the methods' column
TCOL = MCOL + 92        # what each method does

# (depth, path, methods, what)
ROWS = [
    (0, '/api/<apikey>/graphics', ['GET'], ['every file, by its name']),
    (1, '/<kind>/<name>', ['GET', 'PUT', 'DELETE'], ['the file', 'upload it', 'remove the upload']),
]

PATHS = ['src/rest/rest_graphics_api.c', 'src/graphics/graphics_files.c', 'src/api_path/api_path.c']
SYMBOLS = ['graphics', 'RestGraphicsApi_Call']


def build():
    f = figure.Fig(W, 400, 'THE PATHS OF /graphics', 'every path is new in this server')
    y = f.top + 8
    tops = {}
    for depth, path, methods, what in ROWS:
        n = len(methods)
        bh = max(46, n * 24 + 10)
        x = MX + depth * INDENT
        w = MCOL - S4 - x
        f.block(x, y, w, bh, path, None, 'amb')
        if depth > 0:
            px, py = tops[depth - 1]
            lx = px + 18
            f.line([(lx, py), (lx, y + bh / 2.0), (x - 1, y + bh / 2.0)], 'f-rule')
        tops[depth] = (x, y + bh)
        for i, (m, t) in enumerate(zip(methods, what)):
            cy = y + (bh - n * 22 - (n - 1) * 2) / 2.0 + i * 24
            f.chip(MCOL, cy, m, h=20)
            f.text(TCOL, cy + 14, t, 'f-sub')
            f.fits(t, 'f-sub', W - MX - TCOL, 'the row %r' % path)
        y += bh + 18

    ly = f.legend(y + 16, [('amb', 'new in this server'), ('tag', 'a method')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-graphics-paths', build, paths=PATHS, symbols=SYMBOLS))
