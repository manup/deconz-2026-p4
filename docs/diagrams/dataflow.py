#!/usr/bin/env python3
"""A REST command on its way to the device, and its outcome on its way back.

Content only: the style and the renderer are figure.py's. Brief: dataflow.brief.md.
Every message printed is a message id or call of src/, checked before the figure draws.

    python3 diagrams/dataflow.py        # images/dataflow.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import D, MX, S2, S4  # noqa: E402

W = 1120
SYMBOLS = ['HTTP_M_REQUEST', 'HTTP_M_ANSWER', 'HTTP_M_EVENT', 'Device_ChangeByCommands',
           'ZIGBEE_M_APS_DATA_REQUEST', 'ZIGBEE_M_APS_DATA_CONFIRM', 'ZIGBEE_M_APS_DATA_INDICATION',
           'DEVICE_EVENT_CHANGE_HANDLED', 'Device_OnIndication']


def build():
    f = figure.Fig(W, 1200, 'DATA FLOW: A COMMAND AND ITS OUTCOME',
                   'the id comes back at once; the outcome follows once the device reports it')
    heads = {
        'cli': (110, 'REST client', 'outside'),
        'http': (330, 'http', 'io thread'),
        'core': (580, 'rest %s core' % D, 'core thread'),
        'zigbee': (830, 'zigbee', 'zigbee0 thread'),
        'dev': (1010, 'device', 'beyond the RCP'),
    }
    s = figure.Seq(f, heads, f.top + S2, head_w=150, step=40)

    s.label('NOW', x=MX)
    s.msg('cli', 'http', 'POST .../commands', 'a sub-device\'s commands')
    s.msg('http', 'core', 'HTTP_M_REQUEST', 'the body in a slot http lends')
    s.self_msg('core', 'Device_ChangeByCommands', 'the model opens a request')
    s.msg('core', 'http', 'HTTP_M_ANSWER', 'success, and the request\'s id', back=True)
    s.msg('http', 'cli', '200', 'the id', back=True, amber=True)

    s.skip(S2)
    s.label('LATER', x=MX)
    s.msg('core', 'zigbee', 'ZIGBEE_M_APS_DATA_REQUEST', 'the command\'s frame')
    s.msg('zigbee', 'dev', 'APS frame', 'stack, then RCP')
    s.msg('zigbee', 'core', 'ZIGBEE_M_APS_DATA_CONFIRM', 'sent', back=True)
    s.msg('dev', 'zigbee', 'report', 'its new state')
    s.msg('zigbee', 'core', 'ZIGBEE_M_APS_DATA_INDICATION', 'the report, in this tree\'s types')
    s.self_msg('core', 'Device_OnIndication', 'a DDF script sets the item')
    s.msg('core', 'http', 'HTTP_M_EVENT', 'the request handled')
    s.msg('http', 'cli', 'WebSocket frame', 'on .../devices/requests', amber=True)
    bottom = s.end()

    ly = f.legend(bottom + 30, [('now', 'what the client gets'), ('out', 'a message or a call'),
                                ('back', 'an answer')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('dataflow', build, symbols=SYMBOLS))
