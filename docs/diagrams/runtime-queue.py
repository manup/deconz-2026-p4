#!/usr/bin/env python3
"""One queue, one thread: the actors on the core queue take turns, a message at a time.

    python3 diagrams/runtime-queue.py          # images/runtime-queue.png
Brief: runtime-queue.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/runtime/rt.c', 'src/runtime/rt_ids.h', 'vendor/actor_model/am_service/am_service.c']
SYMBOLS = ['RT_QUEUE_CORE', 'AM_WaitMessageQueue', 'AM_Tick', 'Rt_StartQueueThread',
           'ZIGBEE_M_APS_DATA_INDICATION', 'STORE_M_JOB_DONE', 'HTTP_M_REQUEST', 'TIMER_M_EXPIRED']

SW, SH, SG = 222, 50, 6             # a slot of the queue
# what waits in the core queue, oldest first: (the actor it is for, the message, from)
WAITING = [('model', 'ZIGBEE_M_APS_DATA_INDICATION', 'zigbee0'), ('rest', 'HTTP_M_REQUEST', 'io'),
           ('supervisor', 'TIMER_M_EXPIRED', 'timer')]
ACTORS = ['supervisor', 'model', 'rest', 'stats']


def build():
    f = figure.Fig(W, 600, 'ONE QUEUE, ONE THREAD',
                   'the actors of a queue take turns: while one callback runs, every message behind it waits')
    qy = f.top + 40
    n = len(WAITING)
    wx, ww = MX + S3, 210                   # the wait, in the band
    qx = wx + ww + 40                       # the queue's head, over the take
    xs = [qx + i * (SW + SG) for i in range(4)]
    f.group(MX, qy - 18, W - 2 * MX, 'core queue', 'RT_QUEUE_CORE: messages from every other thread, oldest first')
    f.text(qx - S2, qy + SH / 2.0 + 4, 'next', 'f-lab', 'end')

    def slot(i, k, lit=False):
        actor, msg, src = WAITING[k]
        x = xs[i]
        name = motion.text(x + S2, qy + 21, msg, 'f-msg')
        if lit:
            name = name.replace('class="f-msg"', 'class="f-msg" style="fill: var(--on-amber)"')
        return (motion.rect(x, qy, SW, SH, 'f-now' if lit else 'f-blk') + name +
                motion.text(x + S2, qy + 38, 'for %s, from %s' % (actor, src), 'f-asub' if lit else 'f-sub'))

    for k, (actor, msg, src) in enumerate(WAITING):
        f.fits(msg, 'f-msg', SW - 2 * S2, 'a slot')
        f.fits('for %s, from %s' % (actor, src), 'f-sub', SW - 2 * S2, 'a slot')
    for x in xs:
        f.rect(x, qy, SW, SH, 'f-gap')

    # the thread, under the queue: it waits, takes one, calls its actor
    ty = qy + SH + 50
    f.band(MX, ty, W - 2 * MX, 134, 'CORE THREAD')
    ry = ty + 36
    f.block(wx, ry, ww, SH, 'AM_WaitMessageQueue', 'sleeps until a message comes')
    f.block(qx, ry, SW, SH, 'AM_Tick', 'one at a time, in order')
    f.arrow([(wx + ww + 1, ry + SH / 2.0), (qx - 2, ry + SH / 2.0)])
    take = [(qx + SW / 2.0, qy + SH + 1), (qx + SW / 2.0, ry - 2)]
    f.arrow(take)
    f.text(qx + SW / 2.0 + S2, qy + SH + 26, 'taken', 'f-sub')
    yb = ry + SH + 22
    f.line([(qx + SW / 2.0, ry + SH + 1), (qx + SW / 2.0, yb), (wx + ww / 2.0, yb), (wx + ww / 2.0, ry + SH + 2)],
           'f-out', 'ink')
    f.text(wx + ww / 2.0 + S2, yb + 15, 'then waits again', 'f-sub')

    # the actors it calls
    ax = qx + SW + 56
    aw = (W - MX - S3 - ax - 3 * 12) / 4.0
    axs = [ax + i * (aw + 12) for i in range(4)]
    for x, name in zip(axs, ACTORS):
        f.block(x, ry, aw, SH, name, 'its callback', 'hd', center=True)
    f.arrow([(qx + SW + 1, ry + SH / 2.0), (ax - 2, ry + SH / 2.0)])
    f.text(qx + SW + 8, ry + SH / 2.0 - 8, 'calls', 'f-sub')
    f.text(ax, ry - 10, 'the actors on the core queue', 'f-sub')

    def actor(a):
        return (motion.rect(axs[a], ry, aw, SH, 'f-now') +
                motion.text(axs[a] + aw / 2.0, ry + SH / 2.0 - 3, ACTORS[a], 'f-aid', 'middle') +
                motion.text(axs[a] + aw / 2.0, ry + SH / 2.0 + 13, 'its callback', 'f-asub', 'middle'))

    m = motion.Motion(f, 'runtime-queue', period=8)
    m.still(slot(0, 0, lit=True))
    for k in range(1, n):
        m.still(slot(k, k))
    m.still(actor(1))
    # a turn every 2.2 s: the head is taken, its actor runs, the rest move up a slot
    turn = 2.2
    for r in range(n):
        t0, t1 = 0.4 + r * turn, 0.4 + (r + 1) * turn
        for i, k in enumerate(range(r, n)):
            m.at(t0, t1, slot(i, k, lit=(i == 0)), 0)
        m.travel(take, t0 + 0.1, t0 + 0.5)
        m.at(t0 + 0.5, t1 - 0.1, actor(ACTORS.index(WAITING[r][0])))

    ly = f.legend(ty + 134 + 34, [('blk', 'a message waiting'), ('now', 'the one taken, and the callback it runs'),
                                  ('gap', 'a free slot: a full queue takes no more')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('runtime-queue', build, paths=PATHS, symbols=SYMBOLS))
