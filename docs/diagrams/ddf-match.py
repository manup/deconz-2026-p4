#!/usr/bin/env python3
"""The match: three tests make a DDF a candidate; the first read wins unless the user's comes later.

    python3 diagrams/ddf-match.py --root <deconz-2026-p4>    # images/ddf-match.png
Brief: ddf-match.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1120
BH = 52
G = 32
BW = (W - 2 * MX - 3 * G) / 4.0
X = [MX + i * (BW + G) for i in range(4)]
PATHS = ['src/ddf/ddf_index.c', 'src/device/device_match.c']
SYMBOLS = ['DdfIndex_MatchAtoms', 'DdfMatchTest', 'DDF_STATUS_DEFAULT', 'DeviceParse_MatchExpr']


def build():
    f = figure.Fig(W, 600, 'WHICH DDF A DEVICE GETS',
                   'three tests make a DDF a candidate; the first one read wins, unless the user\'s '
                   'own comes later')

    # the device layer, which the third test asks
    yd = f.top + 6
    f.block(X[3], yd, BW, 44, 'device layer', 'runs it on the device as it is now', 'tag')

    # the tests
    yt = yd + 44 + 56
    f.block(X[0], yt, BW, BH, 'a device', 'its manufacturer and model', 'tag')
    f.block(X[1], yt, BW, BH, '1 it names the device', 'model exact; maker, ASCII case aside')
    f.block(X[2], yt, BW, BH, '2 its status is enabled', 'the program enables Gold only')
    f.block(X[3], yt, BW, BH, '3 its matchexpr holds', 'or it has none')
    ym = yt + BH / 2.0
    for a, b in zip(X, X[1:]):
        f.arrow([(a + BW + 2, ym), (b - 2, ym)])
    xa = X[3] + BW / 2.0
    f.line([(xa, yt - 2), (xa, yd + 44 + 2)], 'f-out', 'ink', tail=True)
    f.text(xa + S2, yd + 44 + 24, 'asked once per DDF', 'f-sub')
    f.text(xa + S2, yd + 44 + 38, 'true, or false', 'f-sub')

    # the candidates, in the order read
    yg = yt + BH + 64
    f.arrow([(xa, yt + BH + 2), (xa, yg + 5)])
    f.group(X[0], yg, W - 2 * MX, 'the candidates', 'in the order their files were read')
    yc = yg + 24
    cw = (W - 2 * MX - 2 * 48) / 3.0
    cx = [MX + i * (cw + 48) for i in range(3)]
    f.block(cx[0], yc, cw, BH, "deCONZ v2's, Gold", 'read first: chosen so far')
    f.block(cx[1], yc, cw, BH, "deCONZ v2's, Gold", 'no better than the first: passed over')
    f.block(cx[2], yc, cw, BH, "the user's, Gold", "the user's over deCONZ v2's: chosen", 'amb')
    ym = yc + BH / 2.0
    for a, b in zip(cx, cx[1:]):
        f.arrow([(a + cw + 2, ym), (b - 2, ym)])

    ly = f.legend(yc + BH + 40, [('amb', 'the DDF chosen'), ('blk', 'a test, a candidate'),
                                 ('tag', 'outside ddf')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-match', build, paths=PATHS, symbols=SYMBOLS))
