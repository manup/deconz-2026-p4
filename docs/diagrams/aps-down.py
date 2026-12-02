#!/usr/bin/env python3
"""What the network does with requests in each of its states: only an up network sends;
otherwise it holds them, or confirms them at once. The deadline is read from the code.

    python3 diagrams/aps-down.py --root <deconz-2026-p4>    # images/aps-down.png
Brief: aps-down.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = figure.PAGE
BW, BH = 290, 64
XA = MX                          # coming up
XB = (W - BW) / 2.0              # up
XC = W - MX - BW                 # lost

PATHS = ['src/net/net.c', 'src/net/net_flow.h', 'src/net/net_types.h', 'src/net/net_actor.c', 'src/device/device.c']
SYMBOLS = ['NET_REQUEST_TIMEOUT_MS', 'NET_STATE_SCANNING', 'NET_STATE_STARTING', 'NET_STATE_UP',
           'NET_STATE_LOST', 'NET_STATE_FAILED', 'NET_STATE_STOPPED', 'NET_CONFIRM_NOT_UP',
           'NET_CONFIRM_STOPPED', 'NET_CONFIRM_TIMEOUT', 'NET_CONFIRM_HELD', 'NET_HELD_TIMEOUT_MS']


def const(rel, name):
    with open(os.path.join(figure.ROOT, rel)) as f:
        m = re.search(r'#define\s+%s\s+(\d+)u?\b' % name, f.read())
    if not m:
        raise SystemExit('aps-down: %s has no #define %s' % (rel, name))
    return int(m.group(1))


def state(f, x, y, name, lines, kind='blk'):
    box, tn, ts = figure.KIND[kind]
    f.rect(x, y, BW, BH, box)
    f.text(x + 12, y + 22, name, tn)
    for i, ln in enumerate(lines):
        f.fits(ln, ts, BW - 24, 'the state %r' % name)
        f.text(x + 12, y + 40 + 15 * i, ln, ts)


def build():
    timeout = const('src/net/net_flow.h', 'NET_REQUEST_TIMEOUT_MS') // 1000
    held = const('src/net/net_types.h', 'NET_HELD_TIMEOUT_MS') // 1000

    f = figure.Fig(W, 520, 'REQUESTS WHILE THE NETWORK IS DOWN',
                   'only an up network sends; a network on its way up or back holds what it takes')
    y1 = f.top + 30
    y2 = y1 + BH + 120

    state(f, XA, y1, 'coming up', ['takes requests and holds them'])
    state(f, XB, y1, 'up', ['takes requests, and sends them', 'as the stack has room'], 'amb')
    state(f, XC, y1, 'lost', ['the radio is away: takes requests', 'and holds them until it is back'])
    state(f, XA, y2, 'start failed', ['confirms what it held "not up"', 'a new request: "not up", at once'])
    state(f, XB, y2, 'stopped', ['confirms what it held "stopped"', 'a new request: "not up", at once'])

    a = y1 + BH / 2.0
    f.arrow([(XA + BW + 1, a), (XB - 2, a)])
    f.text((XA + BW + XB) / 2.0, a - 8, 'formed, or', 'f-sub', 'middle')
    f.text((XA + BW + XB) / 2.0, a + 16, 'back as kept', 'f-sub', 'middle')
    f.arrow([(XB + BW + 1, a - 10), (XC - 2, a - 10)])
    f.text((XB + BW + XC) / 2.0, a - 18, 'radio lost', 'f-sub', 'middle')
    f.arrow([(XC - 1, a + 10), (XB + BW + 2, a + 10)])
    f.text((XB + BW + XC) / 2.0, a + 26, 'back', 'f-sub', 'middle')

    # down: a failed start, and a stop from any running state
    f.arrow([(XA + 60, y1 + BH + 1), (XA + 60, y2 - 2)])
    f.text(XA + 60 + S2, y2 - 40, 'fails', 'f-sub')
    ys = y1 + BH + 44
    f.line([(XA + BW - 60, y1 + BH + 1), (XA + BW - 60, ys)], 'f-out')
    f.line([(XC + 60, y1 + BH + 1), (XC + 60, ys)], 'f-out')
    f.line([(XA + BW - 60, ys), (XC + 60, ys)], 'f-out')
    f.line([(XB + BW / 2.0, y1 + BH + 1), (XB + BW / 2.0, y2 - 2)], 'f-out', 'ink')
    f.text(XB + BW / 2.0 + S2, ys - 8, 'stop', 'f-sub')

    yn = y2 + BH + 30
    f.block(XA, yn, W - 2 * MX, 40,
            'held %d s from taken, without an outcome: confirmed "timed out"; held %d s for a save: "held"'
            % (timeout, held), None, 'gap')

    ly = f.legend(yn + 40 + 36, [('amb', 'the one state that sends'), ('blk', 'a state'),
                                 ('gap', 'wherever a request is held'), ('out', 'a change of state')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-down', build, paths=PATHS, symbols=SYMBOLS))
