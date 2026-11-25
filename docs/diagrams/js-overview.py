#!/usr/bin/env python3
"""The DDF interpreter's parts: compiled once by the DDF loader, run many times by the device layer.

    python3 diagrams/js-overview.py --root <p4>     # images/js-overview.png
Brief: js-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4, D  # noqa: E402

W = 1072
CW = 440                      # one column
LX = MX                       # compile column
RX = W - MX - CW              # run column
BH = 52
HW = (CW - 56) / 2.0          # a half-column block

PATHS = ['src/js/js_lex.c', 'src/js/js_parse.c', 'src/js/js_run.c', 'src/js/js_native.c',
         'src/js/js_value.c', 'src/ddf/ddf_compile.c', 'src/device/device_parse.c',
         'src/base/arena.c', 'src/platform']
SYMBOLS = ['Js_Compile', 'Js_Run', 'JsHost']


def build():
    f = figure.Fig(W, 700, 'DDF JAVASCRIPT',
                   'compiled once when the DDFs load; run each time a device needs a value')

    # ---- the callers, outside
    y0 = f.top + 8
    f.block(LX, y0, CW, BH, 'DDF loader', 'ddf_compile ' + D + ' at startup, before any actor runs', 'tag')
    f.block(RX, y0, CW, BH, 'device layer', 'device_parse ' + D + ' a parse, write, match or command', 'tag')

    # ---- the module
    y1 = y0 + BH + 86
    f.group(MX, y1 - 22, W - 2 * MX, 'src/js/', 'the interpreter')
    lexX, parseX = LX, LX + CW - HW
    runX, natX = RX, RX + CW - HW
    f.block(lexX, y1, HW, BH, 'js_lex', 'tokens')
    f.block(parseX, y1, HW, BH, 'js_parse', 'builds the tree')
    f.block(runX, y1, HW, BH, 'js_run', 'walks the tree')
    f.block(natX, y1, HW, BH, 'js_native', 'built-ins ' + D + ' host objects')

    ym = y1 + BH / 2.0
    f.arrow([(lexX + HW + 1, ym), (parseX - 2, ym)])
    f.arrow([(runX + HW + 1, ym), (natX - 2, ym)])

    # caller arrows, down into the module and back up
    cx = parseX + HW / 2.0
    f.arrow([(cx, y0 + BH + 1), (cx, y1 - 26)])
    f.text(cx + S2, y0 + BH + 30, 'Js_Compile', 'f-msg')
    f.text(cx + S2, y0 + BH + 45, 'once per script', 'f-sub')

    rx = runX + HW / 2.0
    f.line([(rx, y0 + BH + 2), (rx, y1 - 26)], 'f-out', 'ink', tail=True)
    f.text(rx + S2, y0 + BH + 30, 'Js_Run', 'f-msg')
    f.text(rx + S2, y0 + BH + 45, 'a JsHost in, the result out', 'f-sub')

    nx = natX + HW / 2.0
    f.arrow([(nx, y1 - 1), (nx, y0 + BH + 2)])
    f.text(nx + S2, y0 + BH + 30, 'JsHost callbacks', 'f-msg')
    f.text(nx + S2, y0 + BH + 45, 'Item ' + D + ' Attr ' + D + ' R', 'f-sub')
    f.text(nx + S2, y0 + BH + 59, 'ZclFrame ' + D + ' Param', 'f-sub')

    # ---- what they make
    y2 = y1 + BH + 56
    f.block(LX, y2, CW, BH, 'the compiled program',
            'a tree in the DDF arena ' + D + ' read-only after startup', 'amb')
    f.arrow([(parseX + HW / 2.0, y1 + BH + 1), (parseX + HW / 2.0, y2 - 2)])

    f.block(RX, y2, CW, BH, 'scratch arena',
            'the caller\'s ' + D + ' all a run makes ' + D + ' rewound after', 'gap')
    f.arrow([(rx, y1 + BH + 1), (rx, y2 - 2)])
    f.arrow([(nx, y1 + BH + 1), (nx, y2 - 2)])

    # the program, read by every run
    gx = (LX + CW + RX) / 2.0
    f.line([(LX + CW + 1, y2 + BH / 2.0), (gx, y2 + BH / 2.0), (gx, ym), (runX - 2, ym)], 'f-out', 'ink')
    yt = (y1 + BH + y2) / 2.0
    f.text(gx + S2, yt - 2, 'read by', 'f-sub')
    f.text(gx + S2, yt + 12, 'every run', 'f-sub')

    # ---- under both
    y3 = y2 + BH + S4 + 8
    f.block(LX, y3, W - 2 * MX, BH - 8, 'js_value',
            'the values and their conversions: numbers, strings, objects and arrays, all in an arena')
    y4 = y3 + BH - 8 + S3
    f.block(LX, y4, W - 2 * MX, 36, 'base ' + D + ' platform', 'arenas, math, number parsing', 'tag')

    ly = f.legend(y4 + 36 + 34, [('amb', 'made once, shared by every run'), ('blk', 'a part of the module'),
                                  ('tag', 'outside the module'), ('gap', 'the caller\'s memory, for one run')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('js-overview', build, paths=PATHS, symbols=SYMBOLS))
