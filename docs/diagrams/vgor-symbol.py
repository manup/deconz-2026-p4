#!/usr/bin/env python3
"""How a symbol's input moves what it draws: a drive at once, or a machine through a timeline.

    python3 diagrams/vgor-symbol.py          # images/vgor-symbol.png
Brief: vgor-symbol.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

WS = [190, 130, 150, 150, 150, 170]     # each column's width
G = 26
X = []
for _w in WS:
    X.append(MX if not X else X[-1] + WS[len(X) - 1] + G)
W = X[-1] + WS[-1] + MX

PATHS = ['tools/vgor/src/grph_text/grph_text_behaviour.c', 'tools/vgor/src/pose/pose_runner.c']


def build():
    f = figure.Fig(W, 560, 'A SYMBOL',
                   'an input moves what the symbol draws: a drive sets it at once, a machine '
                   'plays a timeline')
    a0, ah = f.top + 8, 48              # the event
    b0, bh = a0 + ah + 44, 52           # the machine
    c0, ch = b0 + bh + 60, 52           # the drive
    bm, cm = b0 + bh / 2.0, c0 + ch / 2.0

    # where an input's value comes from
    sh = (c0 + ch - b0 - 2 * S2) / 3.0
    sources = (('a device\'s item', 'state/open, from the gateway'),
               ('a gesture', 'a click on an object: hits'),
               ('--input', 'given to vgor render'))
    for i, (name, sub) in enumerate(sources):
        y = b0 + i * (sh + S2)
        f.block(X[0], y, WS[0], sh, name, sub, 'tag')
        f.arrow([(X[0] + WS[0] + 1, y + sh / 2.0), (X[1] - 2, y + sh / 2.0)])

    f.block(X[1], b0, WS[1], c0 + ch - b0, 'input', 'of the symbol', 'amb')

    f.block(X[2], b0, WS[2], bh, 'transition', 'its test holds')
    f.block(X[3], b0, WS[3], bh, 'state', 'plays its timeline')
    f.block(X[4], b0, WS[4], bh, 'timeline', 'tracks of keys')
    f.block(X[2], c0, WS[2], ch, 'drive', 'no timeline')
    f.block(X[5], b0, WS[5], c0 + ch - b0, 'a property', 'of an object, such as x')
    f.block(X[2], a0, X[3] + WS[3] - X[2], ah, 'an event', 'sent to the page: toggle', 'tag')

    def across(a, b, y):
        f.arrow([(X[a] + WS[a] + 1, y), (X[b] - 2, y)])

    across(1, 2, bm)
    across(2, 3, bm)
    across(3, 4, bm)
    across(4, 5, bm)
    across(1, 2, cm)
    across(2, 5, cm)
    f.text((X[3] + X[4] + WS[4]) / 2.0, cm - 8, 'set at once', 'f-sub', 'middle')

    for i in (2, 3):                    # a transition taken and a state entered send their event
        x = X[i] + WS[i] / 2.0
        f.arrow([(x, b0 - 1), (x, a0 + ah + 2)])
    f.text(X[2] + WS[2] / 2.0 + S2, (a0 + ah + b0) / 2.0 + 4, 'taken', 'f-sub')
    f.text(X[3] + WS[3] / 2.0 + S2, (a0 + ah + b0) / 2.0 + 4, 'entered', 'f-sub')

    # a scrub or a loop state reads the input itself
    gy = (b0 + bh + c0) / 2.0
    sx = X[3] + WS[3] / 2.0
    f.line([(X[1] + WS[1] + 1, gy), (sx, gy), (sx, b0 + bh + 2)], 'f-back', 'line')
    f.text(X[2] + S2, gy - 6, 'scrub, loop: its place from min to max', 'f-sub')

    ly = f.legend(c0 + ch + 40, [('amb', 'the input'), ('blk', 'what the symbol holds'),
                                 ('tag', 'outside the symbol'),
                                 ('back', 'a state that follows the value')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('vgor-symbol', build, paths=PATHS))
