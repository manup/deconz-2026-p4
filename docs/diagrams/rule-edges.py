#!/usr/bin/env python3
"""When a condition on the event's own item holds: six sets of one item, five operators.

    python3 diagrams/rule-edges.py          # images/rule-edges.png
Brief: rule-edges.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/rule/rule.c', 'src/rule/rule.h']
SYMBOLS = ['RULE_OP_EQ', 'RULE_OP_NE', 'RULE_OP_GT', 'RULE_OP_LT', 'RULE_OP_DX', 'Rules_OnItem']

VALUES = [0, 1, 1, 2, 3, 0]          # each set's value; the one before the first was 0
OPS = [('eq 1', lambda v, p: v == 1 and v != p),
       ('ne 1', lambda v, p: v != 1 and v != p),
       ('gt 1', lambda v, p: v > 1 and not p > 1),
       ('lt 1', lambda v, p: v < 1 and not p < 1),
       ('dx', lambda v, p: v != p)]
LX = MX + 150                         # the first event's column starts here
CW = (W - MX - LX) / float(len(VALUES))
RH = 34


def build():
    f = figure.Fig(W, 600, 'WHEN A CONDITION HOLDS',
                   'on an event of its own item, a condition holds only when that event made it so')
    # the item's value, a step line over the columns
    py0 = f.top + 30
    ph = 90
    vmax = 3.0

    def vy(v):
        return py0 + ph - v / vmax * (ph - 14)

    f.text(MX, py0 + 12, 'the item', 'f-lab')
    f.text(MX, py0 + 28, 'its value at each set', 'f-sub')
    f.line([(LX, py0 + ph), (W - MX, py0 + ph)], 'f-rule')
    prev = 0
    pts = [(LX, vy(prev))]
    for i, v in enumerate(VALUES):
        x0 = LX + i * CW
        pts += [(x0 + CW / 2.0, vy(prev)), (x0 + CW / 2.0, vy(v))]
        prev = v
    pts.append((W - MX, vy(prev)))
    f.line(pts, 'f-out')
    for i, v in enumerate(VALUES):
        cx = LX + i * CW + CW / 2.0
        f.raw('<circle class="k-ink" cx="%g" cy="%g" r="3.5"/>' % (cx, vy(v)))
        f.text(cx + S2, vy(v) - 6, str(v), 'f-num')

    # the events' row, then one row per operator
    ey = py0 + ph + 26
    f.text(MX, ey + 4, 'its event', 'f-lab')
    for i in range(len(VALUES)):
        cx = LX + i * CW + CW / 2.0
        f.text(cx, ey + 4, 'set %d' % (i + 1), 'f-axl', 'middle')
    gy = ey + 18
    marks = []
    for r, (name, holds) in enumerate(OPS):
        y = gy + r * (RH + 6)
        f.rect(MX, y, W - 2 * MX, RH, 'f-blk')
        f.text(MX + S3, y + RH / 2.0 + 4.5, name, 'f-id')
        prev = 0
        for i, v in enumerate(VALUES):
            if holds(v, prev):
                cx = LX + i * CW + CW / 2.0
                marks.append((i, motion.rect(cx - 30, y + 7, 60, RH - 14, 'f-pass', rx=3) +
                              motion.text(cx, y + RH / 2.0 + 4, 'holds', 'f-num', 'middle').replace(
                                  'class="f-num"', 'class="f-num" style="fill: var(--on-amber)"')))
            prev = v
    for i in range(1, len(VALUES)):
        x = LX + i * CW
        f.line([(x, gy - 2), (x, gy + len(OPS) * (RH + 6) - 4)], 'f-life')

    m = motion.Motion(f, 'rule-edges', period=12)
    for _, body in marks:
        m.still(body)
    step = 1.5
    for i in range(len(VALUES)):
        t = 0.6 + i * step
        x0 = LX + i * CW
        m.at(t, t + step, motion.rect(x0 + 2, gy - 4, CW - 4, len(OPS) * (RH + 6), 'f-alt'))
        for k, body in marks:
            if k == i:
                m.at(t + 0.2, 12, body)

    ny = gy + len(OPS) * (RH + 6) + 18
    f.text(MX, ny, 'An event of another item only reads this one: eq 1 then holds while the value is 1.', 'f-sub')
    f.text(MX, ny + 16, 'ddx, in and not in wait on time, a tick each second; stable never triggers, it is only read.', 'f-sub')
    ly = f.legend(ny + 46, [('pass', 'the condition holds at this set'), ('blk', 'a condition on the item'),
                            ('out', "the item's value")])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rule-edges', build, paths=PATHS, symbols=SYMBOLS))
