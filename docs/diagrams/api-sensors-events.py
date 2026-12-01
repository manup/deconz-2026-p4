#!/usr/bin/env python3
"""Which of a sensor's reports become events: a state item each time it is set, a config or attr
item only when it changed.

    python3 diagrams/api-sensors-events.py          # images/api-sensors-events.png
Brief: api-sensors-events.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_sensors.c']
SYMBOLS = ['restItemSet', 'restMarkChange', 'RestSensors_Event', 'MODEL_EVENT_ITEM_SET', 'MODEL_EVENT_ITEM_CHANGED',
           'buttonevent', 'lastupdated']

# (sensor, item and value, what it was, event or None)
ROWS = [
    ('switch 5', 'state/buttonevent 1002', 'a press', 'state: the whole state'),
    ('switch 5', 'state/buttonevent 1002', 'the same press again', 'state: again'),
    ('temperature 4', 'state/temperature 2350', 'as it was', 'state: the whole state'),
    ('temperature 4', 'config/battery 100', 'as it was', None),
    ('temperature 4', 'config/battery 90', 'changed', 'config: the whole config'),
]
RH, RG = 46, 8
AX, AW = MX, 330        # the report
BX, BW = 420, 230       # was it a change
CX = 740                # the event
CW = W - MX - CX


def build():
    f = figure.Fig(W, 600, 'WHAT BECOMES AN EVENT',
                   'a sensor\'s state each time the device reports it; its config and attr only when they change')
    hy = f.top + 8
    f.text(AX, hy + 10, 'the device reports', 'f-lab')
    f.text(BX, hy + 10, 'against what it was', 'f-lab')
    f.text(CX, hy + 10, 'on the event stream', 'f-lab')
    y0 = hy + 26
    rows = []
    for i, (sensor, item, was, ev) in enumerate(ROWS):
        y = y0 + i * (RH + RG)
        f.block(AX, y, AW, RH, item, sensor)
        f.text(BX + S2, y + RH / 2.0 + 4.5, was, 'f-sub')
        if ev:
            f.rect(CX, y, CW, RH, 'f-pass')
            f.text(CX + 12, y + RH / 2.0 + 4.5, 'changed, ' + ev, 'f-id')
            f.fits('changed, ' + ev, 'f-id', CW - 24, 'the event cell')
            f.arrow([(AX + AW + 2, y + RH / 2.0 - 10), (BX - 6, y + RH / 2.0 - 10), (CX - 2, y + RH / 2.0 - 10)])
        else:
            f.rect(CX, y, CW, RH, 'f-none')
            f.text(CX + 12, y + RH / 2.0 + 4.5, 'no event', 'f-sub')
            f.line([(AX + AW + 2, y + RH / 2.0 - 10), (BX + BW - 30, y + RH / 2.0 - 10)], 'f-out')
            f.raw('<path class="f-out" d="M%g %g l8 8 M%g %g l-8 8"/>' % (BX + BW - 34, y + RH / 2.0 - 14,
                                                                     BX + BW - 26, y + RH / 2.0 - 14))
        rows.append(y)
    yb = y0 + len(ROWS) * (RH + RG)
    f.text(MX, yb + 14, 'what one frame sets comes as one event of each group; a light\'s state too, but only '
           'when it changed', 'f-sub')
    f.fits('what one frame sets comes as one event of each group; a light\'s state too, but only when it changed',
           'f-sub', W - 2 * MX, 'the note')

    m = motion.Motion(f, 'api-sensors-events', period=12)

    def report(i, y):
        return (motion.rect(AX, y, AW, RH, 'f-now') + motion.text(AX + 12, y + RH / 2.0 - 3, ROWS[i][1], 'f-aid') +
                motion.text(AX + 12, y + RH / 2.0 + 13, ROWS[i][0], 'f-asub'))

    def event(i, y):
        return (motion.rect(CX, y, CW, RH, 'f-now') +
                motion.text(CX + 12, y + RH / 2.0 + 4.5, 'changed, ' + ROWS[i][3], 'f-aid'))

    m.still(report(1, rows[1]) + event(1, rows[1]))
    for i, y in enumerate(rows):
        t = 0.5 + i * 2.2
        ev = ROWS[i][3]
        m.at(t, t + 2.0, report(i, y))
        end = CX - 2 if ev else BX + BW - 30
        m.travel([(AX + AW + 2, y + RH / 2.0 - 10), (end, y + RH / 2.0 - 10)], t + 0.2, t + 0.9)
        if ev:
            m.at(t + 0.9, t + 2.0, event(i, y))

    ly = f.legend(yb + 44, [('pass', 'an event'), ('none', 'none'), ('now', 'the report now')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-sensors-events', build, paths=PATHS, symbols=SYMBOLS))
