#!/usr/bin/env python3
"""A sleeping device's frames: sent when it is heard, held at the coordinator until it polls.

    python3 diagrams/zigbee-poll.py          # images/zigbee-poll.png
Brief: zigbee-poll.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/net/net.c', 'src/net/net_types.h', 'src/device/device.c', 'src/core/core_actor.c']
SYMBOLS = ['NET_M_POLLED', 'Device_OnPolled', 'NetPolled', 'NET_M_DATA_REQUEST']


def build():
    f = figure.Fig(W, 900, 'A SLEEPER IS SENT TO',
                   'nothing goes to it until it is heard; its frame then waits at the coordinator for its next poll')
    seq = figure.Seq(f, {'dev': (140, 'device layer', 'core thread'),
                         'net': (420, 'net', 'network thread'),
                         'stk': (680, 'phoscon_zbstack', 'its parent'),
                         'zb': (940, 'a sleeper', 'its radio off')}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)

    seq.self_msg('dev', 'an item read is due: it waits')
    seq.msg('zb', 'stk', 'poll', 'it wakes, asks for frames')
    seq.msg('stk', 'net', 'child poll', back=True)
    seq.msg('net', 'dev', 'NET_M_POLLED', 'it listens now', back=True, amber=True)
    seq.self_msg('dev', 'what waits for it is sent', 'reads, a request, the binding round')
    seq.msg('dev', 'net', 'data request')
    seq.msg('net', 'stk', 'APS request')
    seq.self_msg('stk', 'held for the child')
    seq.msg('zb', 'stk', 'poll', 'soon after')
    seq.msg('stk', 'zb', 'the frame', 'the poll\'s answer')
    seq.msg('zb', 'dev', 'the answer', 'up like any frame', back=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request, a poll'), ('back', 'a report up, an answer'),
                             ('now', 'when the device layer may send')])
    m = motion.Motion(f, 'zigbee-poll', period=14)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-poll', build, paths=PATHS, symbols=SYMBOLS))
