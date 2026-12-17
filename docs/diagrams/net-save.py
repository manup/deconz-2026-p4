#!/usr/bin/env python3
"""When the running network is written to zll.db: what changed decides how soon.

    python3 diagrams/net-save.py          # images/net-save.png
Brief: net-save.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
X0, X1 = 236, 1040                  # the time axis
T0, T1, T2, T3 = 256, 440, 676, 986  # the writes

PATHS = ['src/zigbee/zigbee_db_sync.c', 'src/zigbee/zigbee_save.c', 'src/zigbee/zigbee_save.h', 'src/zigbee/zigbee_actor.c']
SYMBOLS = ['ZigbeeDbSync_Tick', 'ZigbeeDbSync_SaveSoon', 'ZigbeeSave_IsDue', 'ZIGBEE_SAVE_CAPTURE_MS',
           'ZIGBEE_SAVE_COUNTER_MARGIN', 'ZIGBEE_SAVE_IDLE_MS', 'ZB_STATE_COUNTER_BANK']


def lane(f, y, name, sub):
    f.text(MX, y + 4, name, 'f-lab')
    f.text(MX, y + 19, sub, 'f-sub')
    f.line([(X0, y), (X1, y)], 'f-rule')


def build():
    f = figure.Fig(W, 600, 'WHEN THE NETWORK IS WRITTEN',
                   'captured every second, written by what changed: at once, before a counter runs too far, '
                   'or after ten quiet minutes (not to scale)')
    y = f.top + 20
    yC, yI, yK, yR, yW = y, y + 64, y + 150, y + 222, y + 300

    # captured: one tick a second
    lane(f, yC, 'captured', 'every second')
    x = X0 + 6
    while x < X1:
        f.line([(x, yC - 6), (x, yC + 6)], 'f-out')
        x += 14

    # what the network is: a device joins
    lane(f, yI, 'what it is', 'keys, link keys, children')
    f.raw('<circle class="k-ink" cx="%g" cy="%g" r="5"/>' % (T1, yI))
    f.text(T1 - S2 - 4, yI - 8, 'a device joins', 'f-msg', 'end')

    # the outgoing counters since the last write, against the margin
    top = yK - 60
    lane(f, yK, 'counters', 'run since written')
    f.line([(X0, top), (X1, top)], 'f-back')
    f.fits('a quarter of the counter bank', 'f-sub', T2 - T1 - 24, 'the margin')
    f.text(T1 + 12, top - 6, 'a quarter of the counter bank', 'f-sub')
    ramp = [(T0, yK), (T1, yK - 30), (T1, yK), (T2, top), (T2, yK), (T3, yK - 18), (T3, yK), (X1, yK - 3)]
    f.line(ramp, 'f-out')

    # the rest: windows and sequence numbers, changing all the time
    lane(f, yR, 'the rest', 'windows, sequence numbers')
    for i in range(int((X1 - X0 - 20) / 22) + 1):
        f.raw('<circle class="k-ink" cx="%g" cy="%g" r="2"/>' % (X0 + 14 + i * 22, yR - 8))
    f.hbracket(T2, T3, yR + 12, 'ten minutes since the last write', below=True)

    # written
    lane(f, yW, 'written', 'a job to the store')
    whys = [(T0, 'up: at once'), (T1, 'the next capture'), (T2, 'counter at the margin'),
            (T3, 'quiet, but changed')]
    for x, why in whys:
        f.rect(x - 6, yW - 9, 12, 18, 'f-now', rx=1)
        f.line([(x, yC + 8), (x, yW - 10)], 'f-life')
        f.fits(why, 'f-sub', 150, 'the write %r' % why)
        f.text(x, yW + 26, why, 'f-sub', 'middle' if x < X1 - 80 else 'end')

    ly = f.legend(yW + 64, [('now', 'a write'), ('out', 'a counter\'s run since the last write'),
                            ('back', 'the margin: written before it')])

    # played: the time runs left to right; each write lit as it comes
    m = motion.Motion(f, 'net-save', period=14)
    span = 12.0
    def at(x):
        return 0.6 + span * (x - X0) / float(X1 - X0)
    cur = '<path d="M0 %g V%g" style="fill: none; stroke: var(--amber); stroke-width: 2"/>' % (yC - 14, yW + 12)
    m.travel([(X0, 0), (X1, 0)], at(X0), at(X1), cur)
    for x, _why in whys:
        m.at(at(x), at(x) + 1.4, motion.rect(x - 11, yW - 14, 22, 28, 'f-now', rx=2))
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-save', build, paths=PATHS, symbols=SYMBOLS))
