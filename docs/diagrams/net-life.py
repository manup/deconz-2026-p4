#!/usr/bin/env python3
"""A network's life: zigbee's states, and the actor's load and last save around them.

    python3 diagrams/life.py --root <deconz-2026-p4>     # images/life.png
Brief: life.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

BW, BH = 168, 52
C0, C1, C2, C3 = 40, 270, 500, 740
W = C3 + BW + MX + 16

PATHS = ['src/zigbee/zigbee.c', 'src/zigbee/zigbee_actor.c', 'src/zigbee/zigbee_db_sync.c']
SYMBOLS = ['ZIGBEE_STATE_SCANNING', 'ZIGBEE_STATE_STARTING', 'ZIGBEE_STATE_UP', 'ZIGBEE_STATE_LOST',
           'ZIGBEE_STATE_FAILED', 'ZIGBEE_STATE_STOPPING', 'ZIGBEE_STATE_STOPPED',
           'ZIGBEE_DB_SYNC_LOADED', 'ZIGBEE_DB_SYNC_NOTHING_SAVED', 'ZIGBEE_DB_SYNC_UNREADABLE',
           'ZigbeeDbSync_SaveFinal']


def mid(x):
    return x + BW / 2.0


def svgOf(draw):
    """What draw puts on a figure, as SVG text, for motion to show or the still to keep."""
    g = figure.Fig(W, 10)
    draw(g)
    return ''.join(g.parts)


def hot(x, y, name, sub):
    """A state or step lit: what motion shows while the network is in it."""
    return svgOf(lambda g: g.block(x, y, BW, BH, name, sub, 'amb'))


def build():
    f = figure.Fig(W, 760, 'A NETWORK\'S LIFE',
                   'net\'s states, with the actor\'s load before them and its last save after')
    y1 = f.top + 44
    y2 = y1 + 120
    y3 = y2 + 110
    y4 = y3 + 130
    E = {}

    def arrow(key, pts):
        E[key] = pts
        f.arrow(pts)

    # the actor's steps, on bands
    f.band(C0 - S4, y1 - 30, BW + 2 * S4, y3 + BH + S4 - (y1 - 30), 'ZIGBEE_ACTOR')
    f.band(C3 - S4, y4 - 30, BW + 2 * S4, BH + 30 + S4, 'ZIGBEE_ACTOR')

    # the way in from the supervisor
    f.arrow([(C0 + 120, y1 - 52), (C0 + 120, y1 - 2)])
    f.text(C0 + 120 + S2, y1 - 40, 'start', 'f-sub')

    f.block(C0, y1, BW, BH, 'load', 'the kept network, if any')
    f.block(C2, y1, BW, BH, 'STARTING', 'the RCP comes up')
    f.block(C3, y1, BW, BH, 'UP', 'saved now, then when due')
    f.block(C1, y2, BW, BH, 'SCANNING', 'picks the channel')
    f.block(C3, y2, BW, BH, 'LOST', 'the RCP is away')
    m = motion.Motion(f, 'net-life', period=22)
    m.still(svgOf(lambda g: g.block(C0, y3, BW, BH, 'start fails', 'nothing is formed over it', 'amb')))
    f.block(C2, y3, BW, BH, 'FAILED', 'did not come up')
    f.block(C3, y4, BW, BH, 'last save', 'the network as it is')
    f.block(C2, y4, BW, BH, 'STOPPING', 'requests flushed')
    f.block(C1, y4, BW, BH, 'STOPPED', None)

    a = y1 + BH / 2.0
    # load -> STARTING
    arrow('start', [(C0 + BW + 1, a), (C2 - 2, a)])
    f.text((C0 + BW + C2) / 2.0, a - 8, 'kept: it comes back', 'f-sub', 'middle')
    f.text((C0 + BW + C2) / 2.0, a + 16, 'or new on a named channel', 'f-sub', 'middle')
    # load -> SCANNING
    b = y2 + BH / 2.0
    arrow('scan', [(C0 + BW - 40, y1 + BH + 1), (C0 + BW - 40, b), (C1 - 2, b)])
    f.text(C0 + BW - 40 + S2, y1 + BH + 30, 'none kept, no channel', 'f-sub')
    # SCANNING -> STARTING
    arrow('chosen', [(C1 + BW + 1, b), (C2 + 40, b), (C2 + 40, y1 + BH + 2)])
    f.text(C2 + 40 - S2, y1 + BH + 30, 'channel chosen', 'f-sub', 'end')
    # load -> start fails
    f.arrow([(C0 + 40, y1 + BH + 1), (C0 + 40, y3 - 2)])
    f.text(C0 + 40 + S2, y3 - 16, 'unreadable', 'f-msg')
    # STARTING -> UP
    arrow('up', [(C2 + BW + 1, a), (C3 - 2, a)])
    f.text((C2 + BW + C3) / 2.0, a - 8, 'up', 'f-sub', 'middle')
    # STARTING -> FAILED
    f.arrow([(C2 + BW - 40, y1 + BH + 1), (C2 + BW - 40, y3 - 2)])
    f.text(C2 + BW - 40 + S2, y3 - 30, 'failed', 'f-sub')
    # UP <-> LOST
    arrow('lost', [(C3 + 50, y1 + BH + 1), (C3 + 50, y2 - 2)])
    f.text(C3 + 50 - S2, (y1 + BH + y2) / 2.0 + 4, 'RCP lost', 'f-sub', 'end')
    arrow('back', [(C3 + 110, y2 - 1), (C3 + 110, y1 + BH + 2)])
    f.text(C3 + 110 + S2, (y1 + BH + y2) / 2.0 + 4, 'RCP back', 'f-sub')

    # the stop
    d = y4 + BH / 2.0
    arrow('stop', [(C3 + 120, y2 + BH + 1), (C3 + 120, y4 - 2)])
    f.text(C3 + 120 - S2, y3 + 20, 'stop, from UP', 'f-sub', 'end')
    f.text(C3 + 120 - S2, y3 + 35, 'or LOST', 'f-sub', 'end')
    arrow('saved', [(C3 - 1, d), (C2 + BW + 2, d)])
    f.arrow([(C2 + 40, y3 + BH + 1), (C2 + 40, y4 - 2)])
    f.text(C2 + 40 - S2, y3 + BH + 30, 'stop, from FAILED,', 'f-sub', 'end')
    f.text(C2 + 40 - S2, y3 + BH + 45, 'SCANNING or STARTING', 'f-sub', 'end')
    arrow('stopped', [(C2 - 1, d), (C1 + BW + 2, d)])
    f.text((C1 + BW + C2) / 2.0, d - 8, 'stopped', 'f-sub', 'middle')

    ly = f.legend(y4 + BH + 40, [('blk', 'a state of net, or a step'),
                                  ('band', 'the actor\'s steps around net'),
                                  ('amb', 'a kept network is never replaced'),
                                  ('out', 'a transition')])

    # played: a first run, nothing kept and no channel named; the RCP lost once; a stop
    m.at(0, m.period - 0.02, svgOf(lambda g: g.block(C0, y3, BW, BH, 'start fails', 'nothing is formed over it')), 0)
    run = [('load', C0, y1, 'load', 'the kept network, if any', None),
           ('SCANNING', C1, y2, 'SCANNING', 'picks the channel', 'scan'),
           ('STARTING', C2, y1, 'STARTING', 'the RCP comes up', 'chosen'),
           ('UP', C3, y1, 'UP', 'saved now, then when due', 'up'),
           ('LOST', C3, y2, 'LOST', 'the RCP is away', 'lost'),
           ('UP', C3, y1, 'UP', 'saved now, then when due', 'back'),
           ('last save', C3, y4, 'last save', 'the network as it is', 'stop'),
           ('STOPPING', C2, y4, 'STOPPING', 'requests flushed', 'saved'),
           ('STOPPED', C1, y4, 'STOPPED', None, 'stopped')]
    t, dwell, tr = 0.4, 1.8, 0.5
    for i, (_k, x, y, name, sub, edge) in enumerate(run):
        if edge:
            m.at(t - tr, t, motion.hotEdge(E[edge]))
            m.travel(E[edge], t - tr, t)
        stay = dwell if i < len(run) - 1 else m.period - t - 0.3
        m.at(t, t + stay, hot(x, y, name, sub))
        t += stay + tr
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-life', build, paths=PATHS, symbols=SYMBOLS))
