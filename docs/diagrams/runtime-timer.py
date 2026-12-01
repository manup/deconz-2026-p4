#!/usr/bin/env python3
"""The timer thread's round: messages in, every timer run out sent, earliest first, a sleep.

    python3 diagrams/runtime-timer.py          # images/runtime-timer.png
Brief: runtime-timer.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/runtime/timer.c', 'src/runtime/timer.h', 'src/runtime/timer_table.h']
SYMBOLS = ['AM_Tick', 'TimerTable_TakeExpired', 'U_thread_msleep', 'TIMER_TICK_MS', 'TIMER_MAX',
           'TIMER_M_START', 'TIMER_M_START_RSP', 'TIMER_M_STOP', 'TIMER_M_EXPIRED']

BW, BH = 250, 54
ROWS = [('supervisor', '6', [14980, 14970, 14960, 14950, 14940]),
        ('model', '812', [30, 20, 10, 0, None]),
        ('stats', '65536', [990, 980, 970, 960, 950])]


def build():
    f = figure.Fig(W, 560, 'THE TIMER THREAD',
                   'each round takes its messages, sends every timer run out, earliest first, '
                   'then sleeps one tick')
    bx, by = MX, f.top + 30
    f.band(bx, by - 26, BW + 36 + S3, 3 * BH + 2 * 28 + 26 + S3, 'TIMER THREAD ' + figure.D + ' ONE ROUND')
    steps = [('AM_Tick', 'starts arm, stops disarm'), ('TimerTable_TakeExpired', 'each run out, earliest first'),
             ('U_thread_msleep', 'TIMER_TICK_MS: 10 ms')]
    sx = bx + 36
    ys = [by + 8 + i * (BH + 28) for i in range(3)]
    for (name, sub), y in zip(steps, ys):
        f.block(sx, y, BW, BH, name, sub)
    for i in range(2):
        f.arrow([(sx + BW / 2.0, ys[i] + BH + 1), (sx + BW / 2.0, ys[i + 1] - 2)])
    lx = bx + 18
    loop = [(sx - 1, ys[2] + BH / 2.0), (lx, ys[2] + BH / 2.0), (lx, ys[0] + BH / 2.0), (sx - 2, ys[0] + BH / 2.0)]
    f.line(loop, 'f-out', 'ink')

    # the table: one row per armed timer, its first beside the take
    tx = sx + BW + 64
    tw = 330
    rh = 40
    ry0 = ys[1]
    f.group(tx, ry0 - 34, tw, 'the table', 'TIMER_MAX rows, by owner and id')
    for x, name in [(tx, 'owner'), (tx + 120, 'id'), (tx + 200, 'runs out in')]:
        f.text(x, ry0 - 8, name, 'f-axl')
    for k, (owner, tid, left) in enumerate(ROWS):
        y = ry0 + k * (rh + 6)
        f.rect(tx, y, tw, rh, 'f-blk')
        f.text(tx + S3, y + rh / 2.0 + 4.5, owner, 'f-id')
        f.text(tx + 120, y + rh / 2.0 + 4.5, tid, 'f-msg')
    f.arrow([(sx + BW + 1, ys[1] + BH / 2.0), (tx - 2, ys[1] + BH / 2.0)])

    # the actors: a start or a stop comes in; an expiry goes to the owner's queue
    ox = tx + tw + 56
    ow = W - MX - ox
    f.block(ox, ys[0] + (BH - rh) / 2.0, ow, rh, 'any actor', 'arms a timer, or stops it', 'tag')
    ay = ys[0] + BH / 2.0
    f.arrow([(ox - 1, ay), (sx + BW + 2, ay)])
    f.fits('TIMER_M_START, TIMER_M_STOP', 'f-msg', ox - sx - BW - 2 * S3, 'the arrow in')
    f.text(ox - S3, ay - 22, 'TIMER_M_START, TIMER_M_STOP', 'f-msg', 'end')
    f.text(ox - S3, ay - 7, 'a start is refused when every row is taken', 'f-sub', 'end')
    oy = ry0 + rh + 6
    f.block(ox, oy, ow, rh, "the owner's queue", 'TIMER_M_EXPIRED, its id', 'tag')
    f.arrow([(tx + tw + 1, oy + rh / 2.0), (ox - 2, oy + rh / 2.0)], back=True)

    # the countdown: the still gives the first round, motion a round at a time
    m = motion.Motion(f, 'runtime-timer', period=9)
    rnd = 1.6

    def cell(k, v, lit=False):
        y = ry0 + k * (rh + 6)
        out = ''
        if lit:
            out += motion.rect(tx, y, tw, rh, 'f-now') + motion.text(tx + S3, y + rh / 2.0 + 4.5, ROWS[k][0], 'f-aid')
            out += motion.text(tx + 120, y + rh / 2.0 + 4.5, ROWS[k][1], 'f-msg')
        out += motion.text(tx + 200, y + rh / 2.0 + 4.5, '%d ms' % v, 'f-msg')
        if lit:
            out = out.replace('class="f-msg"', 'class="f-msg" style="fill: var(--on-amber)"')
        return out

    for k, (owner, tid, left) in enumerate(ROWS):
        m.still(cell(k, left[3], lit=left[3] == 0))
    for r in range(5):
        t0, t1 = 0.4 + r * rnd, 0.4 + (r + 1) * rnd
        if r == 4:
            t1 = 9
        for k, (owner, tid, left) in enumerate(ROWS):
            v = left[r]
            if v is None:
                continue
            m.at(t0, t1 if v != 0 else t0 + rnd, cell(k, v, lit=(v == 0)), 0)
        # the token through the round's three steps
        for i in range(3):
            pts = [(sx + 14, ys[i] + 14), (sx + BW - 14, ys[i] + 14)]
            m.at(t0 + i * rnd / 3.0, t0 + (i + 1) * rnd / 3.0, motion.rect(sx, ys[i], BW, BH, 'f-now') +
                 motion.text(sx + S3, ys[i] + BH / 2.0 - 3, steps[i][0], 'f-aid') +
                 motion.text(sx + S3, ys[i] + BH / 2.0 + 13, steps[i][1], 'f-asub'))
    # the expiry: model's row, at the take of the fourth round
    te = 0.4 + 3 * rnd + rnd / 3.0
    m.travel([(tx + tw + 1, oy + rh / 2.0), (ox - 2, oy + rh / 2.0)], te, te + 0.4)

    ly = f.legend(ys[2] + BH + 44, [('blk', 'a step of the round, a row'), ('now', 'a timer run out'),
                                    ('back', 'its expiry')])
    f.text(MX, ly + 22, 'not to scale: a round is one tick, 10 ms; a timer is sent on the first round after it runs out',
           'f-sub')
    m.end()
    f.h = ly + 22 + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('runtime-timer', build, paths=PATHS, symbols=SYMBOLS))
