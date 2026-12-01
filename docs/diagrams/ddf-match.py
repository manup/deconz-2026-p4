#!/usr/bin/env python3
"""The match: three tests make a DDF a candidate; the first read wins unless the user's comes later.

    python3 diagrams/ddf-match.py --root <deconz-2026-p4>    # images/ddf-match.png
Brief: ddf-match.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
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
    ym = ym0 = yt + BH / 2.0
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

    # the three candidates found in turn, the choice moving to the user's
    m = motion.Motion(f, 'ddf-match', period=14)

    def card(x, name, sub, kind):
        box, tn, ts = figure.KIND[kind]
        return (motion.rect(x, yc, cw, BH, box) + motion.text(x + 12, yc + BH / 2.0 - 3, name, tn) +
                motion.text(x + 12, yc + BH / 2.0 + 13, sub, ts))

    cards = [("deCONZ v2's, Gold", 'read first: chosen so far'),
             ("deCONZ v2's, Gold", 'no better than the first: passed over'),
             ("the user's, Gold", "the user's over deCONZ v2's: chosen")]
    t = 0.4
    for i in range(3):
        if i == 2:
            m.at(0, t + 3 * 0.45 + 0.4, card(cx[2], cards[2][0], cards[2][1], 'blk'), 0)
        for a, b in zip(X, X[1:]):
            m.travel([(a + BW + 2, ym0), (b - 2, ym0)], t, t + 0.4)
            t += 0.45
        m.travel([(xa, yt + BH + 2), (xa, yg + 5)], t, t + 0.3)
        t += 0.4
        if i == 0:
            m.at(t, t + 2 * 2.95, card(cx[0], cards[0][0], cards[0][1], 'amb'), 0)
        elif i == 1:
            m.at(t, t + 1.4, motion.rect(cx[1] - 3, yc - 3, cw + 6, BH + 6, 'f-now'), 0.3)
            m.at(t, t + 1.4, card(cx[1], cards[1][0], cards[1][1], 'blk'), 0)
        t += 1.2
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-match', build, paths=PATHS, symbols=SYMBOLS))
