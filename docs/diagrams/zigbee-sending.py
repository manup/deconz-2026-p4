#!/usr/bin/env python3
"""The way out: apsde's one send, the request table, and the one confirm each request gets.

    python3 diagrams/sending.py --root <deconz-2026-p4>    # images/sending.png
Brief: sending.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

BH = 52
G = 24
CROSS = 56                       # the gap where the request crosses to the network thread
# (name, sub, kind, width)
COLS = [('apsde', 'Apsde_DataRequest', 'blk', 132),
        ('core actor', 'a net message', 'blk', 132),
        ('zigbee actor', 'takes it', 'blk', 132),
        ('queued', 'until the stack', 'amb', 124),
        ('sent', 'until its outcome', 'amb', 124),
        ('phoscon_zbstack', 'APS', 'blk', 146)]
EW = 80
PAD = 12


def xs():
    out, x = [], MX + PAD
    for i, c in enumerate(COLS):
        out.append(x)
        x += c[3] + (CROSS if i == 1 else G)
    return out, x


X, XR = xs()
W = XR + EW + MX

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'vendor/phoscon_zbstack/src/stack/zb_stack.h', 'src/zigbee/zigbee_requests.c', 'src/zigbee/zigbee.c',
         'src/zigbee/zigbee_actor.c', 'src/core/core_actor.c', 'src/core/core.c', 'src/device/device.c']
SYMBOLS = ['Apsde_DataRequest', 'ZIGBEE_REQUESTS_QUEUED', 'ZIGBEE_REQUESTS_SENT', 'ZIGBEE_M_APS_DATA_REQUEST', 'ZIGBEE_M_APS_DATA_CONFIRM',
           'Device_OnConfirm']


def build():
    f = figure.Fig(W, 520, 'SENDING',
                   'one send for every sender; the request table holds each request until its one '
                   'confirm')
    rt = f.top + 50
    rc = rt + BH + 96              # the confirm line
    yb = rc - BH / 2.0             # the device's box on the way back

    # the threads
    f.band(MX, rt - 34, X[1] + COLS[1][3] + PAD - MX, rc + BH / 2.0 + PAD - (rt - 34), 'CORE THREAD')
    x0 = X[2] - PAD
    f.band(x0, rt - 34, X[5] + COLS[5][3] + PAD - x0, rc - 20 - (rt - 34), 'NETWORK THREAD')

    # the request table: a group over its two states
    f.group(X[3], rt - 12, X[4] + COLS[4][3] - X[3], 'the request table')

    # out along the top row
    ym = rt + BH / 2.0
    for i, (name, sub, kind, w) in enumerate(COLS):
        f.block(X[i], rt, w, BH, name, sub, kind)
        if i > 0:
            f.arrow([(X[i - 1] + COLS[i - 1][3] + 1, ym), (X[i] - 2, ym)])
    f.block(XR, rt, EW, BH, 'RCP', None, 'brt', center=True)
    f.arrow([(X[5] + COLS[5][3] + 1, ym), (XR - 2, ym)])

    # where a request ends: each into the one confirm line
    ends = [(2, ['not taken: not up,', 'full or malformed']),
            (3, ['refused by the stack,', 'or a stop flushed it']),
            (4, ['the stack\'s outcome,', 'its deadline, or a stop'])]
    xl = 0
    for i, lines in ends:
        x = X[i] + 18
        f.arrow([(x, rt + BH + 1), (x, rc - 2)], back=True)
        for k, ln in enumerate(lines):
            f.text(x + S2, rt + BH + 30 + k * 14, ln, 'f-sub')
            f.fits(ln, 'f-sub', COLS[i][3] + G - 18 - S2 - 4, 'the end below %r' % COLS[i][0])
        xl = max(xl, x)

    # the confirm, back to the device layer
    xd = X[0] + COLS[0][3]
    f.line([(xl, rc), (xd + 2, rc)], 'f-back', 'line')
    f.text(X[1] + 4, rc - 8, 'one confirm, its tag', 'f-sub')
    f.block(X[0], yb, COLS[0][3], BH, 'device', 'its machine, by tag')

    ly = f.legend(rc + BH / 2.0 + PAD + 36,
                  [('amb', 'where a request waits'), ('blk', 'a step'), ('out', 'the request'),
                   ('back', 'its confirm'), ('band', 'the thread it runs on'), ('brd', 'hardware')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-sending', build, paths=PATHS, symbols=SYMBOLS))
