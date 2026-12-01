#!/usr/bin/env python3
"""A request's way out and back, with and without an APS acknowledgement: what a good confirm means.

    python3 diagrams/aps-ack.py          # images/aps-ack.png
Brief: aps-ack.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/net/net.c', 'src/net/net_types.h', 'src/device/device.c', 'src/device/item_read.c']
SYMBOLS = ['NET_TX_OPTION_ACK', 'NET_M_DATA_REQUEST', 'NET_M_DATA_CONFIRM', 'NET_CONFIRM_SUCCESS',
           'NET_M_DATA_INDICATION']


def build():
    f = figure.Fig(W, 1100, 'WHAT A GOOD CONFIRM MEANS',
                   'with an APS acknowledgement, that the device has the frame; without one, only that it left')
    seq = figure.Seq(f, {'snd': (220, 'a sender', 'core thread'),
                         'net': (470, 'net', 'network thread'),
                         'stk': (720, 'the stack', 'and the RCP'),
                         'dev': (965, 'the device', None)}, f.top + 8, head_w=150)
    seq = motion.Replay(seq)

    seq.label('ACKNOWLEDGED')
    seq.msg('snd', 'net', 'data request', 'interview, binding, writes, OTA')
    seq.msg('net', 'stk', 'APS request', 'net\'s own tag')
    seq.msg('stk', 'dev', 'the frame')
    seq.msg('dev', 'stk', 'APS ack', back=True)
    seq.msg('stk', 'net', 'delivered', back=True)
    seq.msg('net', 'snd', 'confirm: success', 'the device has it', back=True, amber=True)
    seq.msg('dev', 'snd', 'the answer, if one is due', 'up like any other frame', back=True)
    seq.skip(18)
    seq.label('NOT ACKNOWLEDGED')
    seq.msg('snd', 'net', 'data request', 'item reads, commands')
    seq.msg('net', 'stk', 'APS request')
    seq.msg('stk', 'dev', 'the frame')
    seq.msg('stk', 'net', 'sent', back=True)
    seq.msg('net', 'snd', 'confirm: success', 'it left, nothing more', back=True)
    seq.msg('dev', 'snd', 'the answer', 'the only sign it arrived', back=True, amber=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request, a frame'), ('back', 'a confirm, an answer'),
                             ('now', 'what tells the sender the device has it')])
    m = motion.Motion(f, 'aps-ack', period=17)
    seq.play(m, step=1.15)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-ack', build, paths=PATHS, symbols=SYMBOLS))
