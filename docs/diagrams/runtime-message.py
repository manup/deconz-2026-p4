#!/usr/bin/env python3
"""One message's way: taken from the pool, copied into the receiver's queue, read there.

    python3 diagrams/runtime-message.py --root <deconz-2026-p4>    # images/runtime-message.png
Brief: runtime-message.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

BW, G, C, BH, PAD = 140, 24, 68, 56, 12      # steps, gaps in a thread, gaps across, height
X = [MX + PAD]
for gap in (G, G, C, C, G):
    X.append(X[-1] + BW + gap)
W = X[5] + BW + PAD + MX

PATHS = ['src/runtime/rt.c', 'vendor/actor_model/am_service/am_service.c']
SYMBOLS = ['Rt_NewMessage', 'Rt_Send', 'AM_Tick', 'AM_WaitMessageQueue']


def build():
    f = figure.Fig(W, 520, 'ONE MESSAGE',
                   'the receiver gets a copy in its own queue; the sender\'s message is back in '
                   'the pool at once')
    rt = f.top + 40                  # the row of steps
    rb = rt + BH + 84                # the pool's row
    f.band(X[0] - PAD, rt - 30, 3 * BW + 2 * G + 2 * PAD, BH + 30 + PAD, 'SENDER\'S THREAD')
    f.band(X[4] - PAD, rt - 30, 2 * BW + G + 2 * PAD, BH + 30 + PAD, 'RECEIVER\'S THREAD')

    f.block(X[0], rt, BW, BH, 'Rt_NewMessage', 'takes one')
    f.block(X[1], rt, BW, BH, 'msg_put_*', 'fills it in')
    f.block(X[2], rt, BW, BH, 'Rt_Send', 'hands it over')
    f.block(X[3], rt, BW, BH, 'its queue', 'a copy of the bytes', 'amb')
    f.block(X[4], rt, BW, BH, 'AM_Tick', 'takes the next copy')
    f.block(X[5], rt, BW, BH, 'the actor', 'reads it in place')
    ym = rt + BH / 2.0
    for i in range(5):
        f.arrow([(X[i] + BW + 1, ym), (X[i + 1] - 2, ym)])
    f.text(X[2] + BW + (C + PAD) / 2.0, ym - 8, 'copied', 'f-sub', 'middle')
    f.text(X[3] + BW + (C - PAD) / 2.0, ym - 8, 'taken', 'f-sub', 'middle')

    # the pool, under the sender: a message comes from it and goes back at once
    f.block(X[0], rb, 3 * BW + 2 * G, BH, 'message pool', 'shared by every thread')
    xa = X[0] + BW / 2.0
    f.arrow([(xa, rb - 1), (xa, rt + BH + 2)])
    xs = X[2] + BW / 2.0
    f.arrow([(xs, rt + BH + 1), (xs, rb - 2)], back=True)
    f.text(xs + S2, rt + BH + 30, 'back at once,', 'f-sub')
    f.text(xs + S2, rt + BH + 44, 'delivered or not', 'f-sub')

    # what is not delivered, and how long the copy lasts
    f.text(X[3], rt + BH + 22, 'a full queue takes no copy:', 'f-sub')
    f.text(X[3], rt + BH + 36, 'Rt_Send says so, and counts it', 'f-sub')
    f.text(X[5], rt + BH + PAD + 22, 'the next message', 'f-sub')
    f.text(X[5], rt + BH + PAD + 36, 'overwrites the copy', 'f-sub')

    # on the site: the message taken from the pool, along the steps; the pool's back at Rt_Send
    m = motion.Motion(f, 'runtime-message', period=11)
    names = [('Rt_NewMessage', 'takes one'), ('msg_put_*', 'fills it in'), ('Rt_Send', 'hands it over'),
             ('its queue', 'a copy of the bytes'), ('AM_Tick', 'takes the next copy'),
             ('the actor', 'reads it in place')]

    def lit(i):
        return (motion.rect(X[i], rt, BW, BH, 'f-now') +
                motion.text(X[i] + S3, rt + BH / 2.0 - 3, names[i][0], 'f-aid') +
                motion.text(X[i] + S3, rt + BH / 2.0 + 13, names[i][1], 'f-asub'))

    m.travel([(xa, rb - 1), (xa, rt + BH + 2)], 0.4, 0.9)
    t = 0.9
    for i in range(6):
        m.at(t, t + 1.3, lit(i))
        if i < 5:
            m.travel([(X[i] + BW + 1, ym), (X[i + 1] - 2, ym)], t + 0.9, t + 1.3)
        if i == 2:
            m.travel([(xs, rt + BH + 1), (xs, rb - 2)], t + 0.9, t + 1.5)
        t += 1.3
    m.end()

    ly = f.legend(rb + BH + 40, [('amb', 'the only copy the receiver sees'), ('blk', 'a step'),
                                 ('band', 'the thread it runs on'), ('out', 'the message'),
                                 ('back', 'the pool\'s message returned')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('runtime-message', build, paths=PATHS, symbols=SYMBOLS))
