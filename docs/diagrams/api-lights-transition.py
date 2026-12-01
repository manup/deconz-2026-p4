#!/usr/bin/env python3
"""A transition: the success at once, the light's level ramping, GET showing what it reports.

    python3 diagrams/api-lights-transition.py          # images/api-lights-transition.png
Brief: api-lights-transition.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
X0 = MX + 170
X1 = W - MX - 10
T_END = 10.0
CH = 96                          # a chart's height
FROM, TO = 180, 254

PATHS = ['src/device/device_request.c', 'src/device/device.h', 'src/device/state_change.c']
SYMBOLS = ['deviceTransitionWait', 'DEVICE_TRANSITION_SETTLE_MS', 'STATE_CHANGE_STATE_MS', 'transitiontime']

CONFIRM = 0.2                    # the APS confirm, after which the value is waited for

# transitiontime, the light's reports as (s, bri): an example light's, at its own pace
CASES = [
    (20, [(1.2, 222), (2.4, 254)]),
    (80, [(2.4, 198), (4.6, 218), (6.8, 238), (8.4, 254)]),
]


def x(t):
    return X0 + t * (X1 - X0) / T_END


def build():
    f = figure.Fig(W, 620, 'A TRANSITION',
                   'the success gives the target at once; GET gives what the light reports as it moves')
    f.text(MX, f.top + 8, 'PUT /lights/5/state {"bri": 254, "transitiontime": ...}  answered at once: [{"success": {"/lights/5/state/bri": 254}}]', 'f-msg')
    y = f.top + 44
    m = motion.Motion(f, 'api-lights-transition', period=11)
    tops = []
    for tt, reports in CASES:
        move = tt / 10.0
        wait = max(5.0, move + 1.0)          # STATE_CHANGE_STATE_MS, or the move and a settle
        cy0, cy1 = y + 26, y + 26 + CH

        def yv(v):
            return cy1 - (v - 160) * CH / float(TO - 160)

        f.text(MX, y + 8, '"transitiontime": %d' % tt, 'f-lab')
        f.text(MX, y + 24, '%g s' % move, 'f-sub')
        f.text(X0 - S2, yv(TO) + 4, '%d' % TO, 'f-axl', 'end')
        f.text(X0 - S2, yv(FROM) + 4, '%d' % FROM, 'f-axl', 'end')
        f.line([(X0, cy1), (X1, cy1)], 'f-rule')
        f.line([(X0, yv(TO)), (X1, yv(TO))], 'f-life')

        # the light's own level: a ramp nobody reads
        f.line([(x(0), yv(FROM)), (x(CONFIRM), yv(FROM)), (x(CONFIRM + move), yv(TO)), (x(T_END), yv(TO))], 'f-back')
        # what GET shows: the last report
        pts, last = [(x(0), yv(FROM))], FROM
        for t, v in reports:
            pts += [(x(t), yv(last)), (x(t), yv(v))]
            last = v
        pts.append((x(T_END), yv(last)))
        f.line(pts, 'f-out')
        for t, v in reports:
            f.raw('<circle class="k-ink" cx="%g" cy="%g" r="3.5"/>' % (x(t), yv(v)))

        # the change: its value waited for from the confirm, finished at the report at 254
        done = reports[-1][0]
        f.hbracket(x(CONFIRM), x(CONFIRM + wait), cy1 + 12, None, below=True)
        words = 'waited for at most %g s' % wait + ('' if wait == 5.0 else ': the transition and 1 s')
        f.text(x(CONFIRM) + 4, cy1 + 32, words, 'f-sub')
        f.line([(x(done), yv(TO) - 14), (x(done), yv(TO) - 2)], 'f-out', 'ink')
        f.text(x(done) + 4, yv(TO) - 18, 'finished', 'f-msg')
        tops.append((y, cy0, cy1, reports))
        y = cy1 + 64

    # the time axis, once, under both
    ay = y - 16
    for t in range(int(T_END) + 1):
        f.line([(x(t), ay), (x(t), ay + 4)], 'f-tick')
        f.text(x(t), ay + 17, '%d s' % t, 'f-axl', 'middle')

    # motion: a playhead in real time, each chart's GET readout following its reports
    top, bot = tops[0][1] - 6, ay
    head = '<rect class="f-now" x="-1.5" y="0" width="3" height="%g" rx="1"/>' % (bot - top)
    m.travel([(x(0), top), (x(T_END), top)], 0, T_END, head)
    for (y0, cy0, cy1, reports) in tops:
        rx = X1 - 120
        values = [(0.0, FROM)] + reports
        for i, (t, v) in enumerate(values):
            t1 = values[i + 1][0] if i + 1 < len(values) else T_END
            m.at(t, t1, motion.rect(rx - 6, cy1 - 30, 126, 22, 'f-now', rx=2) +
                 m.text(rx, cy1 - 14, 'GET "bri": %d' % v, 'f-aid'), 0)

    ly = f.legend(ay + 44, [('back', 'the light\'s own level'), ('out', 'GET\'s state.bri, a dot at each report'),
                            ('br', 'how long the report at 254 is waited for')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-lights-transition', build, paths=PATHS, symbols=SYMBOLS))
