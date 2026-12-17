#!/usr/bin/env python3
"""How answers find what was sent: a REST request of a command, end to end.

    python3 diagrams/answers.py --root <deconz-2026-p4>    # images/answers.png
Brief: answers.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import S4  # noqa: E402

PATHS = ['src/rest/rest_devices_api.c', 'src/rest/rest_actor.c', 'src/device/device_tag.h',
         'src/device/device_change.c', 'src/device/device_parse.c', 'src/zigbee/zigbee_requests.c']
SYMBOLS = ['DeviceTag_Make', 'DEVICE_EVENT_CHANGE_HANDLED', 'ZIGBEE_M_APS_DATA_CONFIRM', 'DeviceChange_Heard',
           'DeviceChange_OnIndication', 'DeviceRead_OnIndication']


def build():
    f = figure.Fig(1000, 1000, 'ANSWERS',
                   'the confirm comes by its tag, a reply by its device and number, the result by its request id')
    seq = figure.Seq(f, {'user': (130, 'REST client', 'over HTTP'),
                         'core': (400, 'core thread', 'rest ' + figure.D + ' device'),
                         'zigbee': (660, 'network thread', 'zigbee ' + figure.D + ' phoscon_zbstack'),
                         'dev': (890, 'the device', 'over the air')}, f.top + 8, head_w=190)

    seq.label('A REQUEST OF COMMANDS, FROM REST', x=150)
    seq.skip(10)
    seq.msg('user', 'core', 'POST …/commands')
    seq.msg('core', 'user', 'success: request id', 'answered at once, nothing sent yet', back=True)
    seq.msg('core', 'zigbee', 'data request, tag', 'the tag: device, sender and step')
    seq.msg('zigbee', 'dev', 'ZCL command')
    seq.msg('zigbee', 'core', 'confirm, same tag', 'sent or not: the next send may go', back=True)
    seq.msg('dev', 'zigbee', 'Report Attributes', back=True)
    seq.msg('zigbee', 'core', 'indication', 'its DDF sets the item: target met', back=True, amber=True)
    seq.msg('core', 'user', 'handled event, request id', 'on the requests WebSocket', back=True)

    seq.skip(20)
    seq.label('A SENDER WAITING FOR A REPLY', x=150)
    seq.skip(10)
    seq.msg('core', 'zigbee', 'data request, tag')
    seq.msg('zigbee', 'dev', 'Read Attributes, seq m')
    seq.msg('dev', 'zigbee', 'its response, seq m', back=True)
    seq.msg('zigbee', 'core', 'indication', 'found by device, cluster and seq m', back=True, amber=True)
    seq.msg('zigbee', 'core', 'confirm, same tag', 'it may come after the reply', back=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'sent'), ('back', 'an answer'),
                             ('now', 'the answer the sender waits for')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-answers', build, paths=PATHS, symbols=SYMBOLS))
