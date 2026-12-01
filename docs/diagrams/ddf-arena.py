#!/usr/bin/env python3
"""The DDF arena: the generic part at the start, each DDF appended when first asked, a refusal rewound.

    python3 diagrams/ddf-arena.py          # images/ddf-arena.png
Brief: ddf-arena.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/app/main.c', 'src/ddf/ddf_compile.c', 'src/ddf/ddf_load.c']
SYMBOLS = ['MAIN_DDF_ARENA_BYTES', 'Arena_Mark', 'Arena_Rewind', 'Ddf_Compile', 'DDF_LOAD_FULL']

SH = 52
PARTS = [('generic part', 'items, commands, functions', 300, 'blk'),
         ('a plug\'s DDF', 'first asked', 150, 'blk'),
         ('a sensor\'s', 'second', 130, 'blk'),
         ('a light\'s', 'third', 130, 'blk')]


def block(x, y, w, h, name, sub, kind='blk'):
    """A block's SVG, for a part that motion shows or the still alone."""
    box, tn, ts = figure.KIND[kind]
    out = motion.rect(x, y, w, h, box)
    out += motion.text(x + 12, y + h / 2.0 - 3, name, tn)
    if sub:
        out += motion.text(x + 12, y + h / 2.0 + 13, sub, ts)
    return out


def build():
    f = figure.Fig(W, 520, 'THE DDF ARENA',
                   'one block of memory, filled from the start and never freed; a DDF is appended the first time '
                   'it is asked for (not to scale)')
    sy = f.top + 40
    x0, x1 = MX, W - MX
    f.text(x0, sy - 10, '0', 'f-bit')
    f.text(x1, sy - 10, 'MAIN_DDF_ARENA_BYTES, 8 MiB', 'f-bit', 'end')
    f.rect(x0, sy, x1 - x0, SH, 'f-gap')
    xs = []
    x = x0
    for name, sub, w, kind in PARTS:
        f.fits(name, 'f-id', w - 24, 'its block')
        f.fits(sub, 'f-sub', w - 24, 'its block')
        xs.append(x)
        x += w
    top = x
    f.text(top + 12, sy + SH / 2.0 + 4, 'free', 'f-sub')
    f.block(x0, sy, PARTS[0][2], SH, PARTS[0][0], PARTS[0][1], 'blk')
    f.text(x0, sy + SH + 18, 'at the start, before any actor runs', 'f-sub')
    f.hbracket(xs[1], top, sy + SH + 8, 'on the core thread, as devices ask', below=True, cls='f-sub')

    # a refused compile: the bytes it took given back
    ry = sy + SH + 90
    f.group(MX, ry, W - 2 * MX, 'a refused compile', 'Arena_Mark before, Arena_Rewind after: the arena as it was')
    by = ry + 26
    rx = xs[2] + PARTS[2][2]
    f.rect(x0, by, x1 - x0, 40, 'f-gap')
    for (name, sub, w, kind), xx in zip(PARTS[:3], xs):
        f.rect(xx, by, w, 40, 'f-blk')
    f.rect(rx + 0.75, by + 0.75, 180 - 1.5, 40 - 1.5, 'f-owe')
    f.text(rx + 12, by + 25, 'refused half way', 'f-sub')
    f.arrow([(rx + 180, by + 54), (rx + 2, by + 54)])
    note = 'rewound: the next DDF starts here, as after one that ran past the end, FULL'
    f.fits(note, 'f-sub', W - MX - rx, 'the note')
    f.text(rx, by + 74, note, 'f-sub')

    m = motion.Motion(f, 'ddf-arena', period=12)
    m.still(''.join(block(xx, sy, w, SH, name, sub, kind) for (name, sub, w, kind), xx in
                    zip(PARTS[1:], xs[1:])))
    m.at(1.0, 12.0, block(xs[1], sy, PARTS[1][2], SH, PARTS[1][0], PARTS[1][1]))
    m.at(2.6, 12.0, block(xs[2], sy, PARTS[2][2], SH, PARTS[2][0], PARTS[2][1]))
    # a fourth DDF refused: it grows, then is given back
    for i, w in enumerate((40, 80, 120, 160)):
        m.at(4.2 + i * 0.3, 4.5 + i * 0.3, motion.rect(xs[3] + 0.75, sy + 0.75, w - 1.5, SH - 1.5, 'f-owe'), 0)
    m.at(5.4, 6.4, motion.rect(xs[3] + 0.75, sy + 0.75, 158.5, SH - 1.5, 'f-owe') +
         motion.text(xs[3] + 12, sy + SH / 2.0 + 4, 'refused: rewound', 'f-sub'), 0)
    m.at(7.2, 12.0, block(xs[3], sy, PARTS[3][2], SH, PARTS[3][0], PARTS[3][1]))
    f.fits('refused: rewound', 'f-sub', 150, 'the moving label')
    m.at(1.0, 2.6, motion.rect(xs[1], sy, 3, SH, 'f-now', rx=0), 0)
    m.at(2.6, 4.2, motion.rect(xs[2], sy, 3, SH, 'f-now', rx=0), 0)
    m.at(4.2, 7.2, motion.rect(xs[3], sy, 3, SH, 'f-now', rx=0), 0)
    m.at(7.2, 12.0, motion.rect(top, sy, 3, SH, 'f-now', rx=0), 0)

    ly = f.legend(by + 108, [('blk', 'compiled, kept until the stop'), ('owe', 'a refused compile\'s bytes'),
                            ('gap', 'free')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-arena', build, paths=PATHS, symbols=SYMBOLS))
