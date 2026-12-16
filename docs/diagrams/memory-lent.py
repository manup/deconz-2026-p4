#!/usr/bin/env python3
"""Lent memory: one owner at a time. A body slot lent by the io thread to the REST actor, a save
lent by the core actor to the store; the lender touches neither until it is given back.

    python3 diagrams/memory-lent.py          # images/memory-lent.png
Brief: memory-lent.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/http/http_msg.h', 'src/http/http_actor.c', 'src/store/store.h', 'src/core/core_actor.c', 'src/core/core.c']
SYMBOLS = ['HTTP_M_REQUEST', 'HTTP_M_ANSWER', 'STORE_M_JOB', 'STORE_M_JOB_DONE']

LX = MX + 150                        # the lanes start here
LW = W - MX - LX
LH = 30
CASES = [('a body slot', 'io thread', 'core thread', 'HTTP_M_REQUEST', "the slot's number",
          'HTTP_M_ANSWER', 'the slot back', 'fills it with the body', "the REST actor's: copied out, parsed"),
         ('a save', 'core thread', 'store thread', 'STORE_M_JOB', "the job's address",
          'STORE_M_JOB_DONE', 'after the commit', 'fills it: rows, items', "the store's: written in its job")]
T = [0.0, 0.28, 0.72, 1.0]           # owner's, lent, owner's again: where each phase starts and ends


def build():
    f = figure.Fig(W, 560, 'LENT MEMORY',
                   'one owner at a time: the lender touches it again only once it is given back')
    y = f.top + 20
    paths = []
    for name, lender, borrower, out, outsub, back, backsub, fill, use in CASES:
        f.text(MX, y + 4, name, 'f-msg')
        ly0, ly1 = y + 20, y + 20 + LH + 40
        f.text(MX, ly0 + LH / 2.0 + 4, lender, 'f-sub')
        f.text(MX, ly1 + LH / 2.0 + 4, borrower, 'f-sub')
        f.line([(LX, ly0 + LH / 2.0), (W - MX, ly0 + LH / 2.0)], 'f-life')
        f.line([(LX, ly1 + LH / 2.0), (W - MX, ly1 + LH / 2.0)], 'f-life')
        xa, xb, xc, xd = [LX + t * LW for t in T]
        f.block(xa, ly0, xb - xa, LH, fill, None, 'blk', center=True)
        f.block(xb, ly1, xc - xb, LH, use, None, 'amb', center=True)
        f.block(xc, ly0, xd - xc, LH, "the lender's again", None, 'blk', center=True)
        f.rect(xb, ly0, xc - xb, LH, 'f-gap')
        f.text((xb + xc) / 2.0, ly0 + LH / 2.0 + 4, 'not touched', 'f-sub', 'middle')
        a = [(xb, ly0 + LH + 1), (xb, ly1 - 2)]
        b = [(xc, ly1 - 1), (xc, ly0 + LH + 2)]
        f.arrow(a)
        f.arrow(b, back=True)
        f.text(xb + S2, ly0 + LH + 18, out, 'f-msg')
        f.text(xb + S2, ly0 + LH + 32, outsub, 'f-sub')
        f.text(xc - S2, ly0 + LH + 18, back, 'f-msg', 'end')
        f.text(xc - S2, ly0 + LH + 32, backsub, 'f-sub', 'end')
        paths.append((y, ly0, ly1, a, b))
        y = ly1 + LH + 50

    f.text(MX, y - 14, 'The messages carry a number or an address, never the bytes; the memory stays where its owner '
           'keeps it.', 'f-sub')

    m = motion.Motion(f, 'memory-lent', period=10)
    for k, (y0, ly0, ly1, a, b) in enumerate(paths):
        t = 0.4 + k * 4.8
        xa, xb, xc, xd = [LX + tt * LW for tt in T]
        m.travel([(xa, ly0 - 8), (xb, ly0 - 8)], t, t + 1.0, '<circle class="f-now" cx="0" cy="0" r="5.5"/>')
        m.travel(a, t + 1.0, t + 1.4)
        m.travel([(xb, ly1 + LH + 8), (xc, ly1 + LH + 8)], t + 1.4, t + 2.8)
        m.travel(b, t + 2.8, t + 3.2)
        m.travel([(xc, ly0 - 8), (xd, ly0 - 8)], t + 3.2, t + 4.2)

    lg = f.legend(y + 16, [('blk', 'the lender holds it'), ('amb', 'lent: the borrower holds it'),
                           ('gap', "the lender's hands off"), ('out', 'lent'), ('back', 'given back')])
    m.end()
    f.h = lg + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('memory-lent', build, paths=PATHS, symbols=SYMBOLS))
