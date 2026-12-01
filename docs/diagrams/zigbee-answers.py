#!/usr/bin/env python3
"""How answers find what was sent: a REST request of a command, end to end.

    python3 diagrams/answers.py --root <deconz-2026-p4>    # images/answers.png
Brief: answers.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

PATHS = ['src/rest/rest_devices_api.c', 'src/rest/rest_actor.c', 'src/device/device_tag.h',
         'src/device/device_request.c', 'src/device/device_parse.c', 'src/net/net_flow.c']
SYMBOLS = ['DeviceTag_Make', 'DEVICE_EVENT_REQUEST_HANDLED', 'NET_M_DATA_CONFIRM', 'DeviceRequest_Heard',
           'DeviceRequest_Answer', 'DeviceRead_Answer']


def build():
    f = figure.Fig(1000, 1000, 'ANSWERS',
                   'the confirm comes by its tag, a reply by its device and number, the result by its request id')
    seq = figure.Seq(f, {'user': (130, 'REST client', 'over HTTP'),
                         'core': (400, 'core thread', 'rest ' + figure.D + ' device'),
                         'net': (660, 'network thread', 'net ' + figure.D + ' phoscon_zbstack'),
                         'dev': (890, 'the device', 'over the air')}, f.top + 8, head_w=190)
    seq = motion.Replay(seq)

    seq.label('A REQUEST OF COMMANDS, FROM REST', x=150)
    seq.skip(10)
    seq.msg('user', 'core', 'POST …/commands')
    seq.msg('core', 'user', 'success: request id', 'answered at once, nothing sent yet', back=True)
    seq.msg('core', 'net', 'data request, tag', 'the tag: device, sender and step')
    seq.msg('net', 'dev', 'ZCL command')
    seq.msg('net', 'core', 'confirm, same tag', 'sent or not: the next send may go', back=True)
    seq.msg('dev', 'net', 'Report Attributes', back=True)
    seq.msg('net', 'core', 'indication', 'its DDF sets the item: target met', back=True, amber=True)
    seq.msg('core', 'user', 'handled event, request id', 'on the requests WebSocket', back=True)

    seq.skip(20)
    seq.label('A SENDER WAITING FOR A REPLY', x=150)
    seq.skip(10)
    seq.msg('core', 'net', 'data request, tag')
    seq.msg('net', 'dev', 'Read Attributes, seq m')
    seq.msg('dev', 'net', 'its response, seq m', back=True)
    seq.msg('net', 'core', 'indication', 'found by device, cluster and seq m', back=True, amber=True)
    seq.msg('net', 'core', 'confirm, same tag', 'it may come after the reply', back=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'sent'), ('back', 'an answer'),
                             ('now', 'the answer the sender waits for')])
    m = motion.Motion(f, 'zigbee-answers', period=17)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-answers', build, paths=PATHS, symbols=SYMBOLS))
