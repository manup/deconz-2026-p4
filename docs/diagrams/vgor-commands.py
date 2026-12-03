#!/usr/bin/env python3
"""What each of vgor's commands reads and writes, and where the graphic file goes after.

    python3 diagrams/vgor-commands.py          # images/vgor-commands.png
Brief: vgor-commands.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

BW, G, BH = 176, 48, 52           # a column's width, the gap between columns, a row's height
X = [MX + i * (BW + G) for i in range(5)]
W = X[4] + BW + MX

PATHS = ['tools/vgor/src/vgor/vgor_run.c', 'tools/vgor/src/vgor/vgor_check.c',
         'tools/vgor/src/vgor/vgor_text.c', 'tools/vgor/src/vgor/vgor_render.c', 'graphics']


def build():
    f = figure.Fig(W, 520, 'COMMANDS',
                   'you write the text form; the graphic file is what the other commands '
                   'and the gateway read')
    r0 = f.top + 8                    # the library root, over render
    r1 = r0 + BH + 56                 # compile, render
    r2 = r1 + BH + 28                 # decompile, check
    r3 = r2 + BH + 28                 # the upload, not vgor's
    mid = [r + BH / 2.0 for r in (r0, r1, r2, r3)]

    pad = 12
    for x in (X[1], X[3]):            # the commands vgor runs, on their band
        f.band(x - pad, r1 - 28, BW + 2 * pad, r2 + BH + pad - (r1 - 28), 'VGOR')

    f.block(X[0], r1, BW, r2 + BH - r1, 'text form', '.json, what you write', 'tag')
    f.block(X[2], r1, BW, r3 + BH - r1, 'graphic file', '.grph, what a gateway takes', 'amb')
    f.block(X[3], r0, BW, BH, 'library root', 'the files instances name', 'tag')

    f.block(X[1], r1, BW, BH, 'compile', 'text to file')
    f.block(X[1], r2, BW, BH, 'decompile', 'file to text')
    f.block(X[3], r1, BW, BH, 'render', 'draws it')
    f.block(X[3], r2, BW, BH, 'check', 'reads it')
    f.block(X[3], r3, BW, BH, 'curl', 'uploads it; not vgor', 'gap')

    f.block(X[4], r1, BW, BH, 'picture', '.png, to look at', 'tag')
    f.block(X[4], r2, BW, BH, 'its messages', 'good, or each problem', 'tag')
    f.block(X[4], r3, BW, BH, 'gateway', 'serves it to the web app', 'brt')

    def right(a, b, y):
        f.arrow([(X[a] + BW + 1, y), (X[b] - 2, y)])

    def left(a, b, y):
        f.arrow([(X[a] - 1, y), (X[b] + BW + 2, y)])

    right(0, 1, mid[1])
    right(1, 2, mid[1])
    left(2, 1, mid[2])
    left(1, 0, mid[2])
    for r in (1, 2, 3):
        right(2, 3, mid[r])
        right(3, 4, mid[r])
    x = X[3] + BW / 2.0
    f.arrow([(x, r0 + BH + 1), (x, r1 - 2)])

    ly = f.legend(r3 + BH + 40, [('amb', 'the file vgor makes'), ('band', 'a vgor command'),
                                 ('tag', 'a file or a folder'), ('gap', 'not vgor'),
                                 ('brd', 'outside the tools')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('vgor-commands', build, paths=PATHS))
