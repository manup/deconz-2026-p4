#!/usr/bin/env python3
"""Which file a name serves: an upload before the shipped file of its name, the shipped one again
once the upload is deleted; and what the scan at start keeps.

    python3 diagrams/graphics-library.py          # images/graphics-library.png
Brief: graphics-library.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
PW, PG = 238, 24          # a panel's width, the gap between two
BH = 46

PATHS = ['src/graphics/graphics_files.c', 'src/graphics/graphics_files.h', 'src/rest/rest_graphics_api.h']
SYMBOLS = ['GraphicsFiles_Scan', 'GraphicsFiles_Where', 'GraphicsFiles_Remove', 'GRAPHICS_FILES_SHIPPED']


def build():
    f = figure.Fig(W, 420, 'WHICH FILE A NAME SERVES',
                   'an upload before the shipped file of its name; the shipped one again once the upload is gone')
    y0 = f.top + 8
    xs = [MX + i * (PW + PG) for i in range(4)]
    titles = ['SHIPPED ONLY', 'UPLOADED OVER IT', 'THE UPLOAD DELETED', 'THE SCAN AT START']
    for x, t in zip(xs, titles):
        f.text(x, y0 + 10, t, 'f-cap')
    ya, yb = y0 + 26, y0 + 26 + BH + 14

    def served(x, y):
        # the file the name serves: an amber edge on the block, shipped or uploaded
        f.rect(x, y, 6, BH, 'f-now', rx=1)

    def pair(x, shipped, upload, notes):
        kind, sub = shipped
        f.block(x, ya, PW, BH, 'plan/house.grph', sub, kind)
        if sub.endswith('served') or sub.endswith('again'):
            served(x, ya)
        if upload:
            kind, sub = upload
            f.block(x, yb, PW, BH, 'plan/house.grph', sub, kind)
            served(x, yb)
        else:
            f.block(x, yb, PW, BH, 'no upload', 'of its name', 'gap')
        for k, line in enumerate(notes):
            f.fits(line, 'f-msg' if k == 0 else 'f-sub', PW, 'the note')
            f.text(x, yb + BH + 26 + k * 17, line, 'f-msg' if k == 0 else 'f-sub')

    pair(xs[0], ('keep', 'shipped: served'), None,
         ['GET: the shipped file', 'DELETE: 403, a shipped file stays'])
    pair(xs[1], ('keep', 'shipped: hidden'), ('blk', 'uploaded: served'),
         ['GET: the upload', 'its PUT told as "changed"'])
    pair(xs[2], ('keep', 'shipped: served again'), None,
         ['DELETE: 200', 'told as "changed", the shipped hash'])

    # the scan: each file checked, a bad one left out, a part file removed
    x = xs[3]
    f.block(x, ya, PW, BH, 'plan/house.grph', 'good: indexed, its SHA-1')
    f.rect(x, yb, PW, BH, 'f-fail', rx=2)
    f.text(x + 12, yb + BH / 2.0 - 3, 'plan/old.grph', 'f-id')
    f.text(x + 12, yb + BH / 2.0 + 13, 'refused by the check: left out', 'f-sub')
    yc = yb + BH + 14
    f.block(x, yc, PW, BH, '.part/in-<tag>.part', 'a run left it: removed', 'gap')

    ly = f.legend(yc + BH + 36, [('keep', 'shipped: under --graphics-root, never written'),
                                 ('blk', 'uploaded or indexed'), ('now', 'its edge: the file the name serves'),
                                 ('gap', 'none, or removed'), ('fail', 'left out')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('graphics-library', build, paths=PATHS, symbols=SYMBOLS))
