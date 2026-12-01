#!/usr/bin/env python3
"""A colour temperature as sent: into the light's own range, then into the command's.

    python3 diagrams/api-lights-ct.py          # images/api-lights-ct.png
Brief: api-lights-ct.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
X0 = MX + 200
X1 = W - MX - 24
LO, HI = 0, 700                 # mired drawn
RH = 110                        # one light's row

PATHS = ['src/api_write/api_write_light.c', 'src/api_write/api_write_inner.h',
         'devices/generic/commands/ct_command.json']
SYMBOLS = ['apiWriteLightCt', 'API_WRITE_CT_MIN_CREDIBLE', 'ctmin', 'ctmax']

# a light: name, what it says, its range or None, moves (asked, sent, where the label goes)
LIGHTS = [
    ('the IKEA bulb', 'ctmin 250, ctmax 454', (250, 454), [(100, 250, 'mid'), (600, 454, 'mid')]),
    ('a light not read yet', 'ctmin, ctmax not known', None, [(100, 153, 'left'), (600, 500, 'mid')]),
]
CMD = (153, 500)


def x(v):
    return X0 + (v - LO) * (X1 - X0) / float(HI - LO)


def build():
    f = figure.Fig(W, 520, 'A COLOUR TEMPERATURE, AS SENT',
                   'ct is taken into the light\'s ctmin to ctmax, then into the command\'s 153 to 500 mired')
    top = f.top + 30

    # the scale, once: mired above, kelvin under, warmer to the right
    f.text(MX, top + 4, 'mired', 'f-lab')
    for v in (0, 153, 250, 454, 500, 700):
        f.text(x(v), top + 4, '%d' % v, 'f-axl', 'middle')

    # the command's range, behind both lights
    y0 = top + 18
    yb = y0 + len(LIGHTS) * RH
    f.rect(x(CMD[0]), y0, x(CMD[1]) - x(CMD[0]), yb - y0, 'f-band', rx=2)
    f.text(x(CMD[0]) + S2, yb - S2, 'the ct command\'s range', 'f-sub')

    for i, (name, says, rng, moves) in enumerate(LIGHTS):
        ay = y0 + i * RH + 68
        f.text(MX, ay - 2, name, 'f-lab')
        f.text(MX, ay + 14, says, 'f-sub')
        if rng:
            f.rect(x(rng[0]), ay - 6, x(rng[1]) - x(rng[0]), 12, 'f-blk', rx=1)
        f.line([(X0, ay), (X1, ay)], 'f-rule')
        for asked, sent, where in moves:
            xa, xs = x(asked), x(sent)
            lift = ay - 32
            f.line([(xa, ay - 6), (xa, lift), (xs, lift), (xs, ay - 7)], 'f-out', 'ink')
            f.raw('<circle class="f-tag" cx="%g" cy="%g" r="4.5"/>' % (xa, ay))
            f.raw('<circle class="k-ink" cx="%g" cy="%g" r="4.5"/>' % (xs, ay))
            label = '%d sent as %d' % (asked, sent)
            if where == 'mid':
                f.text((xa + xs) / 2.0, lift - 6, label, 'f-msg', 'middle')
                f.fits(label, 'f-msg', abs(xs - xa) + 40, 'the move %r' % label)
            else:
                f.text(xa - S2, lift + 4, label, 'f-msg', 'end')
                f.fits(label, 'f-msg', xa - S2 - MX - 150, 'the move %r' % label)

    # kelvin under the scale
    f.text(MX, yb + 18, 'kelvin', 'f-lab')
    for v in (153, 250, 454, 500):
        f.text(x(v), yb + 18, '%d' % round(1e6 / v), 'f-axl', 'middle')
    f.text(x(700) - 30, yb + 18, 'warmer →', 'f-sub')

    ly = f.legend(yb + 56, [('band', 'what the command takes'), ('blk', 'the light\'s own range'),
                            ('out', 'a value asked, to the one sent')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-lights-ct', build, paths=PATHS, symbols=SYMBOLS))
