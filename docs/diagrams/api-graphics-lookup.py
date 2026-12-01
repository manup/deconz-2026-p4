#!/usr/bin/env python3
"""Which file a name gives: an upload before the library's file of its name; deleting the upload
shows the library's again, and the library's own file stays.

    python3 diagrams/api-graphics-lookup.py          # images/api-graphics-lookup.png
Brief: api-graphics-lookup.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/graphics/graphics_files.c', 'src/graphics/graphics_files.h', 'src/rest/rest_graphics_api.c']
SYMBOLS = ['GraphicsFiles_Where', 'GraphicsFiles_Remove', 'GRAPHICS_FILES_SHIPPED', 'shipped', 'uploaded']

# (name, has upload, has shipped, what DELETE does)
COLS = [
    ('light/bulb-e27', False, True, ('403', 'only shipped: it stays')),
    ('plan/upstairs', True, False, ('deleted', 'the name gone: 404')),
    ('plan/ground', True, True, ('changed', 'the shipped one again')),
]
CW, CG = 270, 34
BH = 50


def build():
    f = figure.Fig(W, 520, 'WHICH FILE A NAME GIVES',
                   'an upload is served before the library\'s file of its name; deleting it shows that again')
    lx = MX
    x0 = MX + 100
    y0 = f.top + 8
    yg = y0 + 34             # GET
    yu = yg + 66             # the uploads
    ys = yu + BH + 26        # the library
    yd = ys + BH + 54        # DELETE
    f.text(lx, yu + BH / 2.0 + 4, 'uploads', 'f-lab')
    f.text(lx, ys + BH / 2.0 + 4, 'library', 'f-lab')
    f.text(lx, yd + BH / 2.0 + 4, 'DELETE', 'f-lab')
    f.text(lx, yd + BH / 2.0 + 20, 'what it gives', 'f-sub')
    for i, (name, up, sh, (verdict, why)) in enumerate(COLS):
        x = x0 + i * (CW + CG)
        cx = x + CW / 2.0
        f.text(cx, y0 + 10, name, 'f-id', 'middle')
        f.chip(cx - 26, yg - 4, 'GET', h=22)
        if up:
            f.block(x, yu, CW, BH, name + '.grph', 'served', 'amb')
        else:
            f.block(x, yu, CW, BH, 'none', None, 'gap', center=True)
        if sh:
            f.block(x, ys, CW, BH, name, 'shipped' if not up else 'shipped, hidden by the upload',
                    'amb' if not up else 'blk')
        else:
            f.block(x, ys, CW, BH, 'none', None, 'gap', center=True)
        target = yu if up else ys
        ax = x + 22
        f.arrow([(cx, yg + 18 + 2), (cx, yg + 34), (ax, yg + 34), (ax, target - 2)])
        f.block(x, yd, CW, BH, verdict, why, 'tag')
        f.line([(cx, ys + BH + 2), (cx, yd - 2)], 'f-back', 'line')
    yb = yd + BH + 26
    f.text(MX, yb, 'each upload or delete sends its added, changed or deleted event to a socket that asked for '
           'them', 'f-sub')
    f.fits('each upload or delete sends its added, changed or deleted event to a socket that asked for them',
           'f-sub', W - 2 * MX, 'the note')
    ly = f.legend(yb + 32, [('amb', 'what GET serves'), ('blk', 'there, not served'), ('gap', 'none'),
                            ('out', 'where GET looks'), ('back', 'what a DELETE of the upload gives')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-graphics-lookup', build, paths=PATHS, symbols=SYMBOLS))
