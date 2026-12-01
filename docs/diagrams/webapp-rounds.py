#!/usr/bin/env python3
"""The stats actor's rounds over three seconds: a frame a second after the last, each round over
when every owner has reported or 250 ms have passed, a GET's round filling the place too.

    python3 diagrams/webapp-rounds.py          # images/webapp-rounds.png
Brief: webapp-rounds.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
X0, PX = 170, 270
LH = 44

PATHS = ['src/webapp/stats_actor.c', 'src/webapp/stats_actor.h']
SYMBOLS = ['STATS_ACTOR_WAIT_MS', 'STATS_ACTOR_PUSH_MS', 'STATS_M_REPORT', 'HTTP_M_EVENT_READY']

ROUNDS = [(0.00, 0.04), (1.04, 1.29), (2.29, 2.33), (2.60, 2.63)]
REPORTS = {'store': [0.01, 1.05, 2.30, 2.61], 'network 0': [0.03, 1.40, 2.32, 2.62],
           'http actor': [0.02, 1.06, 2.31, 2.61]}
FRAMES = [0.04, 1.29, 2.33, 2.63]


def X(t):
    return X0 + t * PX


def build():
    f = figure.Fig(W, 520, 'A FRAME A SECOND',
                   'each round ends when every owner has reported, or after 250 ms; the next a second after the '
                   'last frame')
    top = f.top + 24
    lanes = ['round', 'store', 'network 0', 'http actor', 'the page']
    Y = {}
    for i, name in enumerate(lanes):
        y = top + i * LH
        Y[name] = y
        f.text(MX, y + 4, name, 'f-lab')
        f.line([(X0 - 10, y), (X(3.2), y)], 'f-rule')
    ya = Y['the page'] + 34
    f.line([(X0 - 10, ya), (X(3.2), ya)], 'f-rule')
    for k in range(4):
        f.line([(X(k), ya), (X(k), ya + 5)], 'f-tickm')
        f.text(X(k), ya + 18, '%d s' % k, 'f-axl', 'middle')

    lit = []                                  # (time, svg lit)
    for t0, t1 in ROUNDS:
        w = max(X(t1) - X(t0), 6)
        f.rect(X(t0), Y['round'] - 9, w, 18, 'f-blk', rx=2)
        lit.append((t0, motion.rect(X(t0), Y['round'] - 9, w, 18, 'f-now', rx=2)))
    f.text(X(1.04) + 4, Y['round'] - 14, 'network 0 late: 250 ms', 'f-num')
    f.text(X(2.60) + 6, Y['round'] - 14, "a GET's round", 'f-num')
    for owner, times in REPORTS.items():
        for t in times:
            late = owner == 'network 0' and t == 1.40
            f.raw('<circle class="%s" cx="%g" cy="%g" r="5"/>' % ('f-gap' if late else 'k-ink', X(t), Y[owner]))
            lit.append((t, '<circle class="f-now" cx="%g" cy="%g" r="6"/>' % (X(t), Y[owner])))
    # network 0 not answered at the round's end: its last report goes in
    f.raw('<circle class="f-fail" cx="%g" cy="%g" r="5"/>' % (X(1.29), Y['network 0']))
    f.text(X(1.29) - 8, Y['network 0'] + 18, 'its last report, marked not answered', 'f-sub', 'end')
    f.text(X(1.40) + 8, Y['network 0'] - 8, 'late: kept for the next', 'f-sub')
    for t in FRAMES:
        f.arrow([(X(t), Y['round'] + 11), (X(t), Y['the page'] - 7)])
        lit.append((t, motion.hotEdge([(X(t), Y['round'] + 11), (X(t), Y['the page'] - 7)])))
    f.hbracket(X(0.04), X(1.04), Y['the page'] + 10, '1 s', below=True)
    f.hbracket(X(1.29), X(2.29), Y['the page'] + 10, '1 s', below=True)
    f.text(X(2.60), Y['the page'] + 24, 'GET /stats', 'f-num')

    m = motion.Motion(f, 'webapp-rounds', period=5)
    head = '<path d="M0 %g V%g" style="stroke: var(--amber); stroke-width: 2"/>' % (top - 14, ya)
    m.travel([(X(0), 0), (X(3.2), 0)], 0.3, 3.5, head)
    m.at(3.5, 4.6, '<g transform="translate(%g 0)">%s</g>' % (X(3.2), head))
    for t, svg in lit:
        m.at(0.3 + t, 0.3 + t + 0.4, svg)
    m.still(motion.rect(X(1.04), Y['round'] - 9, X(1.29) - X(1.04), 18, 'f-amb', rx=2))

    ly = f.legend(ya + 50, [('blk', 'a round, asks to snapshot'), ('amb', 'a round that waits for a late owner'),
                            ('out', 'a frame to the page')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('webapp-rounds', build, paths=PATHS, symbols=SYMBOLS))
