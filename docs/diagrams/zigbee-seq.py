#!/usr/bin/env python3
"""One ZCL sequence counter for every sender, so each answer finds its own.

    python3 diagrams/zigbee-seq.py          # images/zigbee-seq.png
Brief: zigbee-seq.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/device/device.c', 'src/zcl_server/zcl_server.h', 'src/core/core_actor.c', 'src/core/core.c']
SYMBOLS = ['Apsde_NextZclSequence', 'ZclServerSink']


def build():
    f = figure.Fig(W, 700, 'THE ZCL SEQUENCE COUNTER',
                   'every ZCL frame takes the next number of apsde\'s counter, so two answers from one device never mix')
    seq = figure.Seq(f, {'ctr': (120, 'the counter', 'apsde\'s ZCL one'),
                         'rd': (360, 'item read', None),
                         'rq': (600, 'a request', 'its commands'),
                         'zb': (900, 'one light', None)}, f.top + 8, head_w=170)

    seq.msg('ctr', 'rd', '41')
    seq.msg('rd', 'zb', 'Read Attributes  seq 41', 'on/off, brightness')
    seq.msg('ctr', 'rq', '42')
    seq.msg('rq', 'zb', 'Move to Level  seq 42')
    seq.msg('zb', 'rq', 'Default Response  seq 42', 'found by its number', back=True, amber=True)
    seq.msg('zb', 'rd', 'Read Attributes Response  seq 41', 'found by its number', back=True, amber=True)
    end = seq.end()

    f.text(MX, end + 26, 'the interview, the binding round, group and zcl_server take theirs from it too, ZDP '
           'frames from a counter of their own; a Default Response repeats the frame\'s', 'f-sub')
    ly = f.legend(end + 60, [('out', 'a number taken, a frame'), ('back', 'an answer'),
                             ('now', 'an answer matched to its sender')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-seq', build, paths=PATHS, symbols=SYMBOLS))
