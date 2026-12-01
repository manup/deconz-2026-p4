#!/usr/bin/env python3
"""A DDF's item merged with the generic item of its name: what it leaves out is the generic item's.

    python3 diagrams/ddf-merge.py          # images/ddf-merge.png
Brief: ddf-merge.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/ddf/ddf_compile.c', 'devices/generic/items/state_temperature_item.json']
SYMBOLS = ['Ddf_Compile', 'DdfGeneric_Item', 'DDF_FN_ABSENT']

# field, the DDF's item, the generic item, which the compiled item takes ('d' DDF, 'g' generic)
ROWS = [
    ('parse', '', 'zcl:attr 0x0402 0x0000, eval', 'g'),
    ('read', 'zcl:attr 0x0402 0x0000, ep 1', '', 'd'),
    ('write', '', '', '-'),
    ('refresh.interval', '300', '', 'd'),
    ('access', '', 'R', 'g'),
    ('public', '', 'true', 'g'),
    ('default', '', '0', 'g'),
    ('datatype', '', 'Int16', 'g'),
]

LW = 150
CG = 40
CW = (W - 2 * MX - LW - 2 * CG) / 3.0
RH, RG = 30, 6


def build():
    f = figure.Fig(W, 640, 'AN ITEM MERGED',
                   'whatever a DDF\'s item leaves out comes from the generic item of its name, as deCONZ v2 '
                   'merges them')
    cx = [MX + LW + i * (CW + CG) for i in range(3)]
    hy = f.top + 16
    heads = [('the DDF\'s item', 'state/temperature, as written'),
             ('the generic item', 'state_temperature_item.json'),
             ('the compiled item', 'what the device layer follows')]
    for x, (name, sub) in zip(cx, heads):
        f.text(x, hy, name, 'f-lab')
        f.text(x, hy + 16, sub, 'f-sub')
    y0 = hy + 34
    cells = []
    for i, (field, ddf, gen, take) in enumerate(ROWS):
        y = y0 + i * (RH + RG)
        f.text(MX, y + RH / 2.0 + 4, field, 'f-lab')
        out = ddf if take == 'd' else gen if take == 'g' else ''
        for k, (x, v) in enumerate(zip(cx, [ddf, gen, out])):
            if v:
                kind = 'blk'
                f.fits(v, 'f-msg', CW - 2 * S2, 'a cell')
                f.rect(x, y, CW, RH, 'f-blk')
                f.text(x + S2, y + RH / 2.0 + 4, v, 'f-msg')
            else:
                f.rect(x + 0.75, y + 0.75, CW - 1.5, RH - 1.5, 'f-gap')
                f.text(x + S2, y + RH / 2.0 + 4, 'not stated' if k < 2 else 'none', 'f-sub')
        if take == 'g':
            f.rect(cx[2], y, 4, RH, 'f-now', rx=0)
        cells.append((y, take, out))
        if take == 'g':
            f.arrow([(cx[1] + CW + 2, y + RH / 2.0), (cx[2] - 2, y + RH / 2.0)])
    yb = y0 + len(ROWS) * (RH + RG)

    ry = yb + 24
    f.group(MX, ry, W - 2 * MX, 'what is taken', 'ddfMerge')
    rules = ['the parse, read and write functions, the refresh interval and the default: only when the item is '
             'not static',
             'access and public: whenever the item leaves them out',
             'the datatype, the implicit and managed flags, and whether it is kept: always the generic item\'s']
    for i, r in enumerate(rules):
        f.fits(r, 'f-sub', W - 2 * MX - 16, 'a rule')
        f.text(MX, ry + 30 + i * 18, r, 'f-sub')

    m = motion.Motion(f, 'ddf-merge', period=12)
    t = 0.6
    for i, (y, take, out) in enumerate(cells):
        if take != 'g':
            continue
        pts = [(cx[1] + CW + 2, y + RH / 2.0), (cx[2] - 2, y + RH / 2.0)]
        m.travel(pts, t, t + 0.5)
        m.at(t + 0.5, 11.4, motion.rect(cx[2], y, CW, RH, 'f-now'))
        m.at(t + 0.5, 11.4, motion.text(cx[2] + S2, y + RH / 2.0 + 4, out, 'f-aid'))
        t += 1.4

    ly = f.legend(ry + 30 + 3 * 18 + 22, [('blk', 'stated'), ('gap', 'not stated'),
                                          ('now', 'taken from the generic item')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-merge', build, paths=PATHS, symbols=SYMBOLS))
