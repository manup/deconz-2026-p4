#!/usr/bin/env python3
"""Making a floor plan: a loop on the agent's machine, then four calls to the gateway.

    python3 diagrams/floor-plan-steps.py --root <p4>     # images/floor-plan-steps.png
Brief: floor-plan-steps.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

BW, G, BH = 236, 28, 56          # a step's width, the gap between steps, a step's height
X = [MX + 12 + i * (BW + G) for i in range(4)]
W = X[3] + BW + 12 + MX

PATHS = ['tools/vgor/src/vgor/vgor_run.c', 'src/rest/rest_graphics_api.c',
         'src/api_write/api_write_resourcelink.c', 'webapp/js/pages/plan.js']


def build():
    f = figure.Fig(W, 460, 'MAKING A FLOOR PLAN',
                   'drawn and checked on the agent\'s machine until it is right; '
                   'only then sent to the gateway')
    pad = 12

    # on the agent's machine: ask, write, compile, render, with the loop back
    ra = f.top + 30
    yl = ra + BH + 30                       # the loop's line
    b1 = yl + 18                            # the band's bottom
    f.band(X[0] - pad, ra - 30, X[3] + BW + pad - (X[0] - pad), b1 - (ra - 30), 'ON THE AGENT\'S MACHINE')
    f.block(X[0], ra, BW, BH, '1  ask the user', 'rooms, sizes, openings, devices')
    f.block(X[1], ra, BW, BH, '2  write the plan', 'the text form, in millimetres')
    f.block(X[2], ra, BW, BH, '3  compile and check', 'vgor makes the file')
    f.block(X[3], ra, BW, BH, '4  render and look', 'the user sees the picture', 'amb')
    ym = ra + BH / 2.0
    for i in range(3):
        f.arrow([(X[i] + BW + 1, ym), (X[i + 1] - 2, ym)])

    # the loop: from the picture back to the text form
    xa, xb = X[3] + BW * 0.3, X[1] + BW / 2.0
    f.line([(xa, ra + BH + 1), (xa, yl), (xb, yl), (xb, ra + BH + 2)], 'f-out', 'ink')
    f.text((xa + xb) / 2.0, yl - 8, 'not right yet: change the text and go round again',
           'f-sub', 'middle')

    # right: the finished file goes down to the gateway
    yc = b1 + 22
    rg = yc + 22 + 30
    xd = X[3] + BW * 0.8
    x5 = X[0] + BW / 2.0
    f.text(xd - S2, yc - 6, 'right: the finished file', 'f-sub', 'end')

    # on the gateway: key, upload, link, see
    f.band(X[0] - pad, rg - 30, X[3] + BW + pad - (X[0] - pad), BH + 30 + pad, 'ON THE GATEWAY')
    f.block(X[0], rg, BW, BH, '5  get an API key', 'once, for curl and the web app')
    f.block(X[1], rg, BW, BH, '6  upload the plan', 'as plan/ground')
    f.block(X[2], rg, BW, BH, '7  link each device', 'one resource link each')
    f.block(X[3], rg, BW, BH, '8  see it in the web app', 'the Plan page')
    ym = rg + BH / 2.0
    for i in range(3):
        f.arrow([(X[i] + BW + 1, ym), (X[i + 1] - 2, ym)])

    # drawn over the band, so its head reaches step 5
    f.line([(xd, ra + BH + 1), (xd, yc), (x5, yc), (x5, rg - 2)], 'f-out', 'ink')

    ly = f.legend(rg + BH + pad + 34, [('amb', 'where the user says yes or no'), ('blk', 'a step'),
                                       ('band', 'where it runs')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('floor-plan-steps', build, paths=PATHS))
