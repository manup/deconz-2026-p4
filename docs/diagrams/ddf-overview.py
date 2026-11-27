#!/usr/bin/env python3
"""ddf in one picture: three sources read once at start, one read-only result, its readers.

    python3 diagrams/ddf-overview.py --root <deconz-2026-p4>    # images/ddf-overview.png
Brief: ddf-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4, D  # noqa: E402

W = 1072
BH = 52
X0, X1 = 48, 788            # the module's column
JX, JW = 874, 150           # js, beside the compile
PATHS = ['src/ddf/ddf_scan.c', 'src/ddf/ddf_index.c', 'src/ddf/ddf_compile.c', 'src/ddf/ddf_items.c',
         'src/ddf/ddf_commands.c', 'src/ddf/ddf_quirks.c', 'src/js', 'devices/generic/items',
         'devices/generic/commands', 'devices/quirks', 'src/device/device_match.c', 'src/zcl_server/zcl_server.c',
         'src/rest/rest_devices.c', 'src/webapp/stats_actor.c']


def down(f, x, y0, y1, label=None, sub=None):
    f.arrow([(x, y0 + 2), (x, y1 - 2)])
    if label:
        f.text(x + S2, (y0 + y1) / 2.0 + (0 if sub else 4), label, 'f-msg')
    if sub:
        f.text(x + S2, (y0 + y1) / 2.0 + 14, sub, 'f-sub')


def band(f, y0, y1, label):
    """A band whose name sits at the right, clear of the arrows that cross its top."""
    f.band(MX, y0, W - 2 * MX, y1 - y0)
    f.text(W - MX - S2, y0 + 14, label, 'f-cap', 'end')


def build():
    f = figure.Fig(W, 900, 'DDF',
                   'device descriptions, read once before any actor runs; read-only for the rest of the run')

    # ---- the sources
    ys = f.top + 8
    f.block(48, ys, 232, BH, "legacy deCONZ's DDFs", 'its devices/ directory, or --ddf-root', 'keep')
    f.block(304, ys, 232, BH, "the user's DDFs", '<appdata>/devices/', 'tag')
    f.block(560, ys, 228, BH, 'devices/', "generic/, quirks/: this tree's, built in", 'tag')

    # ---- at start
    bt = ys + BH + 40
    ya = bt + 52
    yb = ya + BH + 60
    bb = yb + BH + 20
    band(f, bt, bb, 'AT START, BEFORE ANY ACTOR RUNS')
    f.group(X0, bt + 26, X1 - X0, 'src/ddf/')

    f.block(48, ya, 488, BH, 'ddf_scan', 'walks a directory in name order, one file at a time')
    f.block(560, ya, 228, BH, 'items ' + D + ' commands ' + D + ' quirks', 'ddf_*: load the built-in files')
    down(f, 164, ys + BH, ya)
    down(f, 420, ys + BH, ya)
    down(f, 674, ys + BH, ya)

    f.block(48, yb, 200, BH, 'ddf_index', 'which DDF is for which device')
    f.block(272, yb, 516, BH, 'ddf_compile', 'a DDF into structs, its generic items merged in')
    down(f, 148, ya + BH, yb, '1 identity')
    down(f, 420, ya + BH, yb, '2 the whole DDF')
    down(f, 674, ya + BH, yb, 'generic items, commands')

    f.block(JX, yb, JW, BH, 'js', 'the interpreter', 'tag')
    ym = yb + BH / 2.0
    f.line([(X1 + 2, ym), (JX - 2, ym)], 'f-out', 'ink', tail=True)
    f.text((X1 + JX) / 2.0, ym - 7, 'scripts', 'f-sub', 'middle')
    f.text((X1 + JX) / 2.0, ym + 15, 'programs', 'f-sub', 'middle')

    # ---- the result
    yr = bb + 40
    f.block(48, yr, X1 - 48, BH + 4, 'the loaded DDFs',
            'the index ' + D + ' generic items and commands ' + D + ' compiled DDFs ' + D + ' quirks', 'amb')
    down(f, 148, yb + BH, yr)
    down(f, 530, yb + BH, yr)
    f.text(X1 + S4, yr + 24, 'never written again', 'f-sub')
    f.text(X1 + S4, yr + 38, 'until the program stops', 'f-sub')

    # ---- on the core thread
    ct = yr + BH + 4 + 40
    yu = ct + 34
    cb = yu + BH + 20
    band(f, ct, cb, 'CORE THREAD')
    f.block(48, yu, 232, BH, 'device layer ' + D + ' zcl_server', 'follow its DDF; answer by its quirk', 'tag')
    f.block(304, yu, 232, BH, 'REST API', "lists a resource's commands", 'tag')
    f.block(560, yu, 228, BH, 'stats page', 'shows what was loaded', 'tag')
    for x in (164, 420, 674):
        down(f, x, yr + BH + 4, yu)

    ly = f.legend(cb + 34, [('amb', 'the subject: what ddf leaves behind'), ('blk', 'a part of ddf'),
                            ('tag', 'a neighbour or a source'), ('keep', "legacy's files, never edited"),
                            ('band', 'when or where it runs')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-overview', build, paths=PATHS))
