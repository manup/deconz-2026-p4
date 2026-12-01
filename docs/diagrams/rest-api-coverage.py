#!/usr/bin/env python3
"""deCONZ v2's resources as blocks: the ten partly served and the event stream in amber, the rest not served.

    python3 diagrams/rest-api-coverage.py --root <deconz-2026-p4>     # images/rest-api-coverage.png
Brief: rest-api-coverage.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S3, S4, S5  # noqa: E402

W = 960
CW = W - 2 * MX
BH = 50
COLS = 5

PCOLS = 3                # the partly served, three to a row

# (resource, what of it works)
PARTLY = [
    ('/api', 'make an API key, on the gateway'),
    ('/config', 'open and close joining'),
    ('/devices', 'list, read, delete one'),
    ('/lights', 'read, rename, switch, dim, colour'),
    ('/sensors', 'read, set, make, delete'),
    ('/groups', 'read, make, change, delete, switch'),
    ('/schedules', 'read, make, change, delete, run'),
    ('/rules', 'read, make, change, delete, run'),
    ('/resourcelinks', 'read, make, change, delete'),
    ('/alarmsystems', 'read, configure, arm, its devices'),
    ('event stream', 'lights, sensors, groups, alarms changed'),
]

NOT_SERVED = [
    '/scenes',
    '/touchlink', '/capabilities',
    '/info', '/gateways', '/userparameter', '/ddf',
]

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_config_api.c', 'src/rest/rest_devices_api.c',
         'src/rest/rest_lights_api.c', 'src/rest/rest_sensors_api.c', 'src/rest/rest_groups_api.c',
         'src/rest/rest_resourcelinks_api.c', 'src/rest/rest_alarmsystems_api.c']
SYMBOLS = ['RestConfigApi_Call', 'RestDevicesApi_Call', 'RestGroupsApi_Call', 'RestLightsApi_Call', 'RestSensorsApi_Call',
           'RestResourceLinksApi_Call', 'RestAlarmSystemsApi_Call', 'restCreateUser']


def build():
    f = figure.Fig(W, 600, 'THE deCONZ v2 API IN p4',
                   'ten resources and the event stream are partly served; the others are not yet')

    y = f.top + 22
    f.text(MX, y - 10, 'PARTLY SERVED', 'f-cap')
    pw = (CW - (PCOLS - 1) * S3) / float(PCOLS)
    for i, (name, sub) in enumerate(PARTLY):
        r, c = divmod(i, PCOLS)
        f.block(MX + c * (pw + S3), y + r * (BH + S3), pw, BH, name, sub, 'amb')

    y += ((len(PARTLY) + PCOLS - 1) // PCOLS) * (BH + S3) - S3 + S5 + 22
    f.text(MX, y - 10, 'NOT SERVED', 'f-cap')
    uw = (CW - (COLS - 1) * S3) / float(COLS)
    for i, name in enumerate(NOT_SERVED):
        r, c = divmod(i, COLS)
        f.block(MX + c * (uw + S3), y + r * (BH - 8 + S3), uw, BH - 8, name, None, 'owe')

    rows = (len(NOT_SERVED) + COLS - 1) // COLS
    bottom = y + rows * (BH - 8 + S3) - S3
    ly = f.legend(bottom + 34, [('amb', 'partly served, with what works'),
                                ('owe', 'not served yet')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-api-coverage', build, paths=PATHS, symbols=SYMBOLS))
