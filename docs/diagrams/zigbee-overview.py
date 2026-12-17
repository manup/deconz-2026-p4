#!/usr/bin/env python3
"""The Zigbee path in one picture: in on the top row, out on the bottom, two threads.

    python3 diagrams/overview.py --root <deconz-2026-p4>    # images/overview.png
Brief: overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

EW, BW, G, BH = 84, 146, 26, 52      # outside parties, steps, gaps, row height
X = [MX + EW + G + i * (BW + G) for i in range(5)]
XR = X[4] + BW + G                    # the REST client
W = XR + EW + 16 + MX

PATHS = ['vendor/phoscon_zbstack/src/stack/zb_stack.h', 'src/zigbee/zigbee.c', 'src/zigbee/zigbee_actor.c',
         'src/zigbee/zigbee_msg.h', 'src/core/core_actor.c', 'src/core/core.c', 'src/device/device.c', 'src/model/model.c',
         'src/rest/rest_actor.c']
SYMBOLS = ['ZIGBEE_M_APS_DATA_INDICATION', 'ZIGBEE_M_APS_DATA_CONFIRM', 'ZIGBEE_M_APS_DATA_REQUEST', 'RT_QUEUE_ZIGBEE0',
           'RT_QUEUE_CORE']


def build():
    f = figure.Fig(W, 480, 'THE ZIGBEE PATH',
                   'frames come in on the top row and go out on the bottom; two threads, one crossing')
    rt = f.top + 44                 # the way in
    rb = rt + BH + 64               # the way out
    pad = 12

    f.band(X[0] - pad, rt - 32, 2 * BW + G + 2 * pad, rb + BH + pad - (rt - 32), 'NETWORK THREAD')
    f.band(X[3] - pad, rt - 32, 2 * BW + G + 2 * pad, rb + BH + pad - (rt - 32), 'CORE THREAD')

    # outside: the RCP at the left, across both rows; the REST client at the right, on the way out
    f.block(MX, rt, EW, rb + BH - rt, 'RCP', 'the radio', 'brt', center=True)
    f.block(XR, rb, EW + 16, BH, 'REST client', None, 'tag', center=True)

    # in
    f.block(X[0], rt, BW, BH, 'phoscon_zbstack', 'a frame for the app')
    f.block(X[1], rt, BW, BH, 'zigbee', 'an indication')
    f.block(X[2], rt, BW, BH, 'net messages', 'frames and confirms', 'amb')
    f.block(X[3], rt, BW, BH, 'device', 'finds its device')
    f.block(X[4], rt, BW, BH, 'model', 'its items set')
    ym = rt + BH / 2.0
    for a, b in ((MX + EW, X[0]), (X[0] + BW, X[1]), (X[1] + BW, X[2]), (X[2] + BW, X[3]),
                 (X[3] + BW, X[4])):
        f.arrow([(a + 1, ym), (b - 2, ym)])

    # out
    f.block(X[4], rb, BW, BH, 'rest', 'a command asked')
    f.block(X[3], rb, BW, BH, 'device', 'every sender\'s frame')
    f.block(X[2], rb, BW, BH, 'net messages', 'a data request', 'amb')
    f.block(X[1], rb, BW, BH, 'zigbee', 'holds the request')
    f.block(X[0], rb, BW, BH, 'phoscon_zbstack', 'sends it')
    ym = rb + BH / 2.0
    for a, b in ((XR, X[4] + BW), (X[4], X[3] + BW), (X[3], X[2] + BW), (X[2], X[1] + BW),
                 (X[1], X[0] + BW), (X[0], MX + EW)):
        f.arrow([(a - 1, ym), (b + 2, ym)])
    f.text(XR + (EW + 16) / 2.0, rb - 8, 'over HTTP', 'f-sub', 'middle')

    ly = f.legend(rb + BH + pad + 36, [('amb', 'the only crossing between the threads'),
                                       ('blk', 'a module'), ('band', 'the thread it runs on'),
                                       ('brd', 'hardware'), ('tag', 'outside')])

    # played: a frame in along the top row, then a command out along the bottom row
    m = motion.Motion(f, 'zigbee-overview', period=12)
    yi, yo = rt + BH / 2.0, rb + BH / 2.0
    m.travel([(MX + EW, yi), (X[4] + BW / 2.0, yi)], 0.4, 4.8)
    m.travel([(XR, yo), (MX + EW, yo)], 6.0, 11.0)
    for i, (x, y) in enumerate([(X[2], rt), (X[2], rb)]):
        t = 0.4 + 4.4 * (X[2] + BW / 2.0 - MX - EW) / (X[4] + BW / 2.0 - MX - EW) if i == 0 else \
            6.0 + 5.0 * (XR - X[2] - BW / 2.0) / (XR - MX - EW)
        m.at(t - 0.5, t + 0.5, '<rect x="%g" y="%g" width="%g" height="%g" rx="3" style="fill: none; '
             'stroke: var(--amber); stroke-width: 3"/>' % (x - 3, y - 3, BW + 6, BH + 6))
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-overview', build, paths=PATHS, symbols=SYMBOLS))
