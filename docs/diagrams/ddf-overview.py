#!/usr/bin/env python3
"""ddf in one picture: three sources indexed at start, each DDF compiled on the core thread when asked, its readers.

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
PATHS = ['src/ddf/ddf_scan.c', 'src/ddf/ddf_index.c', 'src/ddf/ddf_load.c', 'src/ddf/ddf_reader.c',
         'src/ddf/ddf_compile.c', 'src/ddf/ddf_items.c', 'src/ddf/ddf_commands.c', 'src/ddf/ddf_functions.c',
         'src/ddf/ddf_quirks.c', 'src/js', 'devices/generic/items', 'devices/generic/commands', 'devices/quirks',
         'src/device/device_match.c', 'src/zcl_server/zcl_server.c', 'src/rest/rest_devices.c',
         'src/webapp/stats_actor.c']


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
    f = figure.Fig(W, 960, 'DDF',
                   'device descriptions: indexed before any actor runs, each compiled on the core thread '
                   'when a device first asks for it')

    # ---- the sources
    ys = f.top + 8
    f.block(48, ys, 232, BH, "legacy deCONZ's DDFs", 'its devices/ directory, or --ddf-root', 'keep')
    f.block(304, ys, 232, BH, "the user's DDFs", '<appdata>/devices/', 'tag')
    f.block(560, ys, 228, BH, 'devices/', "generic/, quirks/: built in", 'tag')

    # ---- at start
    bt = ys + BH + 40
    ya = bt + 52
    yb = ya + BH + 60
    bb = yb + BH + 20
    band(f, bt, bb, 'AT START, BEFORE ANY ACTOR RUNS')
    f.group(X0, bt + 26, X1 - X0, 'src/ddf/')

    f.block(48, ya, 488, BH, 'ddf_scan', 'constants, the user\'s generic files, every DDF in name order')
    f.block(560, ya, 228, BH, 'ddf_items, _commands,', '_functions, _quirks: built in')
    down(f, 164, ys + BH, ya)
    down(f, 420, ys + BH, ya)
    down(f, 674, ys + BH, ya)

    f.block(48, yb, 340, BH, 'ddf_index', 'which DDF is for which device, read-only')
    f.block(412, yb, 376, BH, 'the generic part', 'items, commands, quirks: read-only')
    down(f, 218, ya + BH, yb, 'identities')
    down(f, 474, ya + BH, yb, 'generic files')
    down(f, 674, ya + BH, yb)

    # ---- on the core thread
    ct = bb + 40
    yu = ct + 34
    yl = yu + BH + 60
    yr = yl + BH + 60
    cb = yr + BH + 4 + 20
    band(f, ct, cb, 'CORE THREAD')
    f.block(48, yu, 232, BH, 'device layer ' + D + ' zcl_server', 'match a device; follow its DDF', 'tag')
    f.block(304, yu, 232, BH, 'REST API', "lists a resource's commands", 'tag')
    f.block(560, yu, 228, BH, 'stats page', 'shows the compiles', 'tag')
    down(f, 218, yb + BH, yu, 'the match')

    f.block(48, yl, 740, BH, 'ddf_load', 'a DDF the first time a match asks: its file read again, refused when changed, '
            'compiled with the generic part')
    down(f, 164, yu + BH, yl, 'asks')

    f.block(JX, yl, JW, BH, 'js', 'the interpreter', 'tag')
    ym = yl + BH / 2.0
    f.line([(X1 + 2, ym), (JX - 2, ym)], 'f-out', 'ink', tail=True)
    f.text((X1 + JX) / 2.0, ym - 7, 'scripts', 'f-sub', 'middle')
    f.text((X1 + JX) / 2.0, ym + 15, 'programs', 'f-sub', 'middle')

    f.block(48, yr, X1 - 48, BH + 4, 'the compiled DDFs',
            'ddf_compile\'s structs, the generic items merged in, in the DDF arena', 'amb')
    down(f, 418, yl + BH, yr, 'compiles once')
    f.text(X1 + S4, yr + 24, 'kept, never written again,', 'f-sub')
    f.text(X1 + S4, yr + 38, 'until the program stops', 'f-sub')

    ly = f.legend(cb + 34, [('amb', 'the subject: what ddf compiles'), ('blk', 'a part of ddf'),
                            ('tag', 'a neighbour or a source'), ('keep', "legacy's files, never edited"),
                            ('band', 'when or where it runs')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-overview', build, paths=PATHS))
