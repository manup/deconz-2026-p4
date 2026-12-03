#!/usr/bin/env python3
"""The text form's sections, and the keys by which an object names one in another section.

    python3 diagrams/vgor-text-form.py          # images/vgor-text-form.png
Brief: vgor-text-form.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

CW, G = 280, 60                   # a column's width, the gap between columns
X = [40 + i * (CW + G) for i in range(3)]
W = figure.PAGE
UO = 84                           # how far a named section sits in from its column's left

PATHS = ['tools/vgor/src/grph_text/grph_text_drawing.c', 'tools/vgor/src/grph_text/grph_text.h']


def label(f, x, y0, y1, name):
    f.text(x + S2, (y0 + y1) / 2.0 + 4, name, 'f-msg')


def build():
    f = figure.Fig(W, 600, 'THE TEXT FORM',
                   'each object is named in its section; a key of another object names it '
                   'by that name')
    g0, gh = f.top + 8, 44            # the groups
    d0, dh = g0 + gh + 56, 52         # what is drawn
    u0, uh = d0 + dh + 64, 52         # what it uses
    p0, ph = u0 + uh + 44, 44         # the points

    f.block(X[0], g0, X[2] + CW - X[0], gh, 'groups',
            'frames that paths, texts and instances sit in; a group may sit in another')
    drawn = (('paths', 'outlines'), ('texts', 'labels'), ('instances', 'symbols or files placed'))
    used = (('styles', 'stroke and fill'), ('textStyles', 'size, colour, weight'),
            ('symbols', 'a group made placeable'))
    keys = (('style', 'start, segments'), ('style', 'at'), ('symbol', 'at'))
    for i, x in enumerate(X):
        f.block(x, d0, CW, dh, drawn[i][0], drawn[i][1], 'amb')
        f.block(x + UO, u0, CW - UO, uh, used[i][0], used[i][1])

        cx = x + CW / 2.0             # up to the group it sits in
        f.arrow([(cx, d0 - 1), (cx, g0 + gh + 2)])
        label(f, cx, g0 + gh, d0, 'group')

        ux = x + UO + (CW - UO) / 2.0  # down to the style or the symbol it uses
        f.arrow([(ux, d0 + dh + 1), (ux, u0 - 2)])
        label(f, ux, d0 + dh, u0, keys[i][0])

        px = x + 28                   # down past it to the points
        f.arrow([(px, d0 + dh + 1), (px, p0 - 2)])
        label(f, px, d0 + dh, u0, keys[i][1])

    f.block(X[0], p0, X[2] + CW - X[0], ph, 'points',
            'each named once and used by its name, or written as [x, y] where it is used')

    # a symbol's root is a group
    rx = X[2] + CW + 40
    sy = u0 + uh / 2.0
    gy = g0 + gh / 2.0
    f.line([(X[2] + CW + 1, sy), (rx, sy), (rx, gy), (X[2] + CW + 2, gy)], 'f-out', 'ink')
    f.text(rx + S2, (gy + sy) / 2.0 + 4, 'root', 'f-msg')

    ly = f.legend(p0 + ph + 40, [('amb', 'what is drawn'), ('blk', 'a section it names'),
                                 ('out', 'a key, its value a name')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('vgor-text-form', build, paths=PATHS))
