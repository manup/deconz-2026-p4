#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""A cluster library frame, one attribute of it, and where a value ends. The brief is
zcl-frame.brief.md.

The type, in amber, is the subject: no value says how long it is, so the type decides, and a type
of no known length stops the reading.

    python3 diagrams/zcl-frame.py          # images/zcl-frame.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 960
FW = W - 2 * MX
BH = 48
PATHS = ['src/zcl/zcl_codec.c']

FRAME = [('frame control', 'which way, whose command', 196, 'blk'),
         ('manufacturer', 'only when flagged', 170, 'gap'),
         ('sequence', 'pairs an answer', 150, 'blk'),
         ('command', 'read, report, write', 170, 'blk')]
ATTR = [('attribute id', 'which attribute', 170, 'blk'),
        ('status', 'in a read\'s answer only', 196, 'gap'),
        ('type', 'says where the value ends', 216, 'amb'),
        ('value', 'ends where its type says', 210, 'blk')]
KINDS = [('a number', 'integers, bitmaps, enums,', 'floats, times, addresses',
          [('type', None, 90, 'amb'), ('value', 'as wide as its type says', 330, 'blk')], None),
         ('a string', 'characters or octets', None,
          [('type', None, 90, 'amb'), ('length', 'one octet', 130, 'blk'),
           ('the string', 'that many octets', 200, 'blk')], None),
         ('a long string', 'characters or octets', None,
          [('type', None, 90, 'amb'), ('length', 'two octets', 130, 'blk'),
           ('the string', 'that many octets', 200, 'blk')], None),
         ('anything else', 'arrays, structures,', 'a type not known',
          [('type', None, 90, 'amb'), ('value', 'length not known', 330, 'gap')],
          'reading stops here')]


def zoom(f, x0, x1, y, X0, X1, Y):
    """The two lines that say: the part above, drawn larger below."""
    f.line([(x0, y), (X0, Y)], 'f-rule')
    f.line([(x1, y), (X1, Y)], 'f-rule')


def build():
    f = figure.Fig(W, 800, 'A CLUSTER LIBRARY FRAME',
                   'a value\'s type says where it ends')

    # ---- the frame
    y = f.top + 14
    f.text(MX, y, 'THE FRAME', 'f-cap')
    y += S2
    payW = FW - sum(fl[2] for fl in FRAME)
    end = figure.strip(f, MX, y, FRAME + [('payload', 'its attributes, one after another', payW, 'blk')],
                       1, BH, offsets=False)

    # ---- one attribute of the payload
    y2 = y + BH + 64
    zoom(f, end - payW, end, y + BH, MX, MX + FW, y2 - 26)
    f.text(MX, y2 - 10, 'ONE ATTRIBUTE OF A REPORT OR OF A READ\'S ANSWER', 'f-cap')
    nextW = FW - sum(a[2] for a in ATTR)
    figure.strip(f, MX, y2, ATTR + [('next ...', None, nextW, 'gap')], 1, BH, offsets=False)
    f.text(MX, y2 + BH + 18, 'a status other than success has no type and no value after it',
           'f-sub')

    # ---- where a value ends, by its type
    y3 = y2 + BH + 60
    f.text(MX, y3, 'WHERE THE VALUE ENDS', 'f-cap')
    y3 += S4
    lx, sx = MX, MX + 230
    rowH = 40
    for name, sub, sub2, fields, stop in KINDS:
        f.text(lx, y3 + 15, name, 'f-lab')
        f.text(lx, y3 + 30, sub, 'f-sub')
        if sub2:
            f.text(lx, y3 + 43, sub2, 'f-sub')
        cx = figure.strip(f, sx, y3, fields, 1, rowH, offsets=False)
        if stop:
            f.line([(cx + S2, y3 + rowH / 2.0), (cx + 46, y3 + rowH / 2.0)], 'f-out', 'ink')
            f.text(cx + 54, y3 + rowH / 2.0 + 4, stop, 'f-err')
        y3 += rowH + S4 + 8

    ly = f.legend(y3 + 20, [('amb', 'the type: it says where the value ends'), ('blk', 'a field'),
                            ('gap', 'there only sometimes, or of no known length')])

    # played: the reader's place, field by field, through the frame and into one attribute
    m = motion.Motion(f, 'zcl-frame', period=12)

    def ring(x, yy, w, h):
        return ('<rect x="%g" y="%g" width="%g" height="%g" rx="3" '
                'style="fill: none; stroke: var(--amber); stroke-width: 3"/>' % (x - 2, yy - 2, w + 4, h + 4))

    t, x = 0.4, MX
    for fl in FRAME + [('payload', None, payW, 'blk')]:
        m.at(t, t + 1.0, ring(x, y, fl[2], BH))
        x += fl[2]
        t += 1.0
    x = MX
    for fl in ATTR + [('next', None, nextW, 'gap')]:
        m.at(t, t + 1.2, ring(x, y2, fl[2], BH))
        x += fl[2]
        t += 1.2
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zcl-frame', build, paths=PATHS))
