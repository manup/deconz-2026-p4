#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""The text a DDF script gets for a string attribute. The brief is zcl-text.brief.md.

A character string and an octet string, each through deCONZ v2's own UTF-8 test, in amber;
what fails it is Latin-1 for a character string when it can be, else the octets in hex.

    python3 diagrams/zcl-text.py          # images/zcl-text.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1000
BH = 52
C = [MX, MX + 190, MX + 380, MX + 650]      # input, preparation, test, outcome
CW = [150, 150, 210, 300]
PATHS = ['src/zcl/zcl_codec.c', 'test/fixtures/zcl/strings-expected.txt',
         'test/fixtures/zcl/octets-expected.txt']


def right(f, a, b, y, label=None):
    """An arrow from column a's right edge to column b's left edge, at height y."""
    f.arrow([(C[a] + CW[a] + 2, y), (C[b] - 2, y)])
    if label:
        f.text(C[a] + CW[a] + S2, y - 7, label, 'f-sub')


def build():
    f = figure.Fig(W, 760, 'A STRING ATTRIBUTE AS TEXT',
                   'what a DDF script gets is what deCONZ v2 makes of the octets, quirks included')

    # ---- a character string
    y = f.top + 14
    f.group(MX, y, W - 2 * MX, 'A CHARACTER STRING')
    r0 = y + 26
    r1 = r0 + BH + 40
    r2 = r1 + BH + 40
    f.block(C[0], r0, CW[0], BH, 'its octets', 'after the length')
    f.block(C[1], r0, CW[1], BH, 'drop the NULs', 'at the end')
    f.block(C[2], r0, CW[2], BH, 'deCONZ v2\'s UTF-8 test', 'takes every octet?', 'amb')
    f.block(C[3], r0, CW[3], BH, 'UTF-8', 'up to a NUL; ill-formed parts U+FFFD')
    f.block(C[2], r1, CW[2], BH, 'Latin-1 test', 'every octet printable?')
    f.block(C[3], r1, CW[3], BH, 'Latin-1, made UTF-8', 'no-break space a space, soft hyphen a minus')
    f.block(C[3], r2, CW[3], BH, '"0x" and hex', 'the octets, in lower case')
    m0, m1, m2 = r0 + BH / 2.0, r1 + BH / 2.0, r2 + BH / 2.0
    right(f, 0, 1, m0)
    right(f, 1, 2, m0)
    right(f, 2, 3, m0, 'yes')
    right(f, 2, 3, m1, 'yes')
    x = C[2] + CW[2] / 2.0
    f.arrow([(x, r0 + BH + 2), (x, r1 - 2)])
    f.text(x + S2, r0 + BH + 24, 'no', 'f-sub')
    f.line([(x, r1 + BH + 2), (x, m2), (C[3] - 2, m2)], 'f-out', 'ink')
    f.text(x + S2, r1 + BH + 24, 'no', 'f-sub')

    # ---- an octet string
    y = r2 + BH + 48
    f.group(MX, y, W - 2 * MX, 'AN OCTET STRING')
    q0 = y + 26
    q1 = q0 + BH + 40
    f.block(C[0], q0, CW[0], BH, 'its octets', 'after the length')
    f.block(C[1], q0, CW[1], BH, 'keep the NULs', 'none dropped')
    f.block(C[2], q0, CW[2], BH, 'deCONZ v2\'s octet test', 'takes them to a NUL?', 'amb')
    f.block(C[3], q0, CW[3], BH, 'UTF-8', 'up to a NUL; ill-formed parts U+FFFD')
    f.block(C[3], q1, CW[3], BH, '"0x" and hex', 'the octets, NULs too')
    n0, n1 = q0 + BH / 2.0, q1 + BH / 2.0
    right(f, 0, 1, n0)
    right(f, 1, 2, n0)
    right(f, 2, 3, n0, 'yes')
    f.line([(x, q0 + BH + 2), (x, n1), (C[3] - 2, n1)], 'f-out', 'ink')
    f.text(x + S2, q0 + BH + 24, 'no', 'f-sub')

    ly = f.legend(q1 + BH + 40, [('amb', 'deCONZ v2\'s own test, where the codec follows deCONZ v2'),
                                  ('blk', 'a step, or the text that comes out')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zcl-text', build, paths=PATHS))
