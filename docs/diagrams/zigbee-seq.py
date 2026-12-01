#!/usr/bin/env python3
"""One ZCL sequence counter for every sender, so each answer finds its own.

    python3 diagrams/zigbee-seq.py          # images/zigbee-seq.png
Brief: zigbee-seq.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072

PATHS = ['src/device/device.c', 'src/zcl_server/zcl_server.h', 'src/core/core_actor.c']
SYMBOLS = ['Device_NextSequence', 'ZclServerSink']


def build():
    f = figure.Fig(W, 700, 'ONE SEQUENCE COUNTER',
                   'every ZCL frame p4 starts takes the next number, so two answers from one device never mix')
    seq = figure.Seq(f, {'ctr': (120, 'the counter', 'the device layer\'s'),
                         'rd': (360, 'item read', None),
                         'rq': (600, 'a request', 'its commands'),
                         'zb': (900, 'one light', None)}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)

    seq.msg('ctr', 'rd', '41')
    seq.msg('rd', 'zb', 'Read Attributes  seq 41', 'on/off, brightness')
    seq.msg('ctr', 'rq', '42')
    seq.msg('rq', 'zb', 'Move to Level  seq 42')
    seq.msg('zb', 'rq', 'Default Response  seq 42', 'found by its number', back=True, amber=True)
    seq.msg('zb', 'rd', 'Read Attributes Response  seq 41', 'found by its number', back=True, amber=True)
    end = seq.end()

    f.text(MX, end + 26, 'zcl_server\'s own frames take theirs from the same counter, through its sink; a Default '
           'Response repeats the frame\'s', 'f-sub')
    ly = f.legend(end + 60, [('out', 'a number taken, a frame'), ('back', 'an answer'),
                             ('now', 'an answer matched to its sender')])
    m = motion.Motion(f, 'zigbee-seq', period=9)
    seq.play(m, step=1.2)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-seq', build, paths=PATHS, symbols=SYMBOLS))
