#!/usr/bin/env python3
"""A network's life: net's states, and the actor's load and last save around them.

    python3 diagrams/life.py --root <deconz-2026-p4>     # images/life.png
Brief: life.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

BW, BH = 168, 52
C0, C1, C2, C3 = 40, 270, 500, 740
W = C3 + BW + MX + 16

PATHS = ['src/net/net.c', 'src/net/net_actor.c', 'src/net/net_keeper.c']
SYMBOLS = ['NET_STATE_SCANNING', 'NET_STATE_STARTING', 'NET_STATE_UP', 'NET_STATE_LOST',
           'NET_STATE_FAILED', 'NET_STATE_STOPPING', 'NET_STATE_STOPPED',
           'NET_KEEPER_LOADED', 'NET_KEEPER_NOTHING_SAVED', 'NET_KEEPER_UNREADABLE',
           'NetKeeper_SaveFinal']


def mid(x):
    return x + BW / 2.0


def build():
    f = figure.Fig(W, 760, 'A NETWORK\'S LIFE',
                   'net\'s states, with the actor\'s load before them and its last save after')
    y1 = f.top + 44
    y2 = y1 + 120
    y3 = y2 + 110
    y4 = y3 + 130

    # the actor's steps, on bands
    f.band(C0 - S4, y1 - 30, BW + 2 * S4, y3 + BH + S4 - (y1 - 30), 'NET_ACTOR')
    f.band(C3 - S4, y4 - 30, BW + 2 * S4, BH + 30 + S4, 'NET_ACTOR')

    # the way in from the supervisor
    f.arrow([(C0 + 120, y1 - 52), (C0 + 120, y1 - 2)])
    f.text(C0 + 120 + S2, y1 - 40, 'start', 'f-sub')

    f.block(C0, y1, BW, BH, 'load', 'the kept network, if any')
    f.block(C2, y1, BW, BH, 'STARTING', 'the RCP comes up')
    f.block(C3, y1, BW, BH, 'UP', 'saved now, then when due')
    f.block(C1, y2, BW, BH, 'SCANNING', 'picks the channel')
    f.block(C3, y2, BW, BH, 'LOST', 'the RCP is away')
    f.block(C0, y3, BW, BH, 'start fails', 'nothing is formed over it', 'amb')
    f.block(C2, y3, BW, BH, 'FAILED', 'did not come up')
    f.block(C3, y4, BW, BH, 'last save', 'the network as it is')
    f.block(C2, y4, BW, BH, 'STOPPING', 'requests flushed')
    f.block(C1, y4, BW, BH, 'STOPPED', None)

    a = y1 + BH / 2.0
    # load -> STARTING
    f.arrow([(C0 + BW + 1, a), (C2 - 2, a)])
    f.text((C0 + BW + C2) / 2.0, a - 8, 'kept: it comes back', 'f-sub', 'middle')
    f.text((C0 + BW + C2) / 2.0, a + 16, 'or new on a named channel', 'f-sub', 'middle')
    # load -> SCANNING
    b = y2 + BH / 2.0
    f.arrow([(C0 + BW - 40, y1 + BH + 1), (C0 + BW - 40, b), (C1 - 2, b)])
    f.text(C0 + BW - 40 + S2, y1 + BH + 30, 'none kept, no channel', 'f-sub')
    # SCANNING -> STARTING
    f.arrow([(C1 + BW + 1, b), (C2 + 40, b), (C2 + 40, y1 + BH + 2)])
    f.text(C2 + 40 - S2, y1 + BH + 30, 'channel chosen', 'f-sub', 'end')
    # load -> start fails
    f.arrow([(C0 + 40, y1 + BH + 1), (C0 + 40, y3 - 2)])
    f.text(C0 + 40 + S2, y3 - 16, 'unreadable', 'f-msg')
    # STARTING -> UP
    f.arrow([(C2 + BW + 1, a), (C3 - 2, a)])
    f.text((C2 + BW + C3) / 2.0, a - 8, 'up', 'f-sub', 'middle')
    # STARTING -> FAILED
    f.arrow([(C2 + BW - 40, y1 + BH + 1), (C2 + BW - 40, y3 - 2)])
    f.text(C2 + BW - 40 + S2, y3 - 30, 'failed', 'f-sub')
    # UP <-> LOST
    f.arrow([(C3 + 50, y1 + BH + 1), (C3 + 50, y2 - 2)])
    f.text(C3 + 50 - S2, (y1 + BH + y2) / 2.0 + 4, 'RCP lost', 'f-sub', 'end')
    f.arrow([(C3 + 110, y2 - 1), (C3 + 110, y1 + BH + 2)])
    f.text(C3 + 110 + S2, (y1 + BH + y2) / 2.0 + 4, 'RCP back', 'f-sub')

    # the stop
    d = y4 + BH / 2.0
    f.arrow([(C3 + 120, y2 + BH + 1), (C3 + 120, y4 - 2)])
    f.text(C3 + 120 - S2, y3 + 20, 'stop, from UP', 'f-sub', 'end')
    f.text(C3 + 120 - S2, y3 + 35, 'or LOST', 'f-sub', 'end')
    f.arrow([(C3 - 1, d), (C2 + BW + 2, d)])
    f.arrow([(C2 + 40, y3 + BH + 1), (C2 + 40, y4 - 2)])
    f.text(C2 + 40 - S2, y3 + BH + 30, 'stop, from FAILED,', 'f-sub', 'end')
    f.text(C2 + 40 - S2, y3 + BH + 45, 'SCANNING or STARTING', 'f-sub', 'end')
    f.arrow([(C2 - 1, d), (C1 + BW + 2, d)])
    f.text((C1 + BW + C2) / 2.0, d - 8, 'stopped', 'f-sub', 'middle')

    ly = f.legend(y4 + BH + 40, [('blk', 'a state of net, or a step'),
                                  ('band', 'the actor\'s steps around net'),
                                  ('amb', 'a kept network is never replaced'),
                                  ('out', 'a transition')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-life', build, paths=PATHS, symbols=SYMBOLS))
