#!/usr/bin/env python3
"""The core actor's one timer: the earliest of six behaviours' deadlines, armed after every message.

    python3 diagrams/core-deadlines.py          # images/core-deadlines.png
Brief: core-deadlines.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/core/core_actor.c', 'src/core/core.c', 'src/base/dc_deadline.c', 'src/core/core_daylight.h', 'src/runtime/timer.h']
SYMBOLS = ['DcDeadline_KeepEarlier', 'DcDeadline_MonotonicOfWallSecond', 'Device_NextDeadline', 'Group_NextDeadline', 'Schedules_NextDeadline', 'Rules_NextDeadline',
           'Alarm_NextDeadline', 'CORE_DAYLIGHT_TURN_INTERVAL_MS', 'Timer_Start', 'Timer_Stop']

BH = 46
# (behaviour, what its deadline is, in ms from now: an example)
SOURCES = [('device layer', "a request's retry, a read, an interview step", 120),
           ('group', 'its next Add or Remove Group, 250 ms apart', 250),
           ('schedule', 'the next one due, a day ahead at most', 3600000),
           ('rule', 'one pending now, or the next second', 1000),
           ('alarm', 'its next second, while it counts down', None),
           ('Daylight sensor', 'its next reckoning, every 10 s', 6400)]


def ms(v):
    if v is None:
        return 'none'
    if v >= 60000:
        return '%d min' % (v // 60000)
    if v >= 1000:
        return '%.1f s' % (v / 1000.0)
    return '%d ms' % v


def build():
    f = figure.Fig(W, 600, 'ONE TIMER FOR SIX BEHAVIOURS',
                   'after every message the core actor arms its one timer for the earliest deadline of all')
    top = f.top + 24
    n = len(SOURCES)
    ys = [top + i * (BH + 10) for i in range(n)]
    sx, sw = MX, 420
    vx = sx + sw + 16
    f.group(sx, top - 12, sw + 110, 'each behaviour\'s next deadline', 'an example, in time from now')
    for (name, sub, v), y in zip(SOURCES, ys):
        f.block(sx, y, sw, BH, name, sub, 'gap' if v is None else 'blk')
        f.text(vx, y + BH / 2.0 + 4, ms(v), 'f-msg')
    # the earliest wins
    ex = vx + 100
    jx = ex + 26
    for (name, sub, v), y in zip(SOURCES, ys):
        if v is not None:
            f.line([(ex, y + BH / 2.0), (jx, y + BH / 2.0)], 'f-out')
    f.line([(jx, ys[0] + BH / 2.0), (jx, ys[-1] + BH / 2.0)], 'f-out')
    ym = (ys[0] + ys[-1] + BH) / 2.0
    mx, mw = jx + 40, 150
    f.block(mx, ym - 30, mw, 60, 'the earliest', '120 ms, device layer', 'amb')
    f.arrow([(jx, ym), (mx - 2, ym)])
    tx = mx + mw + 50
    tw = W - MX - tx
    f.block(tx, ym - 30, tw, 60, 'timer', 'Timer_Start, a new id', 'tag')
    arm = [(mx + mw + 1, ym), (tx - 2, ym)]
    f.arrow(arm)
    f.text(tx, ym + 50, 'the same time already armed:', 'f-sub')
    f.text(tx, ym + 64, 'nothing sent', 'f-sub')
    f.text(tx, ym + 82, 'no deadline at all:', 'f-sub')
    f.text(tx, ym + 96, 'Timer_Stop', 'f-sub')

    # on the site: the comparison in the code's order, the earliest so far marked
    m = motion.Motion(f, 'core-deadlines', period=10)
    m.still(motion.rect(vx - 6, ys[0] + 8, 92, BH - 16, 'f-now', rx=3) +
            motion.text(vx, ys[0] + BH / 2.0 + 4, ms(SOURCES[0][2]), 'f-msg').replace(
                'class="f-msg"', 'class="f-msg" style="fill: var(--on-amber)"'))
    best = None
    t = 0.5
    for i, ((name, sub, v), y) in enumerate(zip(SOURCES, ys)):
        m.at(t, t + 0.9, motion.rect(sx - 4, y - 3, sw + 110, BH + 6, 'f-alt'))
        if v is not None and (best is None or v < SOURCES[best][2]):
            best = i
        by = ys[best]
        m.at(t + 0.3, t + 0.9 if i < n - 1 else 7.5,
             motion.rect(vx - 6, by + 8, 92, BH - 16, 'f-now', rx=3) +
             motion.text(vx, by + BH / 2.0 + 4, ms(SOURCES[best][2]), 'f-msg').replace(
                 'class="f-msg"', 'class="f-msg" style="fill: var(--on-amber)"'))
        t += 0.9
    m.travel([(ex, ys[best] + BH / 2.0), (jx, ys[best] + BH / 2.0), (jx, ym), (mx - 2, ym)], t, t + 0.6)
    m.travel(arm, t + 0.8, t + 1.3)
    m.at(t + 1.3, 9.5, motion.rect(tx, ym - 30, tw, 60, 'f-now') +
         motion.text(tx + S3, ym - 3, 'timer', 'f-aid') +
         motion.text(tx + S3, ym + 13, 'armed: 120 ms', 'f-asub'))

    ly = f.legend(ys[-1] + BH + 40, [('amb', 'the deadline the timer is armed for'), ('blk', 'a behaviour'),
                                    ('gap', 'none now: the alarm counts nothing down')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('core-deadlines', build, paths=PATHS, symbols=SYMBOLS))
