#!/usr/bin/env python3
"""WebSocket events: one place lent at a time, then queued to every socket, kept as the latest,
or queued as droppable to the sockets that asked.

    python3 diagrams/http-events.py --root <deconz-2026-p4>    # images/http-events.png
Brief: http-events.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

HX, HW = MX, 130                # the handler
PX, PW = 254, 170               # the place lent
KX, KW = 470, 190               # the two kinds
SX = 704                        # the sockets
CX = SX + 82                    # their cells
W = 1100
BH = 52
CH = 30                         # a cell's height
CG = 14                         # between two sockets of a kind

PATHS = ['src/http/http_actor.c', 'src/http/http_events.c', 'src/rest/rest_actor.c',
         'src/webapp/stats_actor.c']
SYMBOLS = ['HTTP_M_EVENT_READY', 'HTTP_M_EVENT', 'HTTP_MSG_EVENT_QUEUED', 'HTTP_MSG_EVENT_LATEST',
           'HTTP_MSG_EVENT_DROPPABLE', 'HTTP_M_SOCKET_KINDS', 'HTTP_WS_CLOSE_POLICY']


def cells(f, x, y, names, w=40, kind='blk'):
    for n in names:
        f.block(x, y, w, CH, n, None, kind, center=True)
        x += w + 4
    return x


def build():
    f = figure.Fig(W, 760, 'EVENTS TO THE WEBSOCKETS',
                   'one place lent at a time; a queued event must reach every socket, a latest one '
                   'replaces the last, a droppable one goes where asked')
    rq = f.top + 44                     # the queued row: two sockets
    rl = rq + 2 * CH + CG + 70          # the latest row
    kh = 2 * CH + CG
    rd = rl + kh + 70                   # the droppable row

    # the handler, across every row
    f.block(HX, rq, HW, rd + kh - rq, 'handler', 'on the core thread', 'tag', center=True)

    # the place lent, between the rows
    py = (rq + rl + kh) / 2.0 - BH / 2.0
    f.block(PX, py, PW, BH, 'the place lent', 'the next once this is in')
    y = py + 14
    f.arrow([(PX - 2, y), (HX + HW + 2, y)])
    f.text((HX + HW + PX) / 2.0, y - 7, 'send the next', 'f-sub', 'middle')
    y = py + BH - 10
    f.arrow([(HX + HW + 2, y), (PX - 2, y)])
    f.text((HX + HW + PX) / 2.0, y + 16, 'the event', 'f-sub', 'middle')

    # the two kinds
    f.text(KX, rq - 14, "THE REST API'S EVENTS", 'f-cap')
    f.block(KX, rq, KW, kh, 'queued', 'each socket gets every one', 'amb')
    f.text(KX, rl - 14, "THE WEB APP'S SNAPSHOT", 'f-cap')
    f.block(KX, rl, KW, kh, 'latest', 'a newer one replaces the last', 'amb')
    mx = (PX + PW + KX) / 2.0
    f.line([(PX + PW + 2, py + BH / 2.0), (mx, py + BH / 2.0)], 'f-out')
    f.arrow([(mx, py + BH / 2.0), (mx, rq + kh / 2.0), (KX - 2, rq + kh / 2.0)])
    f.arrow([(mx, py + BH / 2.0), (mx, rl + kh / 2.0), (KX - 2, rl + kh / 2.0)])
    f.text(KX, rd - 14, "THE MAP'S APS EVENTS", 'f-cap')
    f.block(KX, rd, KW, kh, 'droppable', 'to the sockets that asked', 'amb')
    f.arrow([(mx, rl + kh / 2.0), (mx, rd + kh / 2.0), (KX - 2, rd + kh / 2.0)])

    # queued: each socket's own queue
    f.text(SX, rq - 14, 'oldest first', 'f-sub')
    for i, (name, evs, end, cls) in enumerate((
            ('socket A', ['e7', 'e8', 'e9'], 'sent in order', 'f-sub'),
            ('socket B', ['e1', 'e2', '…', 'e9'], 'full: closed', 'f-err'))):
        y = rq + i * (CH + CG)
        f.arrow([(KX + KW + 2, y + CH / 2.0), (SX - 6, y + CH / 2.0)])
        f.text(SX, y + CH / 2.0 + 4, name, 'f-lab')
        x = cells(f, CX, y, evs)
        f.text(x + S2, y + CH / 2.0 + 4, end, cls)

    # latest: the one being sent, and the newest waiting
    f.text(SX, rl - 14, 'sending, then waiting', 'f-sub')
    y = rl
    f.arrow([(KX + KW + 2, y + CH / 2.0), (SX - 6, y + CH / 2.0)])
    f.text(SX, y + CH / 2.0 + 4, 'socket A', 'f-lab')
    x = cells(f, CX, y, ['s9'], w=60)
    f.text(x + S2, y + CH / 2.0 + 4, 'keeps up', 'f-sub')
    y = rl + CH + CG
    f.arrow([(KX + KW + 2, y + CH / 2.0), (SX - 6, y + CH / 2.0)])
    f.text(SX, y + CH / 2.0 + 4, 'socket B', 'f-lab')
    x = cells(f, CX, y, ['s6', 's9'], w=60)
    f.text(x + S2, y + CH / 2.0 - 3, 's9 replaced s7, then s8:', 'f-sub')
    f.text(x + S2, y + CH / 2.0 + 11, 'a slow socket skips ahead', 'f-sub')

    # droppable: only a socket that asked, its queue kept to half
    f.text(SX, rd - 14, 'its client sent {"aps": true}', 'f-sub')
    y = rd
    f.arrow([(KX + KW + 2, y + CH / 2.0), (SX - 6, y + CH / 2.0)])
    f.text(SX, y + CH / 2.0 + 4, 'socket A', 'f-lab')
    x = cells(f, CX, y, ['a8', 'a9'])
    f.text(x + S2, y + CH / 2.0 + 4, 'half full: the next dropped, never closed', 'f-sub')
    y = rd + CH + CG
    f.line([(KX + KW + 2, y + CH / 2.0), (SX - 6, y + CH / 2.0)], 'f-rule')
    f.text(SX, y + CH / 2.0 + 4, 'socket B', 'f-lab')
    f.text(CX, y + CH / 2.0 + 4, 'did not ask: none', 'f-sub')

    ly = f.legend(rd + kh + 50, [('amb', 'the three kinds of event'), ('blk', 'an event a socket holds'),
                                  ('tag', 'outside the module'), ('out', 'a message or a copy')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('http-events', build, paths=PATHS, symbols=SYMBOLS))
