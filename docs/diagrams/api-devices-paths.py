#!/usr/bin/env python3
"""The paths of /devices as a tree, each with its methods; the new ones in amber.

    python3 diagrams/api-devices-paths.py --root <deconz-2026-p4>     # images/api-devices-paths.png
Brief: api-devices-paths.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4, D  # noqa: E402

W = 780
BH = 46
STEP = BH + 18          # one row of the tree
INDENT = 40
MCOL = 420              # the methods' column
TCOL = MCOL + 102        # what each method does

# (depth, path, methods, what, new)
ROWS = [
    (0, '/api/<apikey>/devices', ['GET'], ['every device\'s uniqueid'], False),
    (1, '/<uniqueid>', ['GET', 'DELETE'], ['a device and its sub-devices', 'delete it'], False),
    (2, '/introspect', ['GET'], ['{"introspect": false}'], False),
    (2, '/<item>/introspect', ['GET'], ['an item\'s type, a switch\'s buttons'], False),
    (2, '/subdevices/<subdevice>/commands', ['GET', 'POST'],
     ['the commands it is offered', 'send commands as one request'], True),
    (2, '/neighbors', ['GET'], ['its neighbour table'], True),
    (2, '/position', ['GET', 'PUT'], ['its place on the map', 'pin it, or let it go'], True),
    (1, '/requests', ['WebSocket'], ['each request\'s handled event'], True),
    (2, '/<id>', ['GET', 'DELETE'], ['an open request', 'cancel it'], True),
]

PATHS = ['src/rest/rest_devices.c', 'src/rest/rest_devices_api.c']
SYMBOLS = ['devices', 'subdevices', 'commands', 'neighbors', 'position', 'requests', 'handled', 'introspect']


def build():
    f = figure.Fig(W, 600, 'THE PATHS OF /devices',
                   'amber paths are new in this server; the others are deCONZ v2\'s')
    y = f.top + 8
    tops = {}
    for depth, path, methods, what, new in ROWS:
        x = MX + depth * INDENT
        w = MCOL - S4 - x
        f.block(x, y, w, BH, path, None, 'amb' if new else 'blk')
        # the tree line from the nearest row above of one depth less
        if depth > 0:
            px, py = tops[depth - 1]
            lx = px + 18
            f.line([(lx, py), (lx, y + BH / 2.0), (x - 1, y + BH / 2.0)], 'f-rule')
        tops[depth] = (x, y + BH)
        # the methods, each a chip with what it does beside it
        n = len(methods)
        for i, (m, t) in enumerate(zip(methods, what)):
            cy = y + (BH - n * 22 - (n - 1) * 2) / 2.0 + i * 24
            f.chip(MCOL, cy, m, h=20)
            f.text(TCOL, cy + 14, t, 'f-sub')
            f.fits(t, 'f-sub', W - MX - TCOL, 'the row %r' % path)
        y += STEP

    ly = f.legend(y + 16, [('blk', 'deCONZ v2\'s path'), ('amb', 'new in this server'),
                           ('tag', 'a method')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-devices-paths', build, paths=PATHS, symbols=SYMBOLS))
