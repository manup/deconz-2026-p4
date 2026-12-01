#!/usr/bin/env python3
"""The graphics module and its neighbours: the REST actor that calls it, the files it keeps, the
http actor that writes an upload's part file, and the web app that draws a file.

    python3 diagrams/graphics-overview.py          # images/graphics-overview.png
Brief: graphics-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import S1, S2, S3, S4  # noqa: E402

W = 1072
XB, BW = 24, 160          # the browser
XI, IW = 244, 150         # the io thread
XC, CW = 454, 220         # the core thread
XD, DW = 800, 248         # on disk
XBUS = XD - 22            # the library's line to its files
PAD = 12
BH = 52

PATHS = ['src/graphics/graphics_files.c', 'src/graphics/graphics_check.c', 'src/rest/rest_graphics_api.c',
         'src/http/http_actor.c', 'webapp/js/grph.js']
SYMBOLS = ['GraphicsFiles_Scan', 'GraphicsFiles_Put', 'GraphicsCheck_Feed', 'RestGraphicsApi_Call']


def build():
    f = figure.Fig(W, 600, 'THE GRAPHICS MODULE',
                   'a library of checked files, called on the core thread; drawing a file is the web app\'s')
    r1 = f.top + 40
    r2 = r1 + BH + 40
    r3 = r2 + BH + 40
    bot = r3 + BH

    f.band(XB - PAD, r1 - 30, BW + 2 * PAD, bot + PAD - (r1 - 30), 'BROWSER')
    f.band(XI - PAD, r1 - 30, IW + 2 * PAD, bot + PAD - (r1 - 30), 'IO THREAD')
    f.band(XC - PAD, r1 - 30, CW + 2 * PAD, bot + PAD - (r1 - 30), 'CORE THREAD')
    f.group(XD, r1 - 16, DW, 'on disk')

    f.block(XB, r1, BW, r3 + BH - r1, 'web app', 'grph.js draws a file', 'tag')
    f.text(XB + S3, r1 + (r3 + BH - r1) / 2.0 + 27, 'and refuses the same', 'f-sub')
    f.text(XB + S3, r1 + (r3 + BH - r1) / 2.0 + 41, 'files as the check', 'f-sub')
    f.block(XI, r1, IW, r3 + BH - r1, 'http actor', '/graphics, passed on', 'tag')
    f.block(XC, r1, CW, BH, 'REST actor', '/graphics: list, get, put, delete', 'tag')
    f.block(XC, r2, CW, BH, 'graphics_files', 'the library: name, size, SHA-1')
    f.block(XC, r3, CW, BH, 'graphics_check', "a file's structure, in pieces", 'amb')
    f.block(XD, r1, DW, BH, '--graphics-root', 'the files it comes with; none by default', 'keep')
    f.block(XD, r2, DW, BH, '<appdata>/graphics', 'uploads: <kind>/<name>.grph')
    f.block(XD, r3, DW, BH, '.part/in-<tag>.part', 'an upload while its body comes')

    # the browser and the server
    y = r1 + BH / 2.0
    f.line([(XB + BW + 2, y), (XI - 2, y)], 'f-out', 'ink', tail=True)
    f.text((XB + BW + XI) / 2.0, y - 8, 'HTTP', 'f-sub', 'middle')
    f.line([(XI + IW + 2, y), (XC - 2, y)], 'f-out', 'ink', tail=True)
    f.text((XI + IW + XC) / 2.0, y - 8, 'messages', 'f-sub', 'middle')

    # the REST actor calls the library, the library its check
    x = XC + CW / 2.0
    f.arrow([(x, r1 + BH + 2), (x, r2 - 2)])
    f.text(x + S2, (r1 + BH + r2) / 2.0 + 4, 'plain calls', 'f-sub')
    f.arrow([(x, r2 + BH + 2), (x, r3 - 2)])
    f.text(x + S2, (r2 + BH + r3) / 2.0 + 4, 'each file read, fed in pieces', 'f-sub')

    # the library on disk
    y = r2 + BH / 2.0
    f.line([(XC + CW + 2, y), (XD - 2, y)], 'f-out', 'ink')
    f.text(XC + CW + S1, y - 8, 'scan, put, remove', 'f-sub')
    f.line([(XBUS, y), (XBUS, r1 + BH / 2.0), (XD - 2, r1 + BH / 2.0)], 'f-out', 'ink')
    f.line([(XBUS, y), (XBUS, r3 + BH / 2.0), (XD - 2, r3 + BH / 2.0)], 'f-out', 'ink')

    # the http actor writes an upload's part file, under the core thread
    yb = bot + PAD + 22
    f.line([(XI + IW / 2.0, r3 + BH + 2), (XI + IW / 2.0, yb), (XD + DW / 2.0, yb), (XD + DW / 2.0, r3 + BH + 2)],
           'f-out', 'ink')
    f.text(XI + IW / 2.0 + S3, yb - 6, 'the body written as it comes, once the REST actor took it', 'f-sub')

    ly = f.legend(yb + 40, [('amb', 'the check the web app\'s reader shares'), ('blk', 'a part of the module, its files'),
                            ('tag', 'outside the module'), ('keep', 'shipped: never written'),
                            ('band', 'where it runs'), ('out', 'a call, a message, a file written')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('graphics-overview', build, paths=PATHS, symbols=SYMBOLS))
