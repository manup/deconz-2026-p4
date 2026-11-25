#!/usr/bin/env python3
"""A request's life: made by a POST of commands, open until one of six results, its handled
event once, then forgotten.

    python3 diagrams/api-devices-request.py --root <deconz-2026-p4>     # images/api-devices-request.png
Brief: api-devices-request.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4, S5  # noqa: E402

W = 1000
RH = 40                 # a result's height
RG = 8                  # between results

STATES = ['queued', 'sending', 'verifying', 'reading']
RESULTS = [
    ('finished', 'every target heard at its value'),
    ('failed', 'its timeout passed first'),
    ('refused', 'the device answered an error'),
    ('cancelled', 'by DELETE'),
    ('replaced', 'a later request, same items'),
    ('gone', 'the device left'),
]

PATHS = ['src/rest/rest_devices.c', 'src/rest/rest_devices_api.c']
SYMBOLS = STATES + [r[0] for r in RESULTS] + ['handled', 'requests', 'commands']


def build():
    f = figure.Fig(W, 600, 'A REQUEST\'S LIFE',
                   'open until it ends one way of six; its handled event comes once, then it is gone')
    y0 = f.top + 8
    colH = len(RESULTS) * RH + (len(RESULTS) - 1) * RG
    mid = y0 + colH / 2.0

    # the POST, and its refusal
    px, pw, ph = MX, 150, 50
    py = mid - ph / 2.0
    f.block(px, py, pw, ph, 'POST', '…/commands', 'tag')
    gy = y0 + colH - 50
    f.arrow([(px + pw / 2.0, py + ph + 2), (px + pw / 2.0, gy - 2)])
    f.text(px + pw / 2.0 + S2, py + ph + 26, 'refused at once', 'f-sub')
    f.block(px, gy, pw, 50, 'an error', 'no request is made', 'gap')

    # the open request: the states a GET shows, in no fixed order
    bx, bw = px + pw + 44, 262
    f.arrow([(px + pw + 2, mid), (bx - 2, mid)])
    f.text(px + pw + 6, mid - 8, 'an id', 'f-sub')
    f.band(bx, y0, bw, colH, 'OPEN')
    f.text(bx + S2, y0 + 34, 'its state, as GET shows it:', 'f-sub')
    sw = (bw - 2 * S3 - S2) / 2.0
    for i, s in enumerate(STATES):
        sx = bx + S3 + (i % 2) * (sw + S2)
        sy = y0 + 48 + (i // 2) * (36 + S2)
        f.block(sx, sy, sw, 36, s, None, 'blk', center=True)
    cy = y0 + colH - 2 * (22 + S2) - S2
    for m, path, what in (('GET', '…/requests/<id>', 'reads it'),
                          ('DELETE', '…/requests/<id>', 'cancels it')):
        w = f.chip(bx + S3, cy, m, h=22)
        f.text(bx + S3 + w + S2, cy + 15, path + ' ' + what, 'f-sub')
        f.fits(path + ' ' + what, 'f-sub', bw - 2 * S3 - w - S2, 'the open band')
        cy += 22 + S2

    # the six results, each reached from the open request
    rx, rw = bx + bw + 44, 224
    jx = bx + bw + 20
    ys = [y0 + i * (RH + RG) for i in range(len(RESULTS))]
    f.line([(bx + bw, mid), (jx, mid)], 'f-out')
    f.line([(jx, ys[0] + RH / 2.0), (jx, ys[-1] + RH / 2.0)], 'f-out')
    for (name, why), ry in zip(RESULTS, ys):
        f.block(rx, ry, rw, RH, name, why, 'blk')
        f.arrow([(jx, ry + RH / 2.0), (rx - 2, ry + RH / 2.0)])

    # every result: its handled event, once; then the request is forgotten
    ex = rx + rw + 44
    ew = W - MX - ex
    kx = rx + rw + 20
    for ry in ys:
        f.line([(rx + rw, ry + RH / 2.0), (kx, ry + RH / 2.0)], 'f-out')
    f.line([(kx, ys[0] + RH / 2.0), (kx, ys[-1] + RH / 2.0)], 'f-out')
    eh = 64
    ey = mid - eh - S3
    f.arrow([(kx, ey + eh / 2.0), (ex - 2, ey + eh / 2.0)])
    f.block(ex, ey, ew, eh, 'handled', 'its event, once, on the socket', 'amb')
    f.text(ex + S3, ey + eh + 16, 'WebSocket …/devices/requests', 'f-sub')
    fy = mid + S5 + S4
    f.arrow([(ex + ew / 2.0, ey + eh + 24), (ex + ew / 2.0, fy - 2)])
    f.block(ex, fy, ew, 50, 'forgotten', 'GET and DELETE: 404', 'gap')

    ly = f.legend(y0 + colH + 40, [('amb', 'where the outcome arrives'), ('band', 'open: it can be read and cancelled'),
                                    ('blk', 'a state or a result'), ('tag', 'a call'),
                                    ('gap', 'no request')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-devices-request', build, paths=PATHS, symbols=SYMBOLS))
