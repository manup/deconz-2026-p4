#!/usr/bin/env python3
"""The logic stays pure: the same Core driven by the core actor in the process and by a unit
suite, through the same calls, a time set on it and a sink.

    python3 diagrams/arch-pure.py          # images/arch-pure.png
Brief: arch-pure.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/core/core_actor.c', 'src/core/core.c', 'src/core/core.h', 'test/unit/core_test.c']
SYMBOLS = ['Core_OnIndication', 'Core_Turn', 'Core_SetClock', 'CoreSink', 'Pl_MonotonicMs', 'ZIGBEE_M_APS_DATA_REQUEST']

CW = (W - 2 * MX - 60) / 2.0
BH = 54


def side(f, x, title, sub, driver, dsub, clock, csub, sink, ssub, kind):
    f.group(x, f.top + 20, CW, title, sub)
    y = f.top + 44
    f.block(x, y, CW, BH, driver, dsub, kind)
    f.block(x, y + BH + 16, CW / 2.0 - 8, BH, clock, csub, 'tag')
    ly = y + 2 * BH + 90
    f.block(x, ly, CW, BH + 20, 'Core: model, device layer, behaviours',
            'the same code: calls in, a sink out, no thread, no clock', 'amb')
    cx = x + CW * 0.25
    f.arrow([(x + CW * 0.64, y + BH + 1), (x + CW * 0.64, ly - 2)])
    f.text(x + CW * 0.64 + S2, y + BH + 30, 'Core_OnIndication', 'f-msg')
    f.text(x + CW * 0.64 + S2, y + BH + 46, 'Core_Turn', 'f-sub')
    f.arrow([(cx, y + 2 * BH + 17), (cx, ly - 2)])
    f.text(cx + S2, y + 2 * BH + 46, 'Core_SetClock', 'f-msg')
    sy = ly + BH + 20 + 50
    f.block(x, sy, CW, BH, sink, ssub, 'tag')
    f.arrow([(x + CW / 2.0, ly + BH + 21), (x + CW / 2.0, sy - 2)], back=True)
    f.text(x + CW / 2.0 + S2, ly + BH + 44, 'CoreSink: requests, jobs, events', 'f-sub')
    return sy + BH


def build():
    f = figure.Fig(W, 600, 'THE LOGIC STAYS PURE',
                   'the core cannot tell an actor from a test: both call it, set the time on it and take what '
                   'its sink gets')
    b1 = side(f, MX, 'in the process', 'the core thread', 'core actor', 'a message from its queue',
              'Pl_MonotonicMs', 'both clocks read once per message', 'messages out',
              'ZIGBEE_M_APS_DATA_REQUEST to network 0', 'blk')
    b2 = side(f, MX + CW + 60, 'in a unit suite', 'no thread at all', 'the test', 'a frame it made up',
              'its own time', 'moved on by hand', 'the test\'s sink', 'what was asked, to check', 'blk')
    ly = f.legend(max(b1, b2) + 36, [('amb', 'the same Core on both sides'), ('blk', 'who drives them'),
                                     ('tag', 'what they are given and give back'), ('out', 'a call'),
                                     ('back', 'through the sink')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('arch-pure', build, paths=PATHS, symbols=SYMBOLS))
