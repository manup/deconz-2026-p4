#!/usr/bin/env python3
"""Three kinds of sensor and who sets each one's state: a device's by its reports, the Daylight
sensor by the gateway from the sun, a CLIP sensor by the client.

    python3 diagrams/api-sensors-kinds.py          # images/api-sensors-kinds.png
Brief: api-sensors-kinds.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/core/core_daylight.c', 'src/core/core_daylight.h', 'src/model/model_virtual.h',
         'src/api_write/api_write_sensor.c']
SYMBOLS = ['CORE_DAYLIGHT_TURN_INTERVAL_MS', 'CoreDaylight_Turn', 'ApiWriteSensor_Create', 'ApiWriteSensor_State',
           'buttonevent']

# (who makes it, how), (the sensor, its uniqueid), (who sets its state, how)
ROWS = [
    (('the device', 'when it joins, by its DDF'), ('a device\'s sensor', 'MAC, endpoint, cluster'),
     ('the device\'s reports', 'a switch\'s buttonevent by PUT …/state too')),
    (('the gateway', 'once it knows its coordinator'), ('Daylight', 'the coordinator\'s MAC and -01'),
     ('the gateway, every 10 s', 'from the sun at its config lat and long')),
    (('a client', 'POST /sensors, a CLIP type'), ('CLIPGenericFlag, …', 'its own uniqueid'),
     ('the client', 'PUT …/state, any of its state')),
]
BH, RG = 54, 18
C = [(MX, 280), (MX + 280 + 56, 290), (MX + 280 + 56 + 290 + 56, W - MX - (MX + 280 + 56 + 290 + 56))]


def build():
    f = figure.Fig(W, 460, 'WHO SETS A SENSOR\'S STATE',
                   'three kinds, told apart by who makes them and who sets their state')
    hy = f.top + 8
    for (x, _w), head in zip(C, ('made by', 'the sensor, its uniqueid', 'its state set by')):
        f.text(x, hy + 10, head, 'f-lab')
    y0 = hy + 26
    for i, row in enumerate(ROWS):
        y = y0 + i * (BH + RG)
        for j, ((x, w), (name, sub)) in enumerate(zip(C, row)):
            f.block(x, y, w, BH, name, sub, 'amb' if j == 1 else 'blk')
        f.arrow([(C[0][0] + C[0][1] + 2, y + BH / 2.0), (C[1][0] - 2, y + BH / 2.0)])
        f.arrow([(C[2][0] - 2, y + BH / 2.0), (C[1][0] + C[1][1] + 2, y + BH / 2.0)])
    yb = y0 + len(ROWS) * (BH + RG)
    f.text(MX, yb + 6, 'a virtual sensor\'s config, a client\'s to set too; a device\'s config written to the '
           'device where its DDF writes it', 'f-sub')
    f.fits('a virtual sensor\'s config, a client\'s to set too; a device\'s config written to the device where '
           'its DDF writes it', 'f-sub', W - 2 * MX, 'the note')
    ly = f.legend(yb + 38, [('amb', 'a sensor of /sensors'), ('blk', 'who makes it, who sets its state'),
                            ('out', 'makes it, sets its state')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-sensors-kinds', build, paths=PATHS, symbols=SYMBOLS))
