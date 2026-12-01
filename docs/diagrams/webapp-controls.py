#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""A control on the page: written through the REST API, confirmed by the next snapshot.
The brief is webapp-controls.brief.md.

    python3 diagrams/webapp-controls.py          # images/webapp-controls.png
    python3 diagrams/webapp-controls.py --check
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import D, S4  # noqa: E402

PATHS = ['webapp/js/views/devices.js', 'webapp/js/views/joining.js', 'webapp/js/controls.js',
         'webapp/js/api.js', 'src/rest/rest_devices_api.h', 'src/rest/rest_config_api.h',
         'src/webapp/stats_actor.c']
SYMBOLS = ['RestDevicesApi_Call', 'RestConfigApi_Call', 'CoreActor_RequestCommands']


def build():
    f = figure.Fig(1060, 1100, 'A CONTROL',
                   'a write goes through the REST API; what the control shows comes back in a snapshot')
    seq = figure.Seq(f, {'page': (140, 'page', 'an API key held'),
                         'rest': (420, 'core thread', 'REST actor ' + D + ' model'),
                         'snap': (680, 'stats actor', 'the snapshot'),
                         'dev': (930, 'the device', 'over the network')},
                     f.top + 8, head_w=190)
    seq = motion.Replay(seq)

    y0 = seq.y
    seq.skip(30)
    seq.msg('page', 'rest', 'GET /devices/<id>', 'its sub-devices')
    seq.msg('page', 'rest', 'GET …/subdevices/<id>/commands')
    seq.msg('rest', 'page', 'on · off · bri · ct, their ranges', 'a control only where one is offered',
            back=True)
    seq.frame('page', 'rest', y0, 'ONCE A DEVICE, INTERVIEWED', pad=110)

    seq.skip(8)
    ya = seq.msg('page', 'rest', 'POST …/commands', 'a slider let go: [{command: "bri", …}]')
    seq.msg('rest', 'page', 'taken', 'not yet done', back=True)
    seq.msg('rest', 'dev', 'the command', 'over the network')
    seq.msg('dev', 'rest', 'reports state/bri', 'kept in the model', back=True)
    seq.msg('snap', 'rest', 'reads the model', 'its next round')
    seq.msg('snap', 'page', 'the next snapshot', 'carries state/bri', back=True)
    yb = seq.self_msg('page', 'lets the hold go', 'shows what the device reported')
    x = seq.x['page']
    f.rect(x - 5, ya + 6, 10, yb - ya - 6, 'f-now', rx=1)
    ym = (ya + yb) / 2.0
    for i, line in enumerate(('holds the value', 'asked for, until', 'the device', 'reports it')):
        f.text(x - 14, ym - 20 + i * 14, line, 'f-sub', 'end')
    seq.note('page', 'rest', 'no report for a while: the hold lapses, the reported value shows', pad=110)

    seq.skip(8)
    y1 = seq.y
    seq.skip(30)
    seq.msg('page', 'rest', 'PUT /config  permitjoin', 'open, or close with 0')
    seq.msg('snap', 'page', 'the next snapshot', 'joining open, and the time left', back=True)
    seq.frame('page', 'snap', y1, 'JOINING, THE SAME WAY', pad=110)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request'), ('back', 'what comes back'),
                             ('now', 'the page holds what it asked for'),
                             ('alt', 'a step of its own')])
    m = motion.Motion(f, 'webapp-controls', period=15)
    seq.play(m)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('webapp-controls', build, paths=PATHS, symbols=SYMBOLS))
