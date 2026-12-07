#!/usr/bin/env python3
"""The http module in one picture: the io thread, the core thread, the memory between them.

    python3 diagrams/http-overview.py --root <deconz-2026-p4>    # images/http-overview.png
Brief: http-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

CW, GC, G, BW, SW = 124, 96, 40, 250, 208   # clients, their gap, gaps, a thread's blocks, the shared column
PAD = 16                                # a band around its blocks
XC = MX                                 # clients
XI = XC + CW + GC + PAD                 # the io thread's blocks
XS = XI + BW + PAD + G                  # the shared memory
XH = XS + SW + G + PAD                  # the core thread's blocks
W = XH + BW + PAD + MX
BH = 52

PATHS = ['src/http/http_actor.c', 'src/http/http_conn.c', 'src/http/http_store.c',
         'src/webapp/stats_actor.c', 'src/rest/rest_actor.c', 'src/app/supervisor.c']
SYMBOLS = ['RT_QUEUE_IO', 'RT_QUEUE_CORE', 'HttpActor_Slot', 'HttpActor_Store', 'LIFECYCLE_M_START',
           'LIFECYCLE_M_STOP']


def build():
    f = figure.Fig(W, 640, 'THE HTTP MODULE',
                   'one thread owns every socket; handlers get requests as messages and hand '
                   'bodies back through the store')
    top = f.top + 34
    r1 = top                    # supervisor
    r2 = r1 + BH + 26           # the body slots
    r3 = r2 + BH + 26           # the store
    r4 = r3 + BH + 30           # the messages
    r5 = r4 + 112               # http_conn
    bot = r5 + BH

    f.band(XI - PAD, top - 30, BW + 2 * PAD, bot + PAD - (top - 30), 'IO THREAD')
    f.band(XH - PAD, top - 30, BW + 2 * PAD, r4 + 58 + PAD - (top - 30), 'CORE THREAD')

    # the io thread: the actor across the first four rows, a connection under it
    ah = r4 + 58 - r1
    f.block(XI, r1, BW, ah, 'http_actor', 'polls every socket, routes requests', 'blk')
    f.text(XI + S3, r1 + ah / 2.0 + 29, "answers a web root's files itself", 'f-sub')
    f.block(XI, r5, BW, BH, 'http_conn', 'one per connection; knows no socket')
    x = XI + BW / 2.0
    f.line([(x, r1 + ah + 2), (x, r5 - 2)], 'f-out', 'ink', tail=True)
    f.text(x + S2, (r1 + ah + r5) / 2.0 + 4, 'octets in, octets out', 'f-sub')

    # outside: the clients
    f.block(XC, r2, CW, r3 + BH - r2, 'clients', 'browsers, REST apps', 'tag', center=True)
    ym = (r2 + r3 + BH) / 2.0
    f.line([(XC + CW + 2, ym), (XI - 2, ym)], 'f-out', 'ink', tail=True)
    f.text(XC + CW + (GC + PAD) / 2.0, ym - 22, 'HTTP/1.1,', 'f-sub', 'middle')
    f.text(XC + CW + (GC + PAD) / 2.0, ym - 8, 'WebSocket', 'f-sub', 'middle')

    # the core thread
    f.block(XH, r1, BW, BH, 'supervisor', 'starts and stops it', 'tag')
    hh = r4 + 58 - r2
    f.block(XH, r2, BW, hh, "a site's handler", 'the stats actor: the web app', 'tag')
    f.text(XH + S3, r2 + hh / 2.0 + 27, 'the REST actor: the API', 'f-sub')

    # start, stop: across the top
    y = r1 + BH / 2.0
    f.arrow([(XH - 2, y), (XI + BW + 2, y)])
    f.text(XS + SW / 2.0, y - 8, 'start, stop', 'f-sub', 'middle')

    # the body slots: from the actor to the handler
    f.block(XS, r2, SW, BH, 'body slots', "a request's body, the handler's", 'amb')
    y = r2 + BH / 2.0
    f.arrow([(XI + BW + 2, y), (XS - 2, y)])
    f.arrow([(XS + SW + 2, y), (XH - 2, y)])

    # the store: from the handler back to the actor
    f.block(XS, r3, SW, BH, 'store', 'answer and event bodies, by id', 'amb')
    y = r3 + BH / 2.0
    f.arrow([(XH - 2, y), (XS + SW + 2, y)])
    f.arrow([(XS - 2, y), (XI + BW + 2, y)])

    # the messages
    y = r4 + 12
    f.arrow([(XI + BW + 2, y), (XH - 2, y)])
    f.text(XS + SW / 2.0, y - 7, 'request, or: send the next event', 'f-sub', 'middle')
    y = r4 + 44
    f.arrow([(XH - 2, y), (XI + BW + 2, y)])
    f.text(XS + SW / 2.0, y - 7, 'answer, or event: an id in the store', 'f-sub', 'middle')

    ly = f.legend(bot + PAD + 36, [('amb', 'memory both threads touch'), ('blk', 'a part of the module'),
                                    ('band', 'the thread it runs on'), ('tag', 'outside the module'),
                                    ('out', 'a message, or a copy into memory')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('http-overview', build, paths=PATHS, symbols=SYMBOLS))
