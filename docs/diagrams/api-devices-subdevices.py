#!/usr/bin/env python3
"""A device and its sub-devices: each named by the device's MAC, its endpoint and a sensor's
cluster, and each also a light of /lights or a sensor of /sensors.

    python3 diagrams/api-devices-subdevices.py          # images/api-devices-subdevices.png
Brief: api-devices-subdevices.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/rest/rest_devices.c', 'src/rest/rest_lights.c', 'src/rest/rest_sensors.c']
SYMBOLS = ['subdevices', 'uniqueid']

SUBS = [
    ('f0:d1:b8:ff:fe:00:00:01-01', 'Smart plug: state/on, alert, reachable', 'light'),
    ('f0:d1:b8:ff:fe:00:00:01-01-0702', 'ZHAConsumption: state/consumption', 'sensor'),
    ('f0:d1:b8:ff:fe:00:00:01-01-0b04', 'ZHAPower: current, power, voltage', 'sensor'),
]
BH = 54


def build():
    f = figure.Fig(W, 520, 'A DEVICE AND ITS SUB-DEVICES',
                   'one MAC address; each sub-device adds its endpoint, a sensor its cluster too')
    y0 = f.top + 8
    dx, dw = MX, 250
    sx, sw = 330, 380
    lx = 790
    lw = W - MX - lx
    f.text(dx, y0 + 10, '/devices/<uniqueid>', 'f-lab')
    f.text(sx, y0 + 10, 'subdevices[], each with its items', 'f-lab')
    f.text(lx, y0 + 10, 'also listed in', 'f-lab')

    ys = [y0 + 28 + i * (BH + 22) for i in range(len(SUBS))]
    mid = (ys[0] + ys[-1] + BH) / 2.0
    f.block(dx, mid - BH / 2.0, dw, BH, 'f0:d1:b8:ff:fe:00:00:01', 'its names, lastseen, lastannounced')
    jx = dx + dw + 30
    f.line([(dx + dw, mid), (jx, mid)], 'f-rule')
    f.line([(jx, ys[0] + BH / 2.0), (jx, ys[-1] + BH / 2.0)], 'f-rule')
    lights = (lx, ys[0])
    sensors = (lx, (ys[1] + ys[2]) / 2.0)
    for (uid, sub, kind), y in zip(SUBS, ys):
        f.line([(jx, y + BH / 2.0), (sx - 1, y + BH / 2.0)], 'f-rule')
        f.block(sx, y, sw, BH, uid, sub, 'amb')
        ty = (lights if kind == 'light' else sensors)[1] + BH / 2.0
        f.arrow([(sx + sw + 2, y + BH / 2.0), (lx - 34, y + BH / 2.0), (lx - 34, ty), (lx - 2, ty)])
    f.block(lights[0], lights[1], lw, BH, '/lights/<id>', 'a light: MAC and endpoint')
    f.block(sensors[0], sensors[1], lw, BH, '/sensors/<id>', 'a sensor: MAC, endpoint, cluster')

    yb = ys[-1] + BH + 26
    f.text(sx, yb, 'the sub-device\'s uniqueid names it in …/subdevices/<subdevice>/commands', 'f-sub')
    f.fits('the sub-device\'s uniqueid names it in …/subdevices/<subdevice>/commands', 'f-sub', W - MX - sx,
           'the note')
    ly = f.legend(yb + 34, [('amb', 'a sub-device, by its uniqueid'), ('blk', 'a device, or a list it is in'),
                            ('out', 'the same, in another list')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-devices-subdevices', build, paths=PATHS, symbols=SYMBOLS))
