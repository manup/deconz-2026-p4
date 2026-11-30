#!/usr/bin/env python3
"""Loading: the order of the start, then the path of one DDF through load and compile when it is asked for.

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
STEPS = [('1 constants', "deCONZ v2's, then the user's", 'blk'),
         ('2 generic items', "built in, then the user's", 'blk'),
         ('3 commands, functions', "built in, then the user's", 'blk'),
         ('4 quirks', 'built in', 'blk'),
         ('5 the DDFs indexed', "deCONZ v2's, then the user's", 'blk')]
PATHS = ['src/app/main.c', 'src/ddf/ddf_items.c', 'src/ddf/ddf_commands.c', 'src/ddf/ddf_scan.c',
         'src/ddf/ddf_index.c', 'src/ddf/ddf_load.c', 'src/ddf/ddf_compile.c', 'src/device/device_match.c']
SYMBOLS = ['DdfScan_Constants', 'DdfItems_Load', 'DdfScan_Items', 'DdfCommands_Load', 'DdfScan_Commands',
           'DdfQuirks_Load', 'DdfScan_Directory', 'DdfIndex_AddFile', 'DdfLoad_Device', 'Ddf_Compile']


def build():
    f = figure.Fig(W, 700, 'LOADING THE DDFS',
                   'at the start, the generic part and every DDF\'s identity; a DDF compiled when a device '
                   'first asks for it')

    # ---- the order
    y = f.top + 10
    f.text(MX, y, 'AT THE START, IN THIS ORDER', 'f-cap')
    ys = y + 16
    xs = [MX + i * (SW + G) for i in range(5)]
    for (name, sub, kind), x in zip(STEPS, xs):
        f.block(x, ys, SW, BH, name, sub, kind)
    for a, b in zip(xs, xs[1:]):
        f.arrow([(a + SW + 2, ys + BH / 2.0), (b - 2, ys + BH / 2.0)])

    # ---- one DDF, asked for
    yc = ys + BH + 56
    yg = yc + 18
    yp = yg + 48 + 48

    fx, fw = MX, 128
    ix, iw = fx + fw + 32, 212
    f.text(ix, yc, 'A DDF, THE FIRST TIME A DEVICE\'S MATCH ASKS FOR IT', 'f-cap')
    cx, cw = ix + iw + 32, 332
    rx = cx + cw + 32
    rw = W - MX - rx

    # the index of step 5 names the file
    j5 = xs[4] + SW / 2.0
    jx = fx + fw / 2.0
    yj = yc - 22
    f.line([(j5, ys + BH + 2), (j5, yj), (jx, yj), (jx, yp - 2)], 'f-out', 'ink')
    f.text(j5 - S2, yj - 6, 'its entry: path, length, hash', 'f-sub', 'end')

    f.block(fx, yp, fw, BH, 'its .json', 'read again', 'tag')
    f.block(ix, yp, iw, BH, 'ddf_load', 'refused when its text changed')
    f.block(cx, yp, cw, BH, 'ddf_compile', 'sub-devices, items, bindings, commands')
    f.block(rx, yp, rw, BH, 'the compiled DDF', 'kept until the stop', 'blk')
    ym = yp + BH / 2.0
    for a, b in ((fx + fw, ix), (ix + iw, cx), (cx + cw, rx)):
        f.arrow([(a + 2, ym), (b - 2, ym)])

    # what the compile copies in
    gx = cx + 40
    gw = cw - 80
    f.block(gx, yg, gw, 48, 'the generic item of its name', "all of them, the user's too", 'amb')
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
