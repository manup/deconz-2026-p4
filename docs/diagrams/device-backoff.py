#!/usr/bin/env python3
"""How long a device that answers nothing waits: the rounds' and the reads' back-off, one shape.

    python3 diagrams/device-backoff.py          # images/device-backoff.png
Brief: device-backoff.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/bind_round.c', 'src/device/item_read.c']
SYMBOLS = ['BindRound_RetryMs', 'ItemRead_RestMs', 'ItemRead_Heard', 'BIND_ROUND_TICK_MS', 'BIND_ROUND_CHECK_MS',
           'ITEM_READ_REST_MS', 'ITEM_READ_REST_MAX_MS']

WAITS = ['5 s', '10 s', '20 s', '40 s', '80 s', '160 s', '320 s', '640 s', '21 min', '43 min', '1 h', '1 h']


def build():
    import math
    f = figure.Fig(W, 600, 'ASKED LESS AND LESS',
                   'each failure in a row doubles the wait, from 5 s to an hour at most; a sign of life starts '
                   'over (played not to scale)')
    n = len(WAITS)
    secs = [min(5 * 2 ** i, 3600) for i in range(n)]
    ax0, ax1 = MX + 64, W - MX
    g = 10
    bw = (ax1 - ax0 - (n - 1) * g) / float(n)
    top, base = f.top + 30, f.top + 250
    H = base - top - 8

    def yof(t):
        return base - 8 - H * math.log(t / 5.0) / math.log(720.0)

    grid = []
    for t, name in [(5, '5 s'), (60, '1 min'), (600, '10 min'), (3600, '1 h')]:
        y = yof(t)
        grid.append(y)
        f.line([(ax0 - 6, y), (ax1, y)], 'f-rule')
        f.text(ax0 - 12, y + 4, name, 'f-axl', 'end')
    xs, ys = [], []
    for i, t in enumerate(secs):
        x = ax0 + i * (bw + g)
        y = yof(t)
        xs.append(x)
        ys.append(y)
        f.rect(x, y, bw, base - y, 'f-gap' if t == 3600 else 'f-blk')
        # a label that a gridline would strike through sits just above the line
        ly = y - 6
        for gy in grid:
            if ly - 11 < gy < ly + 3:
                ly = gy - 6
        f.text(x + bw / 2.0, ly, WAITS[i], 'f-num', 'middle')
        f.text(x + bw / 2.0, base + 16, str(i + 1), 'f-num', 'middle')
    f.text(ax0, base + 36, 'the failure in a row, and the wait before the next try, on a log scale; dashed: at the cap', 'f-sub')

    # the two machines that wait so
    ly0 = base + 76
    cw = (W - 2 * MX - 40) / 2.0
    lanes = [('binding rounds', 'BindRound_RetryMs', 'a round failed', 'a round done; BindRound_Start'),
             ('reads', 'ItemRead_RestMs', 'a visit with nothing answered', 'any frame from the device')]
    for k, (name, fn, counts, resets) in enumerate(lanes):
        x = MX + k * (cw + 40)
        f.group(x, ly0, cw, name, fn)
        f.text(x, ly0 + 30, 'COUNTS', 'f-cap')
        f.text(x + 110, ly0 + 30, counts, 'f-sub')
        f.text(x, ly0 + 50, 'STARTS OVER', 'f-cap')
        f.text(x + 110, ly0 + 50, resets, 'f-sub')

    m = motion.Motion(f, 'device-backoff', period=16)
    ry = ly0 + 92
    still = 'a device switched off is asked once an hour, not every few seconds'
    f.fits(still, 'f-msg', W - 2 * MX, 'the still readout')
    m.still(motion.text(MX, ry, still, 'f-msg'))

    t = 0.6
    for i in range(n):
        m.at(t, 13.0, motion.rect(xs[i], ys[i], bw, base - ys[i], 'f-now'), 0.3)
        word = {0: '1st', 1: '2nd', 2: '3rd'}.get(i, '%dth' % (i + 1))
        m.at(t, t + 1.0, m.text(MX, ry, 'the %s visit in a row with nothing answered: the reads rest %s'
                                % (word, WAITS[i]), 'f-msg'), 0)
        t += 1.0
    m.at(13.0, 16.0, motion.rect(xs[0], ys[0], bw, base - ys[0], 'f-now'), 0.3)
    m.at(t, 16.0, m.text(MX, ry, 'the device reports: ItemRead_Heard, and the count is back at 0', 'f-msg'), 0)

    f.h = ry + S4 + 6
    m.end()
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-backoff', build, paths=PATHS, symbols=SYMBOLS))
