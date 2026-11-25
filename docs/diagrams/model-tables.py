#!/usr/bin/env python3
"""The model's tables: each device's runs in the shared pools, and the device layer's arrays beside them.

    python3 diagrams/tables.py --root <deconz-2026-p4>     # images/tables.png
Brief: tables.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 900
X0 = 200                        # the strips start here; their names sit left of it
X1 = W - MX
BH = 44

PATHS = ['src/model/model.h', 'src/model/model.c', 'src/device/device.h', 'src/device/device.c']
SYMBOLS = ['Model_MakeResources', 'Device_ReleaseResources']


def name(f, y, title, sub):
    f.text(MX, y + BH / 2.0 - 3, title, 'f-lab')
    f.text(MX, y + BH / 2.0 + 13, sub, 'f-sub')


def runs(f, y, parts, unit, kinds, h=BH):
    """A pool as runs side by side: (label, units); returns each run's (x, w)."""
    xs = []
    x = X0
    for (label, units), kind in zip(parts, kinds):
        w = units * unit
        f.block(x, y, w, h, label, None, kind, center=True)
        xs.append((x, w))
        x += w
    return xs


def move(f, y, src, dst, text):
    """An arc under a strip, from a later run back to where the released one began."""
    sx = src[0] + src[1] / 2.0
    dx = dst[0] + 14
    f.arrow([(sx, y + 2), (sx, y + 22), (dx, y + 22), (dx, y + 4)])
    f.text((sx + dx) / 2.0, y + 38, text, 'f-sub', 'middle')


def build():
    f = figure.Fig(W, 900, 'THE TABLES',
                   'a device owns one run in each pool; the device layer\'s arrays sit beside them, '
                   'index for index')

    # ---- the device slots: by IEEE, a free one stays where it is
    y = f.top + 8
    name(f, y, 'devices', 'a slot each')
    sw = 96
    slots = [('A', 'blk'), ('B', 'blk'), ('C', 'blk'), ('free', 'gap'), ('D', 'blk')]
    sx = []
    for i, (label, kind) in enumerate(slots):
        x = X0 + i * (sw + S2)
        f.block(x, y, sw, BH, label, None, kind, center=True)
        sx.append(x)

    # ---- the resource pool
    yr = y + BH + 64
    name(f, yr, 'resources', 'one pool, packed')
    ru = (X1 - X0) / 12.0
    rparts = [('A\'s', 2), ('B\'s', 3), ('C\'s', 1), ('D\'s', 2), ('free', 4)]
    res = runs(f, yr, rparts, ru, ['blk', 'amb', 'blk', 'blk', 'gap'])
    yrd = yr + BH + S2
    name(f, yrd, 'device layer', 'each one\'s DDF sub-device')
    runs(f, yrd, rparts, ru, ['tag', 'amb', 'tag', 'tag', 'gap'])
    # each device to the start of its run
    for i, r in ((0, 0), (1, 1), (2, 2), (4, 3)):
        a = sx[i] + sw / 2.0
        b = res[r][0] + 12
        mid = y + BH + 30
        f.line([(a, y + BH + 2), (a, mid), (b, mid), (b, yr - 3)], 'f-out', 'ink')

    # ---- the item pool and the device layer's array beside it
    yi = yrd + BH + 40
    name(f, yi, 'items', 'one pool, packed')
    iu = (X1 - X0) / 24.0
    parts = [('A\'s', 5), ('B\'s', 8), ('C\'s', 3), ('D\'s', 4), ('free', 4)]
    kinds = ['blk', 'amb', 'blk', 'blk', 'gap']
    items = runs(f, yi, parts, iu, kinds)
    yd = yi + BH + S2
    name(f, yd, 'device layer', 'its state of each item')
    runs(f, yd, parts, iu, ['tag', 'amb', 'tag', 'tag', 'gap'])

    # ---- B released: what follows moves down, in both
    ym = yd + BH + 20
    f.text(MX, ym + 6, 'B RELEASED', 'f-cap')
    f.text(MX, ym + 22, 'it left, or got another DDF', 'f-sub')
    move(f, yd + BH, items[2], items[1], 'every later run moves down over B\'s, in all four rows')

    ly = f.legend(ym + 66, [('amb', 'B\'s runs, released'), ('blk', 'the model\'s'),
                            ('tag', 'the device layer\'s'), ('gap', 'free')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('model-tables', build, paths=PATHS, symbols=SYMBOLS))
