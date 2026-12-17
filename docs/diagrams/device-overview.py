#!/usr/bin/env python3
"""The device layer in one picture: its parts, the four pure machines, its neighbours.

    python3 diagrams/device-overview.py --root <deconz-2026-p4>    # images/device-overview.png
Brief: device-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4, D  # noqa: E402

W = 1072
G = 12                                   # the gap between columns
N = 6
CW = (W - 2 * MX - (N - 1) * G) / float(N)
BH = 52


def col(i):
    return MX + i * (CW + G)


PATHS = ['src/core/core_actor.c', 'src/core/core.c', 'src/rest/rest_devices_api.c', 'src/device/device.c',
         'src/device/device_interview.c', 'src/device/device_bind.c', 'src/device/device_read.c',
         'src/device/device_request.c', 'src/device/device_match.c', 'src/device/device_parse.c',
         'src/device/device_sensor.c',
         'src/device/interview.c', 'src/device/bind_round.c', 'src/device/item_read.c',
         'src/device/state_change.c', 'src/model/model.h', 'src/zcl/zcl_codec.h',
         'src/zdp/zdp_codec.h', 'src/ddf/ddf_index.h', 'src/js/js_run.h']
SYMBOLS = ['DeviceSink', 'Device_RequestCommands', 'Device_Cancel', 'Device_Turn']

GLUE = [('device_interview', 'ZDP and Basic frames'), ('device_bind', 'ZDP and reporting frames'),
        ('device_read', 'the device tick'), ('device_request', 'requests and commands')]
MACHINES = [('interview', 'what the device is'), ('bind_round', 'bindings, reporting'),
            ('item_read', 'its items read'), ('state_change', 'one per open request')]


def build():
    f = figure.Fig(W, 900, 'THE DEVICE LAYER',
                   'one entry hands each event to its concern; the machines are pure; '
                   'the core actor turns it all')

    # ---- above: the core actor, and the REST API beside it
    y = f.top + 4
    caW = 3 * CW + 2 * G
    f.block(MX, y, caW, BH, 'core actor', 'owns the layer ' + D + ' its thread ' + D + ' its timer', 'tag')
    rx = col(4)
    rw = W - MX - rx
    f.block(rx, y, rw, BH, 'REST API', 'on the same queue', 'tag')
    f.arrow([(rx - 2, y + BH / 2.0), (MX + caW + 2, y + BH / 2.0)])
    f.text((MX + caW + rx) / 2.0, y + BH / 2.0 - 8, 'commands', 'f-msg', 'middle')
    f.text((MX + caW + rx) / 2.0, y + BH / 2.0 + 16, 'cancels', 'f-sub', 'middle')

    # ---- the layer
    yb = y + BH + 84
    bandTop = yb - 30
    ax = MX + 60
    f.arrow([(ax, y + BH + 2), (ax, bandTop - 2)])
    f.text(ax + S2, y + BH + 30, 'the network\'s events', 'f-msg')
    f.text(ax + S2, y + BH + 45, 'the time: Device_Turn', 'f-sub')
    bx = MX + caW - 60
    f.arrow([(bx, bandTop - 2), (bx, y + BH + 2)])
    f.text(bx - S2, y + BH + 30, 'requests ' + D + ' events', 'f-msg', 'end')
    f.text(bx - S2, y + BH + 45, 'through apsde, its sink', 'f-sub', 'end')
    qx = rx + rw / 2.0
    f.arrow([(qx, y + BH + 2), (qx, bandTop - 2)])
    f.text(qx + S2, y + BH + 30, 'reads', 'f-msg')
    f.text(qx + S2, y + BH + 45, 'commands offered, open requests', 'f-sub')

    # the entry points
    pad = 12
    yg = yb + BH + 32
    ym = yg + BH + 32
    bandBot = ym + BH + pad
    f.band(MX - pad, bandTop, W - 2 * MX + 2 * pad, bandBot - bandTop,
           'DEVICE LAYER ' + D + ' NO THREAD, NO CLOCK, NO I/O OF ITS OWN')
    f.block(MX, yb, W - 2 * MX, BH, 'device',
            'the entry points: each frame, confirm and deadline handed to its concern')
    for i, (name, sub) in enumerate(GLUE):
        x = col(i)
        f.arrow([(x + CW / 2.0, yb + BH + 2), (x + CW / 2.0, yg - 2)])
        f.block(x, yg, CW, BH, name, sub)
        f.arrow([(x + CW / 2.0 - 16, yg + BH + 2), (x + CW / 2.0 - 16, ym - 2)])
        f.arrow([(x + CW / 2.0 + 16, ym - 2), (x + CW / 2.0 + 16, yg + BH + 2)])
        if i == 0:
            f.text(x + CW / 2.0 - 16 - S2, yg + BH + 21, 'events', 'f-sub', 'end')
            f.text(x + CW / 2.0 + 16 + S2, yg + BH + 21, 'actions', 'f-sub')
        mname, msub = MACHINES[i]
        f.block(x, ym, CW, BH, mname, msub, 'amb')

    # the three concerns without a machine
    for i, (name, sub) in ((4, ('device_sensor', 'a sensor\'s held state')),
                           (5, ('device_parse', 'a frame to its items'))):
        x = col(i)
        f.arrow([(x + CW / 2.0, yb + BH + 2), (x + CW / 2.0, yg - 2)])
        f.block(x, yg, CW, BH, name, sub)

    # the match in the row of no machine, above the DDFs it reads
    x = col(4)
    f.arrow([(x - G / 2.0, yb + BH + 2), (x - G / 2.0, ym + BH / 2.0), (x - 2, ym + BH / 2.0)])
    f.block(x, ym, CW, BH, 'device_match', 'the DDF chosen')

    # ---- below: what it uses
    yl = bandBot + 64
    mw = 3 * CW + 2 * G
    f.block(MX, yl, mw, BH, 'model', 'the tables: devices, resources, items', 'tag')
    f.arrow([(MX + mw / 2.0, bandBot + 2), (MX + mw / 2.0, yl - 2)])
    f.text(MX + mw / 2.0 + S2, bandBot + 36, 'sets them', 'f-sub')

    f.block(col(3), yl, CW, BH, 'zcl, zdp', 'the frame codecs', 'tag')
    f.line([(col(3) + CW / 2.0, bandBot + 2), (col(3) + CW / 2.0, yl - 2)], 'f-out', 'ink', tail=True)
    f.text(col(3) + CW / 2.0 + S2, bandBot + 36, 'frames', 'f-sub')

    f.block(col(4), yl, CW, BH, 'ddf', 'DDFs: read-only', 'tag')
    f.arrow([(col(4) + CW / 2.0, yl - 2), (col(4) + CW / 2.0, bandBot + 2)])

    f.block(col(5), yl, CW, BH, 'js', 'runs the scripts', 'tag')
    f.arrow([(col(5) + CW / 2.0, yg + BH + 2), (col(5) + CW / 2.0, yl - 2)])

    ly = f.legend(yl + BH + 36, [('amb', 'a pure machine: events in, actions out'), ('blk', 'a part of the layer'),
                                 ('tag', 'a neighbour'), ('band', 'the layer')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-overview', build, paths=PATHS, symbols=SYMBOLS))
