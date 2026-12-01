#!/usr/bin/env python3
"""A sensor's settings changed: one the device keeps is answered at once and written when the
sleeper is next heard, its event once it is read back; one the gateway keeps changes at once.

    python3 diagrams/api-sensors-config.py          # images/api-sensors-config.png
Brief: api-sensors-config.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/api_write/api_write_sensor.c', 'src/api_write/api_write_inner.h', 'src/device/device_request.c',
         'src/device/state_change.c']
SYMBOLS = ['ApiWriteInner_SetObjectItems', 'DEVICE_AWAKE_MS', 'STATE_CHANGE_STATE_MS', 'delay', 'offset']


def build():
    f = figure.Fig(W, 900, 'A SENSOR\'S SETTINGS CHANGED',
                   'the answer comes at once; a setting the device keeps arrives later, and its event says when')
    seq = figure.Seq(f, {'client': (130, 'client', 'REST and its socket'),
                         'gw': (520, 'gateway', 'its items, their writes'),
                         'dev': (900, 'motion sensor', 'asleep, waking to report')}, f.top + 8, head_w=180)
    seq = motion.Replay(seq)

    seq.label('A SETTING THE DEVICE KEEPS', x=142)
    seq.msg('client', 'gw', 'PUT …/config {"delay": 60}', 'its DDF has a write for it: a request')
    seq.msg('gw', 'client', '[{"success": {"…/config/delay": 60}}]', 'at once: the sensor has nothing yet',
            back=True)
    seq.note('client', 'dev', 'the sensor sleeps: the write waits until it is heard', pad=60)
    seq.msg('dev', 'gw', 'a report, any', 'heard: sent to within 8 s', back=True)
    seq.msg('gw', 'dev', 'Write Attributes', 'delay 60')
    seq.msg('dev', 'gw', 'Write Attributes Response', 'success', back=True)
    seq.msg('gw', 'dev', 'Read Attributes', 'not reported within 5 s: read back')
    seq.msg('dev', 'gw', 'its answer: 60', 'config/delay changed', back=True)
    seq.msg('gw', 'client', 'changed /sensors/<id>', '{"config": {…, "delay": 60, …}}', back=True, amber=True)

    seq.label('A SETTING THE GATEWAY KEEPS', x=142)
    seq.msg('client', 'gw', 'PUT …/config {"offset": 50}', 'no write: held as asked')
    seq.msg('gw', 'client', '[{"success": {"…/config/offset": 50}}]', back=True)
    seq.msg('gw', 'client', 'changed /sensors/<id>', 'its config, at once; no frame', back=True, amber=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a call or a frame'), ('back', 'an answer, a report, an event'),
                             ('now', 'where the client learns it is done')])
    m = motion.Motion(f, 'api-sensors-config', period=15)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-sensors-config', build, paths=PATHS, symbols=SYMBOLS))
