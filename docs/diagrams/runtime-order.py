#!/usr/bin/env python3
"""Which components a failure stops: three cases side by side, each played in turn.

    python3 diagrams/runtime-order.py          # images/runtime-order.png
Brief: runtime-order.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/app/sup.c', 'src/app/app_setup.c']
SYMBOLS = ['SUP_EVENT_FAILED', 'SUP_EVENT_DEADLINE', 'SUP_ACTION_STOP', 'LIFECYCLE_FAILED']

NAMES = ['store', 'model', 'rest', 'http', 'discovery', 'network 0']
CW, CH = 132, 34
LX = MX + 190                       # the chips start here; the case's words sit left of them
GAP = (W - MX - LX - 6 * CW) / 5.0


def build():
    f = figure.Fig(W, 640, 'WHAT A FAILURE STOPS',
                   'the stop runs from the last component that may hold something down to the store')
    xs = [LX + i * (CW + GAP) for i in range(6)]
    # (title, sub, started count, the failing one or None, its kind, stops in order)
    cases = [('FAILED at its start', 'http has let go of all it took', 3, 3, 'fail', [2, 1, 0]),
             ('no answer in time', 'http may hold something', 3, 3, 'late', [3, 2, 1, 0]),
             ('FAILED while running', 'any component, http here', 6, 3, 'fail', [5, 4, 3, 2, 1, 0])]
    y = f.top + 20
    rows = []
    for title, sub, started, bad, kind, stops in cases:
        f.text(MX, y + 14, title, 'f-msg')
        f.text(MX, y + 30, sub, 'f-sub')
        for i, (x, name) in enumerate(zip(xs, NAMES)):
            if i == bad:
                f.rect(x, y, CW, CH, 'f-fail')
                f.text(x + CW / 2.0, y + CH / 2.0 + 4.5, name, 'f-id', 'middle')
            elif i < started:
                f.block(x, y, CW, CH, name, None, 'blk', center=True)
            else:
                f.block(x, y, CW, CH, name, None, 'gap', center=True)
        # the stops, numbered in order, on a line under the chips, right to left
        sy = y + CH + 26
        pts = [(xs[i] + CW / 2.0, sy) for i in stops]
        if len(pts) > 1:
            f.line([(pts[0][0], sy), (pts[-1][0], sy)], 'f-back')
        for k, (i, (px, _)) in enumerate(zip(stops, pts)):
            f.line([(px, sy - 9), (px, y + CH + 2)], 'f-back', 'line')
            f.raw('<circle class="f-blk" cx="%g" cy="%g" r="9"/>' % (px, sy))
            f.text(px, sy + 4, str(k + 1), 'f-num', 'middle')
        rows.append((y, stops, sy))
        y += CH + 74

    m = motion.Motion(f, 'runtime-order', period=18)
    t = 0.6
    for (ry, stops, sy) in rows:
        span = 0.9 * len(stops) + 1.2
        m.at(t, t + span, motion.rect(MX - 8, ry - 10, W - 2 * MX + 16, CH + 54, 'f-alt'))
        for k, i in enumerate(stops):
            px = xs[i] + CW / 2.0
            body = ('<circle class="f-now" cx="%g" cy="%g" r="9"/>' % (px, sy) +
                    motion.text(px, sy + 4, str(k + 1), 'f-num', 'middle').replace(
                        'class="f-num"', 'class="f-num" style="fill: var(--on-amber)"'))
            m.at(t + 0.6 + 0.9 * k, t + span, body)
        t += span + 0.4

    ly = f.legend(y + 6, [('blk', 'started'), ('fail', 'the one that failed'), ('gap', 'not started yet'),
                          ('back', 'LIFECYCLE_M_STOP, in the order numbered')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('runtime-order', build, paths=PATHS, symbols=SYMBOLS))
