#!/usr/bin/env python3
"""The http store's memory: objects in chunks from its start, the room above the last a writer's,
the live objects slid down over freed ones when a writer begins, their ids the same.

    python3 diagrams/http-store.py          # images/http-store.png
Brief: http-store.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
X0, CH = 210, 15           # the memory's start, a chunk
NCH = 55                   # chunks drawn
RH, RG = 40, 34            # a row's height, the gap

PATHS = ['src/http/http_store.c', 'src/http/http_store.h']
SYMBOLS = ['HttpStore_Begin', 'HttpStore_Commit', 'HttpStore_Release', 'HttpStore_Read', 'HTTP_STORE_CHUNK']

# each row: (title, sub, [(first chunk, chunks, name, kind)], top)
ROWS = [
    ('four live', 'answers and events', [(0, 4, 'A · 3', 'blk'), (4, 3, 'B · 7', 'blk'), (7, 6, 'C · 5', 'blk'),
                                          (13, 3, 'D · 9', 'blk')], 16),
    ('B, D let go', 'by their last readers', [(0, 4, 'A · 3', 'blk'), (4, 3, 'freed', 'gap'),
                                               (7, 6, 'C · 5', 'blk'), (13, 3, 'freed', 'gap')], 16),
    ('Begin', 'a writer comes', [(0, 4, 'A · 3', 'blk'), (4, 6, 'C · 5', 'blk'),
                                 (10, NCH - 10, 'all the room above: the writer\'s', 'amb')], 10),
    ('Commit', '5 chunks kept', [(0, 4, 'A · 3', 'blk'), (4, 6, 'C · 5', 'blk'), (10, 5, 'E · 11', 'blk')], 15),
]


def X(c):
    return X0 + c * CH


def block(c, n, name, kind, y):
    cls = {'blk': 'f-blk', 'gap': 'f-gap', 'amb': 'f-amb'}[kind]
    text = {'blk': 'f-num', 'gap': 'f-sub', 'amb': 'f-asub'}[kind]
    return motion.rect(X(c), y, n * CH, RH, cls, rx=2) + motion.text(X(c) + 6, y + RH / 2.0 + 4, name, text)


def build():
    f = figure.Fig(W, 560, 'THE STORE',
                   'bodies in chunks from the start, reached by id; a writer begins above the last, sliding '
                   'live ones down over freed ones')
    y0 = f.top + 24
    f.text(X(0), y0 - 6, '0', 'f-bit')
    f.text(X(NCH), y0 - 6, 'its end', 'f-bit', 'end')
    ys = []
    for i, (title, sub, objs, top) in enumerate(ROWS):
        y = y0 + i * (RH + RG)
        ys.append(y)
        f.text(MX, y + RH / 2.0 - 2, title, 'f-lab')
        f.text(MX, y + RH / 2.0 + 13, sub, 'f-sub')
        f.rect(X(0), y, NCH * CH, RH, 'f-none', rx=2)
        for c, n, name, kind in objs:
            f.fits(name, {'blk': 'f-num', 'gap': 'f-sub', 'amb': 'f-asub'}[kind], n * CH - 10, 'the object')
            if kind == 'amb':
                f.raw(block(c, n, name, 'gap', y))
            else:
                f.raw(block(c, n, name, kind, y))
        f.raw('<path class="f-br" d="M%g %g V%g"/>' % (X(top), y - 5, y + RH + 5))
        f.text(X(top) + 3, y + RH + 14, 'top', 'f-bit')

    # the writer's room: amber in the still; in motion, lit while the writer holds the store
    room = block(10, NCH - 10, ROWS[2][2][2][2], 'amb', ys[2])

    cy = ys[-1] + RH + 50
    f.group(MX, cy, W - 2 * MX, 'now', 'A · 3: an object and its id')
    m = motion.Motion(f, 'http-store', period=13)
    m.still(room)
    m.still(motion.text(MX, cy + 30, 'C moved, its id did not: a reader holds an id, never a pointer', 'f-msg'))
    m.still(motion.text(MX, cy + 48, 'it copies a piece out under a short lock, so nothing moves while it copies',
                        'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, cy + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, cy + 48, words, 'f-sub'), 0)

    def row(i, t0, t1):
        m.at(t0, t1, motion.rect(X(0) - 14, ys[i], 6, RH, 'f-now', rx=1))

    row(0, 0.2, 3.0)
    say(0.2, 3.0, 'four bodies', 'each written by a handler on its thread, kept as an id the http actor reads')
    row(1, 3.0, 6.0)
    say(3.0, 6.0, 'B and D let go', 'sent, or never sent: their room is not taken back yet')
    row(2, 6.0, 9.8)
    say(6.0, 9.8, 'a writer begins', 'D, freed at the top, is let go; C slides down over B\'s room; C is still 5')
    c_row1 = block(7, 6, 'C · 5', 'blk', ys[1])
    m.travel([(0, 0), (X(4) - X(7), ys[2] - ys[1])], 6.4, 7.6,
             '<g>%s</g>' % c_row1.replace('f-blk', 'f-now').replace('f-num', 'f-aid'))
    m.at(7.6, 9.8, room)
    row(3, 9.8, 12.8)
    say(9.8, 12.8, 'committed', 'what it wrote kept as E, id 11; the store is the next writer\'s')

    ly = f.legend(cy + 84, [('blk', 'a live object'), ('gap', 'freed, not yet taken back'),
                            ('amb', 'the room a writer is given'), ('none', 'free')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('http-store', build, paths=PATHS, symbols=SYMBOLS))
