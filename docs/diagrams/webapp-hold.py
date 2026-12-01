#!/usr/bin/env python3
"""A slider let go: it holds the value asked for while the device moves towards it, a faint mark
showing where the device is, and lets go once the device reports it, or after 10 s.

    python3 diagrams/webapp-hold.py          # images/webapp-hold.png
Brief: webapp-hold.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
PW, PG = 488, 48           # a panel's width, the gap
TX = 28                    # the chart's left inside a panel
TW = PW - TX - 8           # the chart's width: 12 s
CH = 150                   # the chart's height: 0 to 100 %
T = 12.0

PATHS = ['webapp/js/controls.js', 'webapp/js/views/device-controls.js', 'webapp/js/main.js',
         'src/webapp/stats_actor.h']
SYMBOLS = ['STATS_ACTOR_PUSH_MS']

# (title, the reported value from each second on, the hold's end)
PANELS = [('THE LIGHT MOVES', [20, 20, 20, 45, 70, 80, 80, 80, 80, 80, 80, 80], 5),
          ('NO REPORT COMES', [20] * 12, 11)]
ASKED, AT = 80, 1


def shown(values, end, t):
    s = int(t)
    if AT <= t < end:
        return ASKED
    return values[min(s, len(values) - 1)]


def slider(x, y, w, value, mark):
    """The control as the page draws it: its fill to the value shown, a faint mark at the device."""
    out = motion.rect(x, y, w, 8, 'f-none', rx=4)
    out += motion.rect(x, y, w * value / 100.0, 8, 'k-ink', rx=4)
    out += '<circle class="f-hd" cx="%g" cy="%g" r="8"/>' % (x + w * value / 100.0, y + 4)
    if mark is not None and abs(mark - value) > 1:
        out += motion.rect(x + w * mark / 100.0 - 1.5, y - 5, 3, 18, 'f-gap', rx=1)
    out += motion.text(x + w + 14, y + 8, '%d %%' % value, 'f-num')
    return out


def build():
    f = figure.Fig(W, 560, 'A SLIDER LET GO',
                   'it holds what was asked until the device reports it, or 10 s; a faint mark shows the device '
                   'on its way')
    y0 = f.top + 12
    m = motion.Motion(f, 'webapp-hold', period=13.5)
    for p, (title, values, end) in enumerate(PANELS):
        x0 = MX + p * (PW + PG)
        f.text(x0, y0 + 10, title, 'f-cap')
        ys = y0 + 40                                 # the slider
        cy = ys + 52                                 # the chart's top
        cb = cy + CH

        def X(t):
            return x0 + TX + TW * t / T

        def Y(v):
            return cb - CH * v / 100.0

        # the chart: the axes, the snapshots, what is shown and what the device reported
        f.line([(X(0), cb), (X(T), cb)], 'f-rule')
        f.line([(X(0), cy), (X(0), cb)], 'f-rule')
        for v in (0, 50, 100):
            f.text(X(0) - 6, Y(v) + 4, '%d' % v, 'f-axl', 'end')
        for s in range(0, 13, 2):
            f.line([(X(s), cb), (X(s), cb + 4)], 'f-tickm')
            f.text(X(s), cb + 17, '%d s' % s, 'f-axl', 'middle')
        for s in range(1, 12):
            f.raw('<circle class="k-line" cx="%g" cy="%g" r="2"/>' % (X(s), cb))
        rep = []
        for s, v in enumerate(values):
            rep += [(X(s), Y(v)), (X(s + 1), Y(v))]
        f.line(rep, 'f-back')
        sh = [(X(0), Y(values[0])), (X(AT), Y(values[0])), (X(AT), Y(ASKED)), (X(end), Y(ASKED)),
              (X(end), Y(values[end])), (X(T), Y(values[end]))]
        f.line(sh, 'f-out')
        # the hold: amber under the time it lasts
        hold = motion.rect(X(AT), cb - 6, X(end) - X(AT), 6, 'f-amb', rx=1)
        f.raw(motion.rect(X(AT), cb - 6, X(end) - X(AT), 6, 'f-gap', rx=1))
        m.still(hold)
        f.text(X(AT) + 4, Y(ASKED) - 8, 'let go at 80 %', 'f-msg')
        why = 'reported: let go' if end < 10 else '10 s: it lapses'
        f.text(X(end) + (6 if end < 10 else -6), Y(values[end]) + (18 if end < 10 else -10), why, 'f-msg',
               'start' if end < 10 else 'end')

        # the control itself: the still at one moment, in motion each second
        when = 3.5 if end < 10 else 6.5
        sw = PW - 110
        m.still(slider(x0 + TX, ys, sw, shown(values, end, when), values[int(when)]))
        f.text(x0 + TX, ys - 10, 'at %g s' % when, 'f-sub')
        for s in range(13):
            t0 = 0.3 + s
            v = shown(values, end, s)
            m.at(t0, t0 + 1.0, slider(x0 + TX, ys, sw, v, values[min(s, 11)]), 0)
        head = '<path d="M0 %g V%g" style="stroke: var(--amber); stroke-width: 2"/>' % (cy - 4, cb)
        m.travel([(X(0), 0), (X(T), 0)], 0.3, 12.3, head)
        m.at(0.3 + AT, 0.3 + end, hold)

    yl = y0 + 40 + 52 + CH + 50
    ly = f.legend(yl, [('out', 'what the control shows'), ('back', 'what the device reported, a snapshot a second'),
                       ('amb', 'the hold'), ('gap', 'the faint mark: the device on its way')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('webapp-hold', build, paths=PATHS, symbols=SYMBOLS))
