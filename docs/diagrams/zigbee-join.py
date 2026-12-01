#!/usr/bin/env python3
"""What a join sets going: the announcement, the interview, the binding round, then reports.

    python3 diagrams/zigbee-join.py          # images/zigbee-join.png
Brief: zigbee-join.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/net/net.c', 'src/device/device.c', 'src/device/device_interview.c', 'src/device/interview.h',
         'src/device/bind_round.h', 'src/device/device_bind.c']
SYMBOLS = ['NET_M_JOINED', 'INTERVIEW_NODE_DESC', 'INTERVIEW_ACTIVE_EP', 'INTERVIEW_SIMPLE_DESC', 'INTERVIEW_BASIC',
           'INTERVIEW_DONE', 'BIND_ROUND_READ_TABLE', 'BIND_ROUND_CREATE', 'BIND_ROUND_READ_CONFIG',
           'BIND_ROUND_CONFIGURE']


def build():
    f = figure.Fig(W, 1300, 'A DEVICE JOINS',
                   'its announcement starts the interview; a DDF matched starts the binding round; then it reports')
    seq = figure.Seq(f, {'dev': (140, 'device layer', 'core thread'),
                         'net': (420, 'net', 'network thread'),
                         'stk': (680, 'phoscon_zbstack', 'and the RCP'),
                         'zb': (940, 'the device', 'a new sensor')}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)

    seq.msg('zb', 'stk', 'joins', 'the stack lets it in, sends the key')
    seq.msg('zb', 'stk', 'Device_annce')
    seq.msg('stk', 'net', 'joined', back=True)
    seq.msg('net', 'dev', 'NET_M_JOINED', back=True)
    seq.self_msg('dev', 'added; the interview starts')
    seq.skip(6)
    seq.label('THE INTERVIEW', x=156)
    seq.skip(4)
    for q, r, sub in [('Node_Desc_req', 'Node_Desc_rsp', None), ('Active_EP_req', 'Active_EP_rsp', None),
                      ('Simple_Desc_req', 'Simple_Desc_rsp', 'for each endpoint'),
                      ('Read Attributes', 'its response', 'Basic: manufacturer, model')]:
        seq.msg('dev', 'zb', q, sub)
        seq.msg('zb', 'dev', r, back=True)
    seq.self_msg('dev', 'a DDF matched', 'its sub-devices made')
    seq.skip(6)
    seq.label('THE BINDING ROUND', x=156)
    seq.skip(4)
    seq.msg('dev', 'zb', 'Mgmt_Bind_req', 'its binding table, page by page')
    seq.msg('zb', 'dev', 'Mgmt_Bind_rsp', back=True)
    seq.msg('dev', 'zb', 'Bind_req', 'each binding the DDF asks for that the table lacks')
    seq.msg('zb', 'dev', 'Bind_rsp', back=True)
    seq.msg('dev', 'zb', 'Read Reporting Configuration', 'its reports, read back')
    seq.msg('zb', 'dev', 'its response', back=True)
    seq.msg('dev', 'zb', 'Configure Reporting', 'each report not as the DDF has it')
    seq.msg('zb', 'dev', 'its response', back=True)
    seq.msg('zb', 'dev', 'Report Attributes', 'from now on, by itself', back=True, amber=True)
    end = seq.end()

    f.text(figure.MX, end + 24, 'every frame between the device layer and the device crosses net and the stack, '
           'as Sending and Receiving show', 'f-sub')
    ly = f.legend(end + 58, [('out', 'a request, an announcement'), ('back', 'an answer, a report'),
                             ('now', 'what the round is for')])
    m = motion.Motion(f, 'zigbee-join', period=26)
    seq.play(m, step=1.0)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-join', build, paths=PATHS, symbols=SYMBOLS))
