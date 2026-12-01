#!/usr/bin/env python3
"""The arm mask: which added device sets the alarm system off, by which of its items, in which
armed mode; in any other phase none does.

    python3 diagrams/api-alarm-mask.py          # images/api-alarm-mask.png
Brief: api-alarm-mask.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/alarm/alarm.c', 'src/alarm/alarm.h', 'src/core/core_actor.c', 'src/api_write/api_write_alarm.c']
SYMBOLS = ['Alarm_OnItem', 'Alarm_Trigger', 'ALARM_PHASE_ARMED', 'ALARM_FLAG_ARMED_AWAY', 'ALARM_FLAG_ARMED_STAY',
           'ALARM_FLAG_ARMED_NIGHT', 'ALARM_FLAG_KEYPAD']

# (device, the item that counts, its arm mask)
ROWS = [
    ('door contact', 'state/open set true', 'AS'),
    ('motion sensor', 'state/presence set true', 'A'),
    ('switch', 'any state/buttonevent', 'N'),
    ('light', 'state/on turned true', 'A'),
    ('keypad', 'Emergency, Fire, Panic', 'none'),
]
MODES = [('A', 'armed_away'), ('S', 'armed_stay'), ('N', 'armed_night')]

RH, RG = 46, 8
DW = 300                # the device's block
MASKX = MX + DW + 20    # its mask
CX0, CW, CG = 440, 140, 10


def build():
    f = figure.Fig(W, 600, 'WHO SETS IT OFF, AND WHEN',
                   'an added device, by its item, only in an armed mode its arm mask holds')
    hy = f.top + 8
    f.text(MX, hy + 14, 'device, the item that counts', 'f-lab')
    f.text(MASKX, hy + 14, 'armmask', 'f-lab')
    cols = []
    for i, (letter, name) in enumerate(MODES):
        cx = CX0 + i * (CW + CG)
        cols.append(cx)
        f.text(cx + CW / 2.0, hy + 14, name, 'f-lab', 'middle')
    ox = CX0 + 3 * (CW + CG) + S2
    f.text(ox, hy + 6, 'any other', 'f-lab')
    f.text(ox, hy + 20, 'phase', 'f-lab')

    y0 = hy + 34
    cells = {}
    for r, (dev, item, mask) in enumerate(ROWS):
        y = y0 + r * (RH + RG)
        f.block(MX, y, DW, RH, dev, item)
        f.chip(MASKX, y + (RH - 24) / 2.0, mask)
        for c, (letter, _name) in enumerate(MODES):
            cx = cols[c]
            on = letter in mask
            if on:
                f.rect(cx, y, CW, RH, 'f-pass')
                f.text(cx + CW / 2.0, y + RH / 2.0 + 4.5, 'sets it off', 'f-id', 'middle')
            else:
                f.rect(cx, y, CW, RH, 'f-none')
            cells[(r, c)] = (cx, y, on)
        f.text(ox, y + RH / 2.0 + 4.5, 'never', 'f-sub')
    yb = y0 + len(ROWS) * (RH + RG)

    # the readout: the phase the system is in, and who would set it off
    ry = yb + 18
    f.group(MX, ry, W - 2 * MX, 'the system is', 'in a phase, and who sets it off then')
    m = motion.Motion(f, 'api-alarm-mask', period=14)
    m.still(motion.text(MX, ry + 32, 'armed_<mode>: the devices of its column; exit_delay, entry_delay, in_alarm '
                        'and disarmed: none', 'f-msg'))
    f.fits('armed_<mode>: the devices of its column; exit_delay, entry_delay, in_alarm and disarmed: none',
           'f-msg', W - 2 * MX, 'the readout')

    def lit(c):
        out = []
        cx = cols[c]
        out.append(motion.rect(cx - 3, y0 - 6, CW + 6, yb - y0 + 4, 'f-alt', rx=3))
        for r in range(len(ROWS)):
            x, y, on = cells[(r, c)]
            if on:
                out.append(motion.rect(x, y, CW, RH, 'f-now'))
                out.append(motion.text(x + CW / 2.0, y + RH / 2.0 + 4.5, 'sets it off', 'f-aid', 'middle'))
        return ''.join(out)

    says = ['armed_away: the door contact, the motion sensor and the light',
            'armed_stay: the door contact alone',
            'armed_night: the switch alone']
    for c in range(3):
        t0 = c * 3.5
        m.at(t0, t0 + 3.5, lit(c))
        m.at(t0, t0 + 3.5, m.text(MX, ry + 32, says[c], 'f-msg'), 0)
    m.at(10.5, 14, motion.rect(ox - 6, y0 - 6, 70, yb - y0 + 4, 'f-alt', rx=3))
    m.at(10.5, 14, m.text(MX, ry + 32, 'exit_delay, entry_delay, in_alarm, disarmed: nothing sets it off',
                          'f-msg'), 0)

    ly = f.legend(ry + 64, [('pass', 'in its mask'), ('none', 'not in its mask'),
                            ('now', 'sets it off in the mode it is in'), ('tag', 'its arm mask')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-alarm-mask', build, paths=PATHS, symbols=SYMBOLS))
