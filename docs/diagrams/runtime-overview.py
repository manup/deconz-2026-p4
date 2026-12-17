#!/usr/bin/env python3
"""The actor runtime: a thread per queue, the actor service between the queues.

    python3 diagrams/runtime-overview.py --root <deconz-2026-p4>    # images/runtime-overview.png
Brief: runtime-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1120
PAD = 10
AW, AH, AG = 112, 44, 10            # an actor block, its height, the gap between two
CW = 2 * AW + AG + 2 * PAD          # the core band holds two columns
OW = 132 + 2 * PAD                  # every other band holds one
BG = (W - 2 * MX - CW - 5 * OW) / 5.0

PATHS = ['src/runtime/rt.c', 'src/runtime/timer.c', 'src/runtime/lifecycle.h', 'src/runtime/stats.h',
         'src/runtime/rt_ids.h', 'src/app/main.c', 'src/app/supervisor.c', 'src/core/core_actor.c', 'src/core/core.c',
         'src/rest/rest_actor.c', 'src/webapp/stats_actor.c', 'src/zigbee/zigbee_actor.c',
         'src/store/store.c', 'src/http/http_actor.c', 'src/discovery/discovery_actor.c',
         'vendor/actor_model/am_service/am_service.c']
SYMBOLS = ['RT_QUEUE_CORE', 'RT_QUEUE_TIMER', 'RT_QUEUE_ZIGBEE0', 'RT_QUEUE_STORE', 'RT_QUEUE_IO',
           'RT_QUEUE_DISCOVERY',
           'Rt_StartQueueThread', 'Rt_StartThread', 'AM_Alloc', 'Rt_Init', 'Rt_Shutdown']


def build():
    f = figure.Fig(W, 640, 'ACTOR RUNTIME',
                   'every actor sits on one queue, every queue has one thread; '
                   'threads meet only in the queues')
    bt = f.top + 8                   # the bands' top
    bh = 196                         # the bands' height
    qy = bt + bh - PAD - 40          # the queues' row
    xs = [MX]
    for w in (CW, OW, OW, OW, OW):
        xs.append(xs[-1] + w + BG)
    widths = [CW, OW, OW, OW, OW, OW]
    names = ['CORE THREAD', 'TIMER THREAD', 'NET0 THREAD', 'STORE THREAD', 'IO THREAD', 'DISCOVERY THREAD']
    queues = ['core queue', 'timer queue', 'zigbee0 queue', 'store queue', 'io queue', 'discovery queue']
    for x, w, n, q in zip(xs, widths, names, queues):
        f.band(x, bt, w, bh, n)
        f.block(x + PAD, qy, w - 2 * PAD, 40, q, None, 'amb', center=True)

    # the actors each thread calls
    r1, r2 = bt + 28, bt + 28 + AH + S2
    x0 = xs[0] + PAD
    f.block(x0, r1, AW, AH, 'supervisor', 'starts, stops', 'hd')
    f.block(x0 + AW + AG, r1, AW, AH, 'model', 'the core actor', 'hd')
    f.block(x0, r2, AW, AH, 'rest', 'the REST API', 'hd')
    f.block(x0 + AW + AG, r2, AW, AH, 'stats', 'the web app\'s', 'hd')
    one = [('timer', 'sends timeouts', 'blk'), ('zigbee actor', 'network 0', 'hd'),
           ('store', 'the database', 'hd'), ('http', 'polls its sockets', 'hd'),
           ('discovery', 'answers SSDP', 'hd')]
    for x, (n, s, k) in zip(xs[1:], one):
        f.block(x + PAD, r1, OW - 2 * PAD, AH, n, s, k)
    # the thread calls its actors, from the queue
    for x, w in zip(xs, widths):
        cx = x + w / 2.0
        top = r2 + AH if x == xs[0] else r1 + AH
        f.arrow([(cx, qy - 1), (cx, top + 2)])
    f.text(xs[0] + CW / 2.0 + S2, (r2 + AH + qy) / 2.0 + 4, 'calls', 'f-sub')

    # the service between the queues
    sy = bt + bh + 64
    sh = 52
    f.block(MX, sy, W - 2 * MX, sh, 'actor service', None, 'keep', center=True)
    for x, w in zip(xs, widths):
        cx = x + w / 2.0
        f.line([(cx, bt + bh + 2), (cx, sy - 2)], 'f-out', 'ink', tail=True)
    f.text(xs[0] + CW / 2.0 + S2, bt + bh + 28, 'a message sent is copied', 'f-sub')
    f.text(xs[0] + CW / 2.0 + S2, bt + bh + 42, 'into its receiver\'s queue', 'f-sub')

    # the runtime's other parts, and main
    ry = sy + sh + 64
    rh = 52
    mw = 196
    f.block(MX, ry, mw, rh, 'main', 'sets it up, shuts it down', 'hd')
    gx = MX + mw + 56
    pw = (W - MX - gx - 3 * 16) / 4.0
    parts = [('rt', 'its memory, the threads'), ('lifecycle', 'start, stop, state'),
             ('stats', 'an actor\'s report'), ('rt_ids', 'every id')]
    px = [gx + i * (pw + 16) for i in range(4)]
    for x, (n, s) in zip(px, parts):
        f.block(x, ry, pw, rh, n, s)
    f.arrow([(MX + mw + 1, ry + rh / 2.0), (gx - 2, ry + rh / 2.0)])
    rx = px[0] + pw / 2.0
    f.arrow([(rx, ry - 1), (rx, sy + sh + 2)])
    f.text(rx + S2, sy + sh + 24, 'memory', 'f-sub')

    ly = f.legend(ry + rh + 40, [('amb', 'a queue: the only way between threads'),
                                 ('band', 'a thread'), ('blk', 'a part of the runtime'),
                                 ('hd', 'another module\'s actor'),
                                 ('keep', 'vendored, not this project\'s')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('runtime-overview', build, paths=PATHS, symbols=SYMBOLS))
