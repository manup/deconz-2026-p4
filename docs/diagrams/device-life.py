#!/usr/bin/env python3
"""A device's life in the device layer: interview, match, resources, then three machines.

    python3 diagrams/device-life.py --root <deconz-2026-p4>    # images/device-life.png
Brief: device-life.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
BH = 56
SH = 46                                   # the three side by side
XI, WI = 170, 170                         # interview
XM, WM = XI + WI + 56, 170                # match
XR, WR = XM + WM + 56, 160                # resources
XS = XR + WR + 56                         # the three
WS = W - MX - XS

SYMBOLS = ['INTERVIEW_DONE', 'INTERVIEW_FAILED', 'DeviceMatch_Match', 'Device_MakeResources',
           'Device_Restore', 'Device_ReleaseResources', 'DeviceMatch_OtaFrame', 'STATE_CHANGE_GONE']


def build():
    f = figure.Fig(W, 800, 'A DEVICE\'S LIFE',
                   'no DDF, no resources; and without resources nothing binds, reads or takes requests')

    ya = f.top + 150                      # the main row
    yc = ya + BH / 2.0

    # kept from an earlier run
    yk = f.top + 16
    kx, kw = XI + 16, XM - 6 - (XI + 16)
    f.block(kx, yk, kw, 44, 'zll.db', 'kept from an earlier run', 'tag')
    f.arrow([(kx + 40, yk + 46), (kx + 40, ya - 2)])
    f.text(kx + 40 + S2, yk + 76, 'kept in part', 'f-sub')
    f.arrow([(kx + kw + 2, yk + 22), (XM + 40, yk + 22), (XM + 40, ya - 2)])
    f.text(XM + 40 + S2, yk + 76, 'kept whole', 'f-sub')

    # the main row
    f.text(MX, yc - 22, 'announced,', 'f-sub')
    f.text(MX, yc - 8, 'or first heard', 'f-sub')
    f.arrow([(MX, yc), (XI - 2, yc)])
    f.block(XI, ya, WI, BH, 'interview', 'what it is: ZDP, Basic')
    f.arrow([(XI + WI + 2, yc), (XM - 2, yc)])
    f.text((XI + WI + XM) / 2.0, yc - 8, 'answered', 'f-sub', 'middle')
    f.block(XM, ya, WM, BH, 'match', 'its DDF chosen', 'amb')
    f.arrow([(XM + WM + 2, yc), (XR - 2, yc)])
    f.text((XM + WM + XR) / 2.0, yc - 8, 'a DDF', 'f-sub', 'middle')
    f.block(XR, ya, WR, BH, 'resources', 'made from the DDF')

    # the three, side by side
    names = [('binding rounds', 'made, then checked again'), ('reads', 'due items, on the tick'),
             ('requests', 'REST commands, seen through')]
    y0 = yc - (3 * SH + 2 * 12) / 2.0
    fx = XR + WR + 24
    f.line([(XR + WR + 2, yc), (fx, yc)], 'f-out')
    for i, (name, sub) in enumerate(names):
        y = y0 + i * (SH + 12)
        f.block(XS, y, WS, SH, name, sub)
        f.arrow([(fx, yc), (fx, y + SH / 2.0), (XS - 2, y + SH / 2.0)])
    f.text(XS, y0 - 10, 'SIDE BY SIDE', 'f-cap')

    # the OTA version: matched again
    yo = ya - 40
    ox = XR + WR / 2.0
    f.arrow([(ox, ya - 2), (ox, yo), (XM + WM - 40, yo), (XM + WM - 40, ya - 2)])
    f.text(XM + WM - 40 + S2, yo - 8, 'a new OTA version: matched again', 'f-sub')

    # the interview fails: asked again when heard
    yl = ya + BH + 34
    f.arrow([(XI + WI - 50, ya + BH + 2), (XI + WI - 50, yl), (XI + 50, yl), (XI + 50, ya + BH + 2)])
    f.text(XI + WI / 2.0, yl + 16, 'failed: asked again when heard', 'f-sub', 'middle')

    # no DDF
    yn = ya + BH + 70
    f.arrow([(XM + WM / 2.0, ya + BH + 2), (XM + WM / 2.0, yn - 2)])
    f.text(XM + WM / 2.0 + S2, ya + BH + 40, 'none', 'f-sub')
    f.block(XM, yn, WM, 44, 'no resources', 'nothing more runs', 'gap')

    # left
    yb = y0 + 3 * SH + 2 * 12
    yr = yb + 60
    lx = XS + WS / 2.0
    f.arrow([(lx, yb + 2), (lx, yr - 2)])
    f.text(lx + S2, yb + 34, 'left, at any stage', 'f-sub')
    f.block(XS, yr, WS, 44, 'released', 'its requests end', 'blk')

    ly = f.legend(yr + 44 + 36, [('amb', 'the gate: only a match gives a device resources'),
                                 ('blk', 'a stage'), ('tag', 'kept'),
                                 ('gap', 'a dead end')])
    # a new device's way along the main row, played
    m = motion.Motion(f, 'device-life', period=10)

    def lit(x, y, w, h, name, sub, t0, t1):
        m.at(t0, t1, motion.rect(x, y, w, h, 'f-now'))
        m.at(t0, t1, motion.text(x + 12, y + h / 2.0 - 3, name, 'f-aid'))
        m.at(t0, t1, motion.text(x + 12, y + h / 2.0 + 13, sub, 'f-asub'))

    m.travel([(MX, yc), (XI - 2, yc)], 0.4, 1.2)
    lit(XI, ya, WI, BH, 'interview', 'what it is: ZDP, Basic', 1.2, 3.0)
    m.travel([(XI + WI + 2, yc), (XM - 2, yc)], 3.0, 3.5)
    m.travel([(XM + WM + 2, yc), (XR - 2, yc)], 4.6, 5.1)
    lit(XR, ya, WR, BH, 'resources', 'made from the DDF', 5.1, 6.4)
    for i in range(3):
        y = y0 + i * (SH + 12)
        m.travel([(XR + WR + 2, yc), (fx, yc), (fx, y + SH / 2.0), (XS - 2, y + SH / 2.0)], 6.4, 7.2)
        lit(XS, y, WS, SH, names[i][0], names[i][1], 7.2, 9.6)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-life', build, symbols=SYMBOLS))
