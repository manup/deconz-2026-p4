#!/usr/bin/env python3
"""One message through the core actor: the clock read once, the message handed in, the fixed close.

    python3 diagrams/core-turn.py          # images/core-turn.png
Brief: core-turn.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4, D  # noqa: E402

W = 1072
BH = 52
G = 24

PATHS = ['src/core/core_actor.c', 'src/core/core.c', 'src/device/device.h', 'src/runtime/timer.h', 'src/store/store.h',
         'src/zigbee/zigbee_msg.h']
SYMBOLS = ['Core_SetClock', 'Core_Turn', 'Device_Turn', 'Group_Turn', 'Schedules_Turn', 'Rules_Turn', 'Alarm_Turn', 'Device_NextDeadline', 'Timer_Start', 'Store_Submit', 'Pl_MonotonicMs',
           'Model_SetWallClock', 'Device_OnIndication', 'Device_Restore', 'ZIGBEE_M_APS_DATA_REQUEST',
           'LIFECYCLE_M_START', 'LIFECYCLE_M_STOP']


def build():
    f = figure.Fig(W, 760, 'ONE MESSAGE',
                   'the clock read once, the message handed in, then the same three closing steps')

    xa, wa = MX, 110                       # the message
    xb, wb = xa + wa + G, 130              # the clock
    xc, wc = xb + wb + G, 186              # one step per sender
    xd = xc + wc + G + 12                  # the closing steps, in their band
    wd = (W - MX - 12 - xd - 2 * 20) / 3.0

    # ---- the lane of start and stop, which skips the rest
    y0 = f.top + 8
    f.block(xc, y0, W - MX - xc, BH, 'start, stop',
            'load the kept devices, or keep every item due; the closing steps are skipped', 'blk')

    # ---- the main lane: three senders' steps stacked, the clock to their left
    yc = y0 + BH + 36
    ys = [yc, yc + BH + S3, yc + 2 * (BH + S3)]
    ym = ys[1] + BH / 2.0
    f.block(xa, ym - 40, wa, 80, 'a message', 'any sender', 'tag')
    f.block(xb, ym - BH / 2.0, wb, BH, 'both clocks', 'read once, set', 'blk')
    f.arrow([(xa + wa + 2, ym), (xb - 2, ym)])


    steps = [('from network 0', 'Core_On*: the device layer'), ('from the store', 'load restored, save done'),
             ('from the timer', 'expired: no longer armed')]
    xj = xc - 14                           # where the clock's arrow fans out
    f.line([(xb + wb + 2, ym), (xj, ym)], 'f-out')
    f.line([(xj, ys[0] + BH / 2.0), (xj, ys[2] + BH / 2.0)], 'f-out')
    # the supervisor's commands go up to their own lane
    f.arrow([(xj, ys[0] + BH / 2.0), (xj, y0 + BH / 2.0), (xc - 2, y0 + BH / 2.0)])
    f.text(xj - S2, (y0 + BH + ys[0]) / 2.0 + 4, "the supervisor's", 'f-sub', 'end')
    for (name, sub), y in zip(steps, ys):
        f.block(xc, y, wc, BH, name, sub)
        f.arrow([(xj, y + BH / 2.0), (xc - 2, y + BH / 2.0)])

    # ---- the closing steps, after every message
    bx0 = xd - 12
    yd = ym - BH / 2.0
    by0 = yd - 36
    by1 = yd + BH + 16
    f.band(bx0, by0, W - MX - bx0, by1 - by0, 'AFTER EVERY MESSAGE')
    yd = ym - BH / 2.0
    close = [('turn them all', 'each deadline due'), ('arm the timer', 'the earliest deadline'),
             ('next save', 'one device due, if any')]
    xs_ = [xd + i * (wd + 20) for i in range(3)]
    for (name, sub), x in zip(close, xs_):
        f.block(x, yd, wd, BH, name, sub, 'amb')
    for i in range(2):
        f.arrow([(xs_[i] + wd + 2, ym), (xs_[i + 1] - 2, ym)])
    # each sender's step into the close
    xk = bx0 - 12
    for y in ys:
        f.line([(xc + wc + 2, y + BH / 2.0), (xk, y + BH / 2.0)], 'f-out')
    f.line([(xk, ys[0] + BH / 2.0), (xk, ys[2] + BH / 2.0)], 'f-out')
    f.arrow([(xk, ym), (xd - 2, ym)])

    # ---- what the closing steps message, below
    yo = by1 + 48
    outs = [('network 0', "the layers' requests"), ('timer', 'armed for that time'),
            ('store', 'its rows, lent until done')]
    for (name, sub), x in zip(outs, xs_):
        f.block(x, yo, wd, BH, name, sub, 'tag')
        f.arrow([(x + wd / 2.0, yd + BH + 2), (x + wd / 2.0, yo - 2)], back=True)

    # on the site: a frame from network 0 taken through, then the closing steps in turn
    m = motion.Motion(f, 'core-turn', period=10)

    def lit(x, y, w, name, sub):
        return (motion.rect(x, y, w, BH, 'f-now') + motion.text(x + S3, y + BH / 2.0 - 3, name, 'f-aid') +
                motion.text(x + S3, y + BH / 2.0 + 13, sub, 'f-asub'))

    m.travel([(xa + wa + 2, ym), (xb - 2, ym)], 0.4, 0.9)
    m.at(0.9, 2.0, lit(xb, ym - BH / 2.0, wb, 'both clocks', 'read once, set'))
    m.travel([(xb + wb + 2, ym), (xj, ym), (xj, ys[0] + BH / 2.0), (xc - 2, ys[0] + BH / 2.0)], 1.8, 2.4)
    m.at(2.4, 3.6, lit(xc, ys[0], wc, steps[0][0], steps[0][1]))
    m.travel([(xc + wc + 2, ys[0] + BH / 2.0), (xk, ys[0] + BH / 2.0), (xk, ym), (xd - 2, ym)], 3.4, 4.0)
    t = 4.0
    for i, ((name, sub), x) in enumerate(zip(close, xs_)):
        m.at(t, t + 1.4, motion.rect(x - 4, yd - 4, wd + 8, BH + 8, 'f-alt'))
        m.travel([(x + wd / 2.0, yd + BH + 2), (x + wd / 2.0, yo - 2)], t + 0.6, t + 1.2)
        if i < 2:
            m.travel([(x + wd + 2, ym), (xs_[i + 1] - 2, ym)], t + 1.1, t + 1.4)
        t += 1.4
    m.end()

    ly = f.legend(yo + BH + 40, [('amb', 'the closing steps'), ('blk', 'a step'),
                                 ('tag', 'another actor'), ('out', 'the order of steps'),
                                 ('back', 'a message out')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('core-turn', build, paths=PATHS, symbols=SYMBOLS))
