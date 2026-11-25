#!/usr/bin/env python3
"""Loading: the order of the sources, then the path of one DDF file through index and compile.

    python3 diagrams/ddf-loading.py --root <deconz-2026-p4>    # images/ddf-loading.png
Brief: ddf-loading.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1120
BH = 52
G = 24
SW = (W - 2 * MX - 4 * G) / 5.0
STEPS = [('1 built-in items', "and the device's own resource", 'blk'),
         ('2 built-in commands', 'devices/generic/commands', 'blk'),
         ("3 the user's commands", 'one of the same id wins', 'blk'),
         ("4 legacy's DDFs", 'constants, then each DDF', 'blk'),
         ("5 the user's DDFs", 'its items, then each DDF', 'blk')]
PATHS = ['src/app/main.c', 'src/ddf/ddf_items.c', 'src/ddf/ddf_commands.c', 'src/ddf/ddf_scan.c',
         'src/ddf/ddf_index.c', 'src/ddf/ddf_compile.c', 'devices/generic/resources/device.json']
SYMBOLS = ['DdfItems_Load', 'DdfCommands_Load', 'DdfScan_Commands', 'DdfScan_Directory',
           'DdfIndex_AddFile', 'Ddf_Compile']


def build():
    f = figure.Fig(W, 700, 'LOADING THE DDFS',
                   'one pass, in a fixed order; each DDF is indexed, then compiled against the '
                   'generic items loaded so far')

    # ---- the order
    y = f.top + 10
    f.text(MX, y, 'THE ORDER', 'f-cap')
    ys = y + 16
    xs = [MX + i * (SW + G) for i in range(5)]
    for (name, sub, kind), x in zip(STEPS, xs):
        f.block(x, ys, SW, BH, name, sub, kind)
    for a, b in zip(xs, xs[1:]):
        f.arrow([(a + SW + 2, ys + BH / 2.0), (b - 2, ys + BH / 2.0)])

    # ---- one DDF file
    yc = ys + BH + 56
    f.text(MX + 128 / 2.0 + S3, yc, 'EACH DDF FILE OF STEPS 4 AND 5', 'f-cap')
    yg = yc + 18
    yp = yg + 48 + 48

    fx, fw = MX, 128
    ix, iw = fx + fw + 32, 212
    cx, cw = ix + iw + 32, 332
    rx = cx + cw + 32
    rw = W - MX - rx

    # the last two steps feed the path
    jx = fx + fw / 2.0
    j4 = xs[3] + SW / 2.0
    j5 = xs[4] + SW / 2.0
    yj = yc - 22
    f.line([(j4, ys + BH + 2), (j4, yj)], 'f-out')
    f.line([(j5, ys + BH + 2), (j5, yj), (jx, yj), (jx, yp - 2)], 'f-out', 'ink')

    f.block(fx, yp, fw, BH, 'a .json', 'in name order', 'tag')
    f.block(ix, yp, iw, BH, 'ddf_index', 'which devices it is for')
    f.block(cx, yp, cw, BH, 'ddf_compile', 'sub-devices, items, bindings, commands')
    f.block(rx, yp, rw, BH, 'the compiled DDF', 'kept with its index entry')
    ym = yp + BH / 2.0
    for a, b in ((fx + fw, ix), (ix + iw, cx), (cx + cw, rx)):
        f.arrow([(a + 2, ym), (b - 2, ym)])

    # what the compile copies in
    gx = cx + 40
    gw = cw - 80
    f.block(gx, yg, gw, 48, 'the generic item of its name', 'as loaded so far, copied in', 'amb')
    f.arrow([(cx + cw / 2.0, yg + 48 + 2), (cx + cw / 2.0, yp - 2)])
    f.text(cx + cw / 2.0 + S2, yg + 48 + 28, 'what the item leaves out', 'f-sub')

    # its JavaScript
    yjs = yp + BH + 48
    f.block(gx, yjs, gw, 48, 'js', 'compiles each eval, script and matchexpr', 'tag')
    f.line([(cx + cw / 2.0, yp + BH + 2), (cx + cw / 2.0, yjs - 2)], 'f-out', 'ink', tail=True)
    f.text(cx + cw / 2.0 + S2, yp + BH + 28, 'source in, program out', 'f-sub')

    ly = f.legend(yjs + 48 + 36, [('amb', 'what decides what a DDF gets'), ('blk', 'a step, a part of ddf'),
                                  ('tag', 'a file, a neighbour')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-loading', build, paths=PATHS, symbols=SYMBOLS))
