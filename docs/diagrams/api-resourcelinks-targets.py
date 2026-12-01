#!/usr/bin/env python3
"""A link's addresses are text: a resource it names deleted, the link stays as it was.

    python3 diagrams/api-resourcelinks-targets.py          # images/api-resourcelinks-targets.png
Brief: api-resourcelinks-targets.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/model/model_resourcelink.c', 'src/api_write/api_write_resourcelink.c']
SYMBOLS = ['ModelResourceLinks_Set', 'links']

BH = 46


def side(f, x, y, title, light_there):
    f.text(x, y + 10, title, 'f-lab')
    y += 26
    h = 2 * BH + 12
    f.block(x, y, 250, h, '/resourcelinks/1', '"/lights/1", "/sensors/2"', 'amb')
    tx = x + 310
    for (addr, there), ty in zip((('/lights/1', light_there), ('/sensors/2', True)), (y, y + BH + 12)):
        f.block(tx, ty, 170, BH, addr, 'there' if there else 'deleted', 'blk' if there else 'gap')
        f.line([(x + 252, ty + BH / 2.0), (tx - 2, ty + BH / 2.0)], 'f-back', 'line')
    return y + h


def build():
    f = figure.Fig(W, 360, 'WHAT A LINK NAMES',
                   'addresses kept as text: the gateway follows none, checks none, changes none')
    y0 = f.top + 8
    end = side(f, MX, y0, 'before', True)
    side(f, MX + 540, y0, 'after DELETE /lights/1', False)
    f.text(MX + 540, end + 26, 'the link unchanged: "/lights/1" still in it, a client\'s to tidy', 'f-sub')
    f.fits('the link unchanged: "/lights/1" still in it, a client\'s to tidy', 'f-sub', W - MX - (MX + 540),
           'the note')
    ly = f.legend(end + 60, [('amb', 'the link'), ('blk', 'a resource there'), ('gap', 'one deleted'),
                             ('back', 'an address in its links')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-resourcelinks-targets', build, paths=PATHS, symbols=SYMBOLS))
