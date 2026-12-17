#!/usr/bin/env python3
"""Network 0's start and stop: who hears what, and in which order.

    python3 diagrams/net-start.py          # images/net-start.png
Brief: net-start.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/zigbee/zigbee_actor.c', 'src/zigbee/zigbee_db_sync.c', 'src/zigbee/zigbee.c', 'src/store/store.h']
SYMBOLS = ['LIFECYCLE_M_START', 'LIFECYCLE_M_STOP', 'LIFECYCLE_STARTED', 'LIFECYCLE_STOPPED',
           'ZigbeeDbSync_Load', 'ZigbeeDbSync_SaveSoon', 'ZigbeeDbSync_SaveFinal', 'Zigbee_Start', 'Zigbee_Stop',
           'ZIGBEE_M_STATE', 'ZIGBEE_CONFIRM_STOPPED', 'ZIGBEE_STATE_UP', 'ZIGBEE_STATE_STOPPED']


def build():
    f = figure.Fig(W, 1300, 'START AND STOP OF NETWORK 0',
                   'the model hears every state first; the supervisor hears only what answers its command')
    seq = figure.Seq(f, {'sup': (110, 'supervisor', 'core thread'),
                         'model': (320, 'model', 'core thread'),
                         'actor': (560, 'zigbee_actor', 'network thread'),
                         'zigbee': (780, 'zigbee', 'and the stack'),
                         'store': (970, 'store', 'zll.db')}, f.top + 8, head_w=150)

    seq.msg('sup', 'actor', 'START')
    seq.msg('actor', 'store', 'load job', 'the kept network, if any')
    seq.msg('store', 'actor', 'job done', 'kept: it comes back', back=True)
    seq.msg('actor', 'zigbee', 'Zigbee_Start', 'the RCP comes up')
    seq.msg('zigbee', 'actor', 'state: up', back=True)
    seq.msg('actor', 'model', 'state: up', 'first the model', back=True)
    seq.msg('actor', 'sup', 'STARTED', 'then the supervisor', back=True, amber=True)
    seq.self_msg('actor', 'saved at the next tick')

    y0 = seq.y
    seq.skip(26)
    seq.msg('actor', 'store', 'save job', 'when one is due')
    seq.msg('store', 'actor', 'job done', back=True)
    seq.frame('actor', 'store', y0, 'WHILE UP', pad=84)

    seq.skip(8)
    seq.msg('sup', 'actor', 'STOP')
    seq.msg('actor', 'store', 'last save', 'the network as it is')
    seq.msg('store', 'actor', 'job done', back=True)
    seq.msg('actor', 'zigbee', 'Zigbee_Stop', 'what is outstanding: STOPPED')
    seq.msg('zigbee', 'actor', 'state: stopped', back=True)
    seq.msg('actor', 'model', 'state: stopped', 'first the model', back=True)
    seq.msg('actor', 'sup', 'STOPPED', 'the process may end now', back=True, amber=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a command or a call'), ('back', 'an answer or a report'),
                             ('now', 'what the supervisor waits for'), ('alt', 'repeated while up')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-start', build, paths=PATHS, symbols=SYMBOLS))
