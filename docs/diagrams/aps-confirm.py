#!/usr/bin/env python3
"""What a confirm does, on its two sides: to the sender that waits for it, and to the device's
count of failures in a row, which marks it unreachable. The count is read from the code.

    python3 diagrams/aps-confirm.py --root <deconz-2026-p4>    # images/aps-confirm.png
Brief: aps-confirm.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = figure.PAGE
XL, WL = MX, 270                # the device
XC, WC = 400, 270               # the confirm
XR = 790                        # the sender
WR = W - MX - XR
BH, GAP = 48, 14

PATHS = ['src/device/device.h', 'src/device/device.c', 'src/device/device_read.c',
         'src/device/device_request.c', 'src/device/interview.c', 'src/device/bind_round.c',
         'src/device/item_read.c', 'src/device/state_change.c', 'src/net/net_types.h']
SYMBOLS = ['DEVICE_UNREACHABLE_AFTER', 'NET_CONFIRM_SUCCESS', 'NET_CONFIRM_FAILED', 'NET_CONFIRM_TIMEOUT',
           'NET_CONFIRM_NO_SPACE', 'NET_CONFIRM_REFUSED', 'NET_CONFIRM_NOT_UP', 'NET_CONFIRM_STOPPED',
           'NET_CONFIRM_INVALID', 'NET_CONFIRM_HELD']


def const(rel, name):
    with open(os.path.join(figure.ROOT, rel)) as f:
        m = re.search(r'#define\s+%s\s+(\d+)u?\b' % name, f.read())
    if not m:
        raise SystemExit('aps-confirm: %s has no #define %s' % (rel, name))
    return int(m.group(1))


def build():
    after = const('src/device/device.h', 'DEVICE_UNREACHABLE_AFTER')

    f = figure.Fig(W, 560, 'WHAT A CONFIRM DOES',
                   'the sender decides what to try next; only a confirm that says failed or timed out '
                   'counts against the device')
    yh = f.top + 14
    y0 = yh + 26
    ys = [y0 + i * (BH + GAP) for i in range(5)]
    mid = [y + BH / 2.0 for y in ys]

    f.group(XL, yh, WL, 'the device', 'its failures in a row')
    f.group(XC, yh, WC, 'the confirm', 'or none')
    f.group(XR, yh, WR, 'the sender', 'that waits for it')

    rows = [('delivered', 'the stack reports success', 'amb'),
            ('no room, or held', 'the table full, or held for a save', 'blk'),
            ('failed or timed out', 'failed, or past the network\'s deadline', 'blk'),
            ('not sent', 'refused, network not running, invalid', 'blk'),
            ('no confirm', 'by the sender\'s own deadline', 'gap')]
    for y, (name, sub, kind) in zip(ys, rows):
        f.block(XC, y, WC, BH, name, sub, 'gap' if kind == 'gap' else 'blk')

    # the sender
    f.block(XR, ys[0], WR, BH, 'waits for the answer', 'or sends its next step')
    f.block(XR, ys[1], WR, BH, 'tries again soon', 'a REST request at once, the others after a short wait')
    f.block(XR, ys[2], WR, ys[4] + BH - ys[2], 'a failed try',
            'asks again later, or gives up')
    for i in range(2):
        f.arrow([(XC + WC + 1, mid[i]), (XR - 2, mid[i])])
    yf = ys[2] + (ys[4] + BH - ys[2]) / 2.0
    for i in range(2, 5):
        f.line([(XC + WC + 1, mid[i]), (XC + WC + 50, mid[i]), (XC + WC + 50, yf)], 'f-out')
    f.arrow([(XC + WC + 50, yf), (XR - 2, yf)])

    # the device
    f.block(XL, ys[0], WL, BH, 'count cleared', 'by any success, from any sender')
    f.block(XL, ys[2], WL, BH, 'one more failure', 'whichever sender sent it')
    f.arrow([(XC - 1, mid[0]), (XL + WL + 2, mid[0])])
    f.arrow([(XC - 1, mid[2]), (XL + WL + 2, mid[2])])
    yu = ys[3] + 6
    f.rect(XL, yu, WL, ys[4] + BH - yu, 'f-amb')
    f.text(XL + 12, yu + 24, 'unreachable', 'f-aid')
    for i, ln in enumerate(['more than %d in a row' % after, 'no reads, no REST sends',
                            'until a frame or a poll from it']):
        f.fits(ln, 'f-asub', WL - 24, 'the unreachable block')
        f.text(XL + 12, yu + 44 + 16 * i, ln, 'f-asub')
    f.arrow([(XL + WL / 2.0, ys[2] + BH + 1), (XL + WL / 2.0, yu - 2)])

    ly = f.legend(ys[4] + BH + 40, [('amb', 'a device marked unreachable'), ('blk', 'a confirm, or what it does'),
                                    ('gap', 'no confirm at all'), ('out', 'leads to')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-confirm', build, paths=PATHS, symbols=SYMBOLS))
