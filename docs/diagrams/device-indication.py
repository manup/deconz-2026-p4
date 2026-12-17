#!/usr/bin/env python3
"""A frame from a device through the device layer: every part that waits on the device, in a fixed order.

    python3 diagrams/device-indication.py          # images/device-indication.png
Brief: device-indication.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/device.c']
SYMBOLS = ['Device_OnIndication', 'Model_ByAddress', 'DeviceRead_Heard', 'DeviceInterview_Handle',
           'DeviceMatch_OtaFrame', 'DeviceBind_OnIndication', 'DeviceParse_Indication', 'DeviceRead_OnIndication',
           'DeviceChange_OnIndication', 'DeviceBind_Tell', 'DeviceChange_Turn', 'Device_SyncAll']

BW, BH, G = 232, 52, 32
ST = [  # name, what it does, what it does for the report played
    ('Model_ByAddress', 'its device, by the address', 'plug 2, by its network address'),
    ('DeviceRead_Heard', 'heard: reachable, reads\' rest over', 'heard: its reads\' rest, if any, is over'),
    ('DeviceMatch_OtaFrame', 'a new OTA version: matched again', 'no OTA frame: passed'),
    ('DeviceInterview_Handle', 'the answer an interview awaits', 'no interview runs: passed'),
    ('DeviceBind_OnIndication', 'the answer a round awaits', 'no round runs: passed'),
    ('DeviceParse_Indication', 'its items set by their parse', 'state/on set to true by its parse'),
    ('DeviceRead_OnIndication', 'the answer a read awaits', 'no read awaited: passed'),
    ('DeviceChange_OnIndication', 'the open requests\' verdicts', 'a toggle\'s target heard at its value: '
     'FINISHED'),
    ('DeviceBind_Tell', 'awake: a round that waited starts', 'its receiver is on: nothing waited'),
    ('DeviceChange_Turn', 'awake: a request that waited goes', 'nothing waits to be sent'),
    ('DeviceRead_Heard', 'an awake frame: items due read', 'a report is no awake frame: no visit'),
    ('Device_SyncAll', 'the devices\' own items up to date', 'lastupdated and the rest, for the REST API'),
]


def build():
    f = figure.Fig(W, 700, 'A FRAME FROM A DEVICE',
                   'Device_OnIndication hands it to every part that waits on the device, always in this order')
    y0 = f.top + 40
    cols = 4
    pos = []
    for i in range(len(ST)):
        r, c = divmod(i, cols)
        if r % 2:
            c = cols - 1 - c
        pos.append((MX + c * (BW + G), y0 + r * (BH + 56)))
    for i, ((name, sub, _), (x, y)) in enumerate(zip(ST, pos)):
        f.block(x, y, BW, BH, name, sub, 'blk')
    f.text(MX, y0 - 14, 'an indication in', 'f-sub')

    # the way between the stations
    way = []
    for i in range(len(ST) - 1):
        (xa, ya), (xb, yb) = pos[i], pos[i + 1]
        if ya == yb:
            if xb > xa:
                pts = [(xa + BW + 2, ya + BH / 2.0), (xb - 2, yb + BH / 2.0)]
            else:
                pts = [(xa - 2, ya + BH / 2.0), (xb + BW + 2, yb + BH / 2.0)]
        else:
            pts = [(xa + BW / 2.0, ya + BH + 2), (xb + BW / 2.0, yb - 2)]
        f.arrow(pts)
        way.append(pts)

    # no resources: the frame stops after the OTA check, unless an interview awaits it
    xo, yo = pos[2]
    xm, ym = xo + BW + G / 2.0, yo + BH + 28
    f.arrow([(xm, yo + BH / 2.0), (xm, ym), (xm - 60, ym)], back=True)
    f.text(xm - 66, ym + 4, 'no resources yet, and no interview\'s answer: nothing more', 'f-sub', 'end')

    ry = pos[-1][1] + BH + 44
    f.group(MX, ry, W - 2 * MX, 'an attribute report', 'state/on true, from a plug a toggle was sent to')
    jx, jy = MX, ry + 34
    m = motion.Motion(f, 'device-indication', period=len(ST) * 1.2 + 2.0)
    still1 = 'one report sets the items, and gives a request its verdict, in the same turn'
    still2 = 'a sleeper heard is awake: a round or a request that waited goes now, its reads on an awake frame'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))
    px, py = pos[5]
    m.still(motion.rect(px, py, BW, BH, 'f-amb') + motion.text(px + 12, py + BH / 2.0 - 3, ST[5][0], 'f-aid') +
            motion.text(px + 12, py + BH / 2.0 + 13, ST[5][1], 'f-asub'))

    t = 0.6
    for i, ((name, sub, words), (x, y)) in enumerate(zip(ST, pos)):
        if i:
            m.travel(way[i - 1], t - 0.35, t)
        m.at(t, t + 1.2, motion.rect(x, y, BW, BH, 'f-now'))
        m.at(t, t + 1.2, motion.text(x + 12, y + BH / 2.0 - 3, name, 'f-aid'))
        m.at(t, t + 1.2, motion.text(x + 12, y + BH / 2.0 + 13, sub, 'f-asub'))
        m.at(t, t + 1.2, m.text(jx, jy, name, 'f-msg'), 0)
        m.at(t, t + 1.2, m.text(jx, jy + 20, words, 'f-sub'), 0)
        t += 1.2

    m.end()
    f.h = jy + 20 + S4 + 8
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-indication', build, paths=PATHS, symbols=SYMBOLS))
