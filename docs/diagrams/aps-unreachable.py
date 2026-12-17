#!/usr/bin/env python3
"""A device's confirms in a row: when it is marked unreachable, and what makes it reachable again.

    python3 diagrams/aps-unreachable.py          # images/aps-unreachable.png
Brief: aps-unreachable.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
X0 = MX + 130                        # the first cell
CW, CH = 34, 32

PATHS = ['src/device/device.c', 'src/device/device.h', 'src/device/device_read.c', 'src/model/model.h']
SYMBOLS = ['DEVICE_UNREACHABLE_AFTER', 'ZIGBEE_CONFIRM_SUCCESS', 'ZIGBEE_CONFIRM_FAILED', 'ZIGBEE_CONFIRM_TIMEOUT',
           'ZIGBEE_CONFIRM_NO_SPACE', 'MODEL_EVENT_UNREACHABLE']


def after():
    with open(os.path.join(figure.ROOT, 'src/device/device.h')) as f:
        return int(re.search(r'#define\s+DEVICE_UNREACHABLE_AFTER\s+(\d+)', f.read()).group(1))


def build():
    n = after()
    cells = ['F', 'F', 'N', 'F', 'D'] + ['F', 'T'] * ((n + 2) // 2)
    cells = cells[:5 + n + 1] + ['', '', 'H', 'D']
    counts, unreach, c, u = [], [], 0, 0
    for k in cells:
        if k == 'D':
            c = 0
        elif k in 'FT' and k:
            c += 1
        shown = c
        if c > n:
            u, c = 1, 0
        if k == 'H':
            u = 0
        counts.append(shown)
        unreach.append(u)

    f = figure.Fig(W, 520, 'UNREACHABLE',
                   'more than %d confirms failed in a row and the device is not visited, until it is heard again' % n)
    y = f.top + 16
    rows = [(y, 'confirm', 'each, as it comes'), (y + CH + 26, 'in a row', 'failed or timed out'),
            (y + 2 * (CH + 26), 'the device', 'item reads, REST sends')]
    for ry, name, sub in rows:
        f.text(MX, ry + 13, name, 'f-lab')
        f.text(MX, ry + 28, sub, 'f-sub')

    for i, k in enumerate(cells):
        x = X0 + i * CW
        kind = {'D': 'blk', 'F': 'blk', 'T': 'blk', 'N': 'gap', 'H': 'tag', '': 'gap'}[k]
        f.block(x, rows[0][0], CW, CH, k or '·', None, kind, center=True)
        f.text(x + CW / 2.0, rows[1][0] + 21, str(counts[i]), 'f-num', 'middle')
    # the device's state, a bar along the cells
    yd = rows[2][0]
    first = unreach.index(1)
    last = len(unreach) - 1 - unreach[::-1].index(1)
    f.block(X0, yd, first * CW, CH, 'visited', None, 'blk')
    f.block(X0 + first * CW, yd, (last - first + 1) * CW, CH, 'unreachable', None, 'amb', center=True)
    f.block(X0 + (last + 1) * CW, yd, (len(cells) - last - 1) * CW, CH, 'visited', None, 'blk', center=True)

    yk = yd + CH + 30
    f.text(MX, yk, 'F failed  ·  T timed out  ·  D delivered, which clears the count  ·  N no room, which '
           'leaves it  ·  H a frame or a poll heard', 'f-sub')
    f.text(MX, yk + 16, 'interviews and binding rounds ignore it; a sleeper is sent to only right after it '
           'was heard, whatever its count', 'f-sub')

    ly = f.legend(yk + 50, [('blk', 'a confirm'), ('tag', 'heard from the device'), ('gap', 'leaves the count, or '
                                                                                         'nothing sent'),
                            ('amb', 'not visited')])

    # played: each confirm in turn, the count as it stands
    m = motion.Motion(f, 'aps-unreachable', period=16)
    dt = 0.55
    for i in range(len(cells)):
        x = X0 + i * CW
        m.at(0.4 + i * dt, 0.4 + (i + 1) * dt,
             '<rect x="%g" y="%g" width="%g" height="%g" rx="2" style="fill: none; stroke: var(--amber); '
             'stroke-width: 3"/>' % (x - 1, rows[0][0] - 1, CW + 2, rows[1][0] + 30 - rows[0][0] + 2), 0)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-unreachable', build, paths=PATHS, symbols=SYMBOLS))
