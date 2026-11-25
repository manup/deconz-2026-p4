#!/usr/bin/env python3
"""A request's way through the network, and the one confirm it always leaves by.

    python3 diagrams/requests.py --root <deconz-2026-p4>     # images/requests.png
Brief: requests.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

EW, BW, BH = 100, 160, 56
XM = MX                         # model
XA = XM + EW + 150              # net_actor's decode
XQ = XA + BW + 64               # queued
XS = XQ + BW + 112              # sent
XZ = XS + BW + 56               # Zb_Stack
W = XZ + EW + MX

PATHS = ['src/net/net_actor.c', 'src/net/net.c', 'src/net/net_flow.c', 'src/net/net_msg.h']
SYMBOLS = ['NET_M_DATA_REQUEST', 'NET_M_DATA_CONFIRM', 'Net_Request', 'NET_FLOW_QUEUED',
           'NET_FLOW_SENT', 'NetFlow_Confirm', 'NET_CONFIRM_SUCCESS', 'NET_CONFIRM_FAILED',
           'NET_CONFIRM_REFUSED', 'NET_CONFIRM_NO_SPACE', 'NET_CONFIRM_NOT_UP',
           'NET_CONFIRM_STOPPED', 'NET_CONFIRM_TIMEOUT', 'NET_CONFIRM_INVALID']


def exit_down(f, x, y0, y1, lines, sub=None, room=150):
    f.arrow([(x, y0 + 2), (x, y1 - 2)])
    y = y0 + 26
    for ln in lines:
        f.fits(ln, 'f-msg', room, 'the exit %r' % ln)
        f.text(x + S3, y, ln, 'f-msg')
        y += 17
    if sub:
        f.fits(sub, 'f-sub', room, 'the exit %r' % sub)
        f.text(x + S3, y + 1, sub, 'f-sub')


def build():
    f = figure.Fig(W, 600, 'A REQUEST\'S WAY',
                   'taken, queued until the network is up, sent, and always confirmed exactly once')
    yT = f.top + 34
    yE = yT + BH                    # the exits start under the row
    yB = yE + 118                   # the confirm bar
    BBH = 48
    yEnd = yB + BBH

    f.group(XA, yT - 14, BW, 'net_actor')
    f.group(XQ, yT - 14, XS + BW - XQ, 'net_flow', 'the request\'s slot')

    f.block(XM, yT, EW, yEnd - yT, 'model', None, 'tag', center=True)
    f.block(XZ, yT, EW, yEnd - yT, 'Zb_Stack', None, 'tag', center=True)

    f.block(XA, yT, BW, BH, 'decode', 'then Net_Request')
    f.block(XQ, yT, BW, BH, 'queued', 'waits for its turn')
    f.block(XS, yT, BW, BH, 'sent', 'holds a stack tag')

    ym = yT + 20
    f.arrow([(XM + EW + 1, ym), (XA - 2, ym)])
    f.text(XM + EW + S3, ym - 7, 'NET_M_DATA_REQUEST', 'f-msg')
    f.text(XM + EW + S3, ym + 15, 'with its own tag', 'f-sub')
    f.arrow([(XA + BW + 1, ym), (XQ - 2, ym)])
    f.text((XA + BW + XQ) / 2.0, ym - 7, 'taken', 'f-sub', 'middle')
    f.arrow([(XQ + BW + 1, ym), (XS - 2, ym)])
    f.text((XQ + BW + XS) / 2.0, ym - 7, 'network up', 'f-sub', 'middle')
    f.text((XQ + BW + XS) / 2.0, ym + 15, 'stack has room', 'f-sub', 'middle')
    f.arrow([(XS + BW + 1, ym), (XZ - 2, ym)])
    f.text((XS + BW + XZ) / 2.0, ym - 7, 'APS', 'f-sub', 'middle')
    yb = yT + BH - 14
    f.arrow([(XZ - 1, yb), (XS + BW + 2, yb)], back=True)
    f.text((XS + BW + XZ) / 2.0, yb + 16, 'by tag', 'f-sub', 'middle')

    # every way out, down into the one confirm
    exit_down(f, XA + 16, yE, yB, ['INVALID', 'NOT_UP', 'NO_SPACE'], 'never taken', room=BW + 40)
    exit_down(f, XQ + 16, yE, yB, ['REFUSED', 'NOT_UP'], 'the stack said no, or', room=BW + 40)
    f.text(XQ + 16 + S3, yE + 26 + 2 * 17 + 14, 'the start failed', 'f-sub')
    exit_down(f, XS + 64, yE, yB, ['SUCCESS', 'FAILED'], 'the stack\'s confirm', room=BW)
    xc = (XQ + BW + XS) / 2.0 - 40
    jy = yE + 12
    f.line([(XQ + BW - 24, yE + 1), (XQ + BW - 24, jy), (XS + 24, jy), (XS + 24, yE + 1)], 'f-out')
    f.line([(xc, jy), (xc, yB - 2)], 'f-out', 'ink')
    f.text(xc + S3, yE + 34, 'TIMEOUT', 'f-msg')
    f.text(xc + S3, yE + 51, 'STOPPED', 'f-msg')
    f.text(xc + S3, yE + 69, 'from either', 'f-sub')

    f.block(XA, yB, XS + BW - XA, BBH, 'exactly one confirm per request',
            'its status says which way the request left', 'amb')
    yc = yB + BBH / 2.0
    f.arrow([(XA - 1, yc), (XM + EW + 2, yc)])
    f.text(XM + EW + S3, yc - 7, 'NET_M_DATA_CONFIRM', 'f-msg')
    f.text(XM + EW + S3, yc + 15, 'with that tag', 'f-sub')

    ly = f.legend(yEnd + 40, [('amb', 'the one way out'), ('blk', 'a step'),
                               ('tag', 'outside the module'), ('out', 'a request moves'),
                               ('back', 'the stack answers')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-requests', build, paths=PATHS, symbols=SYMBOLS))
