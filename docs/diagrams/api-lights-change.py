#!/usr/bin/env python3
"""A light's state set, as a client sees it: the success at once, the change when the light says so.

    python3 diagrams/api-lights-change.py          # images/api-lights-change.png
Brief: api-lights-change.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/api_write/api_write_light.c', 'src/rest/rest_actor.c', 'src/rest/rest_lights.c',
         'src/device/device_request.c']
SYMBOLS = ['ApiWriteLight_State', 'Device_RequestCommands', 'RestLights_Event', 'restItemSet']


def build():
    f = figure.Fig(W, 700, 'A LIGHT\'S STATE SET',
                   'the success says the gateway took it; the changed event says the light did it')
    seq = figure.Seq(f, {'client': (126, 'client', 'REST and its event stream'),
                         'gw': (566, 'gateway', 'p4'),
                         'light': (936, 'bulb 5', 'over Zigbee')}, f.top + 8, head_w=200)
    seq = motion.Replay(seq)
    seq.msg('client', 'gw', 'PUT /lights/5/state {"bri": 254}')
    seq.msg('gw', 'client', '[{"success": {"/lights/5/state/bri": 254}}]', 'the commands taken, not yet done', back=True,
            amber=True)
    seq.msg('gw', 'light', 'Move to Level, 254', 'as soon as the light may be sent to')
    seq.msg('light', 'gw', 'APS confirm', 'the frame is on its way', back=True)
    seq.msg('client', 'gw', 'GET /lights/5')
    seq.msg('gw', 'client', '"state": {"bri": 180, ...}', 'what the light said last', back=True)
    seq.msg('light', 'gw', 'Report Attributes, level 254', 'at the light\'s pace, or when read', back=True)
    seq.msg('gw', 'client', '{"e": "changed", "r": "lights", "id": "5", ...}', 'its whole state, "bri": 254',
            back=True, amber=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request or a command'), ('back', 'an answer, a report, an event'),
                             ('now', 'what a client waits for')])
    m = motion.Motion(f, 'api-lights-change', period=11)
    seq.play(m, step=1.2)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-lights-change', build, paths=PATHS, symbols=SYMBOLS))
