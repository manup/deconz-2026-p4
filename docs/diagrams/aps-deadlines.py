#!/usr/bin/env python3
"""How long each sender waits for a confirm, against the network's own deadline, to scale.
Every duration is read from the code each time the figure is drawn.

    python3 diagrams/aps-deadlines.py --root <deconz-2026-p4>    # images/aps-deadlines.png
Brief: aps-deadlines.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = figure.PAGE
X0, X1 = 250, 820              # the scale's 0 and its end
XT = X1 + 24                   # the answer's wait, as words
LANE = 30

PATHS = ['src/zigbee/zigbee_requests.h', 'src/device/interview.h', 'src/device/bind_round.h',
         'src/device/item_read.h', 'src/device/state_change.h']
SYMBOLS = ['ZIGBEE_REQUEST_TIMEOUT_MS', 'INTERVIEW_CONFIRM_WITHIN_MS', 'INTERVIEW_ANSWER_WITHIN_MS',
           'BIND_ROUND_CONFIRM_WITHIN_MS', 'BIND_ROUND_ANSWER_RX_ON_MS', 'BIND_ROUND_ANSWER_RX_OFF_MS',
           'ITEM_READ_CONFIRM_WITHIN_MS', 'ITEM_READ_ANSWER_RX_ON_MS', 'ITEM_READ_ANSWER_RX_OFF_MS',
           'STATE_CHANGE_CONFIRM_WITHIN_MS']


def ms(rel, name):
    """A #define's milliseconds, read from the tree, in seconds."""
    with open(os.path.join(figure.ROOT, rel)) as f:
        m = re.search(r'#define\s+%s\s+(\d+)u?\b' % name, f.read())
    if not m:
        raise SystemExit('aps-deadlines: %s has no #define %s' % (rel, name))
    return int(m.group(1)) / 1000.0


def secs(s):
    return ('%g s' % s)


def build():
    net = ms('src/zigbee/zigbee_requests.h', 'ZIGBEE_REQUEST_TIMEOUT_MS')
    rows = [
        ('interview', 'each question', ms('src/device/interview.h', 'INTERVIEW_CONFIRM_WITHIN_MS'),
         'then %s for the answer' % secs(ms('src/device/interview.h', 'INTERVIEW_ANSWER_WITHIN_MS'))),
        ('binding round', 'each step', ms('src/device/bind_round.h', 'BIND_ROUND_CONFIRM_WITHIN_MS'),
         'then %s for the answer, %s from a sleeper' % (secs(ms('src/device/bind_round.h', 'BIND_ROUND_ANSWER_RX_ON_MS')),
                                          secs(ms('src/device/bind_round.h', 'BIND_ROUND_ANSWER_RX_OFF_MS')))),
        ('item read', 'each item', ms('src/device/item_read.h', 'ITEM_READ_CONFIRM_WITHIN_MS'),
         'then %s for the answer, %s from a sleeper' % (secs(ms('src/device/item_read.h', 'ITEM_READ_ANSWER_RX_ON_MS')),
                                          secs(ms('src/device/item_read.h', 'ITEM_READ_ANSWER_RX_OFF_MS')))),
        ('REST request', 'each write or frame', ms('src/device/state_change.h', 'STATE_CHANGE_CONFIRM_WITHIN_MS'),
         'then the next, or the values'),
    ]
    span = 5 * int((max([net] + [r[2] for r in rows]) + 4.99) // 5)

    def x(s):
        return X0 + (X1 - X0) * s / float(span)

    f = figure.Fig(W, 520, 'HOW LONG A CONFIRM IS WAITED FOR',
                   'to scale; with no confirm by its own deadline, a sender takes the request as '
                   'failed and tries again')
    top = f.top + 34
    step = LANE + 22
    ys = [top + i * step for i in range(len(rows) + 1)]
    bottom = ys[-1] + LANE

    # the network's deadline, a rule through every lane
    f.line([(x(net), top - 8), (x(net), bottom + 8)], 'f-tickm')
    f.text(x(net), top - 14, 'the network\'s deadline', 'f-num', 'middle')

    def lane(y, name, sub):
        f.text(MX, y + 13, name, 'f-lab')
        f.text(MX, y + 27, sub, 'f-sub')

    def seg(y, a, b, label, cls, tcls):
        f.rect(x(a), y, x(b) - x(a), LANE, cls, rx=1)
        if label:
            f.fits(label, tcls, x(b) - x(a) - 8, 'the span %g..%g s' % (a, b))
            f.text((x(a) + x(b)) / 2.0, y + LANE / 2.0 + 4, label, tcls, 'middle')

    lane(ys[0], 'the network', 'from taken to confirm')
    seg(ys[0], 0, net, '%s, then confirmed "timed out"' % secs(net), 'f-amb', 'f-num')

    for y, (name, sub, wait, answer) in zip(ys[1:], rows):
        lane(y, name, sub)
        seg(y, 0, wait, secs(wait), 'f-blk', 'f-num')
        if wait < net:
            seg(y, wait, net, 'its confirm, now stale', 'f-gap', 'f-sub')
        f.fits(answer, 'f-sub', W - MX - XT, 'the right column')
        f.text(XT, y + 19, answer, 'f-sub')
    f.text(XT, ys[1] - 6, 'once confirmed', 'f-cap')

    # the scale
    sy = bottom + 30
    f.line([(X0, sy), (X1, sy)], 'f-rule')
    for s in range(0, span + 1):
        major = s % 5 == 0
        f.line([(x(s), sy), (x(s), sy + (7 if major else 4))], 'f-tickm' if major else 'f-tick')
        if major:
            f.text(x(s), sy + 20, str(s), 'f-axl', 'middle')
    f.text(X0 - S2, sy + 20, 's', 'f-axl', 'end')

    ly = f.legend(sy + 52, [('amb', 'the network\'s deadline'), ('blk', 'a sender\'s own wait'),
                            ('gap', 'the network may still confirm; the sender has moved on')])

    # played in real time: the clock from a request taken, each wait ending as the cursor reaches it
    m = motion.Motion(f, 'aps-deadlines', period=span + 3)
    cur = '<path d="M0 %g V%g" style="fill: none; stroke: var(--amber); stroke-width: 2"/>' % (top - 4, sy)
    m.travel([(x(0), 0), (x(span), 0)], 1.0, 1.0 + span, cur)
    m.steps(1.0, 1.0, [m.text(XT, top - 14, 't = %d s' % i, 'f-num') for i in range(span + 1)])
    ends = [(ys[0], net)] + [(y, r[2]) for y, r in zip(ys[1:], rows)]
    for y, s_ in ends:
        m.at(1.0 + s_, min(1.0 + s_ + 1.6, m.period),
             '<rect x="%g" y="%g" width="%g" height="%g" rx="2" style="fill: none; stroke: var(--amber); '
             'stroke-width: 3"/>' % (x(0) - 2, y - 2, x(s_) - x(0) + 4, LANE + 4))
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-deadlines', build, paths=PATHS, symbols=SYMBOLS))
