#!/usr/bin/env python3
"""When the discovery actor tells: its socket tried each second, its identity asked each second
until the bridge id is known, then NOTIFYs every 20 s; a search before that goes unanswered.

    python3 diagrams/discovery-timeline.py          # images/discovery-timeline.png
Brief: discovery-timeline.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
PX = 72                                  # a second, in the first five
X0 = 250
GAP0, GAP1 = X0 + 5 * PX + 20, X0 + 5 * PX + 70
XT = {23: GAP1 + 70, 33: GAP1 + 190, 43: GAP1 + 310}

PATHS = ['src/discovery/discovery_actor.c', 'src/discovery/discovery_actor.h', 'src/discovery/discovery_ssdp.h']
SYMBOLS = ['DISCOVERY_ACTOR_ASK_MS', 'DISCOVERY_ACTOR_NOTIFY_MS', 'DISCOVERY_ACTOR_RETRY_MS', 'DISCOVERY_SSDP_ALL',
           'DISCOVERY_SSDP_ROOT']


def X(t):
    return XT[t] if t in XT else X0 + t * PX


def mark(x, y, cls, w=14, h=14):
    return motion.rect(x - w / 2.0, y - h / 2.0, w, h, cls)


def build():
    f = figure.Fig(W, 520, 'WHEN IT TELLS',
                   'nothing before the bridge id is known; then three NOTIFYs at once and every 20 s '
                   '(not to scale past 5 s)')
    lanes = [('socket', 'bound, joined to the group'), ('identity', 'asked of the REST actor'),
             ('NOTIFY', 'three, one a target'), ('M-SEARCH', 'from a client')]
    top = f.top + 44
    Y = {}
    for i, (name, sub) in enumerate(lanes):
        y = top + i * 62
        Y[name] = y
        f.text(MX, y - 2, name, 'f-lab')
        f.text(MX, y + 13, sub, 'f-sub')
        f.line([(X0 - 16, y), (W - MX, y)], 'f-rule')
    ybot = Y['M-SEARCH'] + 40

    # the axis
    ya = ybot + 8
    f.line([(X0 - 16, ya), (W - MX, ya)], 'f-rule')
    for t in range(6):
        f.line([(X(t), ya), (X(t), ya + 5)], 'f-tickm')
        f.text(X(t), ya + 18, '%d s' % t, 'f-axl', 'middle')
    for t in (23, 33, 43):
        f.line([(X(t), ya), (X(t), ya + 5)], 'f-tickm')
        f.text(X(t), ya + 18, '%d s' % t, 'f-axl', 'middle')
    f.rect(GAP0, top - 24, GAP1 - GAP0, ya - top + 24, 'f-gap', rx=2)
    f.text((GAP0 + GAP1) / 2.0, ya + 18, '…', 'f-axl', 'middle')

    parts = []        # (time, svg of the mark lit)

    def put(t, lane, cls, label=None, dx=0, sub=None):
        x, y = X(t) + dx, Y[lane]
        f.raw(mark(x, y, cls))
        if label:
            f.text(x, y - 13, label, 'f-num', 'middle')
        if sub:
            f.text(x, y + 22, sub, 'f-sub', 'middle')
        parts.append((t + dx / float(PX), mark(x, y, 'f-now')))

    # the socket: joined at the third try
    put(0, 'socket', 'f-fail', 'join')
    put(1, 'socket', 'f-fail', 'join')
    put(2, 'socket', 'f-pass', 'join', sub='joined')

    # the identity: each second, then every 20 s
    for t in (0, 1, 2):
        put(t, 'identity', 'f-none', None, sub='0' if t else 'bridge id 0')
    put(3, 'identity', 'f-blk', None, sub='its bridge id')
    put(23, 'identity', 'f-blk')
    put(43, 'identity', 'f-blk')

    # NOTIFYs: after the answer that brought the bridge id, and after each since
    for t in (3, 23, 43):
        x, y = X(t) + 20, Y['NOTIFY']
        for k in (-8, 0, 8):
            f.rect(x + k - 3, y - 8, 6, 16, 'f-blk', rx=1)
        lit = ''.join(motion.rect(x + k - 3, y - 8, 6, 16, 'f-now', rx=1) for k in (-8, 0, 8))
        parts.append((t + 0.25, lit))

    # searches: one too early, one for ssdp:all, one for upnp:rootdevice
    put(2, 'M-SEARCH', 'f-none', dx=40, sub='no answer')
    put(4, 'M-SEARCH', 'f-blk', dx=20, sub='ssdp:all: 3 answers')
    put(33, 'M-SEARCH', 'f-blk', sub='rootdevice: 1 answer')

    # in motion: a playhead, real time for the first five seconds
    m = motion.Motion(f, 'discovery-timeline', period=12)
    m.still(mark(X(3), Y['identity'], 'f-amb'))
    head = '<path d="M0 %g V%g" style="stroke: var(--amber); stroke-width: 2"/>' % (top - 22, ya)
    play = [(0.0, 0.2), (5.0, 5.2)]                  # t of the timeline, t of the loop
    m.travel([(X(0), 0), (X(5), 0)], 0.2, 5.2, head)
    m.travel([(X(5), 0), (X(23), 0)], 5.2, 5.8, head)
    m.at(5.8, 7.4, '<g transform="translate(%g 0)">%s</g>' % (X(23), head))
    m.travel([(X(23), 0), (X(33), 0)], 7.4, 7.9, head)
    m.at(7.9, 9.2, '<g transform="translate(%g 0)">%s</g>' % (X(33), head))
    m.travel([(X(33), 0), (X(43), 0)], 9.2, 9.7, head)
    m.at(9.7, 11.6, '<g transform="translate(%g 0)">%s</g>' % (X(43), head))
    del play

    def loop(t):
        if t <= 5:
            return 0.2 + t
        return {23: 5.8, 23.25: 5.9, 33: 7.9, 43: 9.7, 43.25: 9.8}.get(t, 5.8)

    for t, lit in parts:
        a = loop(t)
        m.at(a, a + 0.8, lit)

    ly = f.legend(ya + 50, [('fail', 'tried, failed'), ('pass', 'took'), ('none', 'no bridge id: nothing told'),
                            ('blk', 'an event'), ('amb', 'the bridge id known: told from now'),
                            ('gap', 'not to scale')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('discovery-timeline', build, paths=PATHS, symbols=SYMBOLS))
