#!/usr/bin/env python3
"""The device tick: one device a second, round robin, its items due read in a visit.

    python3 diagrams/device-read-tick.py          # images/device-read-tick.png
Brief: device-read-tick.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/device/device_read.c', 'src/device/device.h']
SYMBOLS = ['DeviceRead_Tick', 'DeviceRead_Heard', 'DEVICE_READ_BOOT_MS', 'DEVICE_READ_TICK_MS',
           'DEVICE_READ_VISIT_MS', 'APSDE_REQUESTS_OUT_MAX']

T = 17.0
TX0, TX1 = 210, W - MX - 6
LANES = [('light 1', 'receiver on'), ('plug 2', 'receiver on'), ('sensor 3', 'asleep'),
         ('light 4', 'not reachable')]
# each tick from the first visit on: (second, lane or None, what came of it)
TICKS = [(8, 0, 'visit'), (9, None, 'waits'), (10, None, 'waits'), (11, 1, 'visit'), (12, 2, 'asleep'),
         (13, 3, 'unreachable'), (14, 0, 'nothing due'), (15, 1, 'nothing due'), (16, 2, 'asleep')]
VISITS = [(0, 8.0, 10.5, '2 reads'), (1, 11.0, 11.8, '1'), (2, 13.4, 15.0, 'awake')]


def X(t):
    return TX0 + (TX1 - TX0) * t / T


def build():
    f = figure.Fig(W, 600, 'THE DEVICE TICK',
                   'each second the next device in turn; a visit holds the tick until it is done, a sleeper is '
                   'read when it is heard')
    ay = f.top + 20
    # the axis
    f.line([(TX0, ay), (TX1, ay)], 'f-rule')
    for s in range(int(T) + 1):
        f.line([(X(s), ay - 4), (X(s), ay + 4)], 'f-rule')
        if s % 2 == 0 or s >= 8:
            f.text(X(s), ay - 10, str(s), 'f-axl', 'middle')
    f.text(MX, ay + 4, 'seconds since up', 'f-sub')

    # the boot wait and the ticks
    ty = ay + 22
    f.text(MX, ty + 17, 'the tick', 'f-lab')
    f.block(X(0), ty, X(8) - X(0) - 4, 28, 'first visit 8 s after up', kind='gap', center=True)
    for s, lane, what in TICKS:
        f.raw('<circle class="k-ink" cx="%g" cy="%g" r="4"/>' % (X(s), ty + 14))

    lh, lg = 40, 10
    ly0 = ty + 28 + 22
    lane_y = []
    for i, (name, sub) in enumerate(LANES):
        y = ly0 + i * (lh + lg)
        lane_y.append(y)
        f.rect(TX0, y, TX1 - TX0, lh, 'f-band', rx=2)
        f.text(MX, y + lh / 2.0 - 3, name, 'f-id')
        f.text(MX, y + lh / 2.0 + 13, sub, 'f-sub')
    bottom = ly0 + 4 * (lh + lg) - lg
    for s, lane, what in TICKS:
        if lane is None:
            continue
        y = lane_y[lane] + (5 if what == 'visit' else 9)
        f.raw('<path class="f-life" d="M%g %g V%g"/>' % (X(s), ty + 20, y))
        if what == 'visit':
            continue
        f.raw('<circle class="f-blk" cx="%g" cy="%g" r="4"/>' % (X(s), y + 4))
        f.text(X(s), y + 25, what, 'f-sub', 'middle')
    for lane, t0, t1, what in VISITS:
        y = lane_y[lane]
        f.block(X(t0), y + 5, X(t1) - X(t0), lh - 10, what, kind='blk', center=True)
    f.text((X(9) + X(10)) / 2.0, ly0 - 6, 'visit runs', 'f-sub', 'middle')

    ry = ly0 + 4 * (lh + lg) + 30
    f.group(MX, ry, W - 2 * MX, 'the tick', 'DeviceRead_Tick, once a second')
    jx, jy = MX, ry + 34
    m = motion.Motion(f, 'device-read-tick', period=T + 0.6)
    still1 = 'no visit while 4 requests await their confirm; a visit not done in 10 s is passed by'
    still2 = 'a device with nothing due, asleep or not reachable spends its tick and the next waits'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))

    head = '<path d="M0 0 V%g" style="fill: none; stroke: var(--amber); stroke-width: 2"/>' % \
        (ly0 + 4 * (lh + lg) - lg - ay)
    m.travel([(X(0), ay), (X(T), ay)], 0.0, T, head)

    def say(t0, t1, mono, words):
        m.at(t0, t1, m.text(jx, jy, mono, 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    say(0, 8, 'the network is up', 'the tick starts 8 s later, DEVICE_READ_BOOT_MS')
    words = {'visit': 'its items due read, one after another',
             'waits': 'the visit is not done: the tick waits',
             'asleep': 'its receiver sleeps: passed over, the tick spent',
             'unreachable': 'not reachable: passed over',
             'nothing due': 'every item read or heard within its interval: no visit'}
    for k, (s, lane, what) in enumerate(TICKS):
        t1 = TICKS[k + 1][0] if k + 1 < len(TICKS) else T + 0.6
        who = LANES[lane][0] if lane is not None else 'light 1'
        m.at(s, s + 0.5, '<circle class="f-now" cx="%g" cy="%g" r="6"/>' % (X(s), ty + 14))
        if s == 13:
            t1 = 13.4
        say(s, t1, 'tick %d s · %s · %s' % (s, who, what), words[what])
    say(13.4, 14, 'sensor 3 heard · awake', 'DeviceRead_Heard: a sleeper\'s visit as it wakes, beside the tick')

    m.end()
    f.h = jy + 20 + S4 + 8
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-read-tick', build, paths=PATHS, symbols=SYMBOLS))
