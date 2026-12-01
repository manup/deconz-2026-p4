#!/usr/bin/env python3
"""Which WebSocket gets which events: the requests' stream its handled events alone; deCONZ v2's
stream its changes, and p4's own kinds only where a client asked for them.

    python3 diagrams/rest-streams.py          # images/rest-streams.png
Brief: rest-streams.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
LW = 340                  # the sockets' column
XC, CW = MX + LW + 24, 162
RH, RG = 50, 10

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_socket.h', 'src/rest/rest_aps.h', 'src/rest/rest_graphics_api.h']
SYMBOLS = ['REST_STREAM_LEGACY', 'REST_DEVICES_STREAM_REQUESTS', 'REST_SOCKET_APS', 'REST_SOCKET_GRAPHICS',
           'HTTP_MSG_EVENT_QUEUED', 'HTTP_MSG_EVENT_DROPPABLE']

COLS = [('handled', "a request's end"), ('changes', 'changed, added, deleted'),
        ('APS', 'droppable, 20 a second'), ('graphics', 'a file put or removed')]
# (socket, sub, cells): 1 gets, 2 gets as p4's own kind, 0 never
ROWS = [('…/devices/requests', 'a socket of the requests\' stream', (1, 0, 0, 0)),
        ('any other path', "deCONZ v2's stream, no API key asked", (0, 1, 0, 0)),
        ('the same, {"aps": true}', 'the web app\'s map asks it', (0, 1, 2, 0)),
        ('the same, {"graphics": true}', 'false turns a kind off again', (0, 1, 0, 2))]


def build():
    f = figure.Fig(W, 460, 'WHICH SOCKET GETS WHICH EVENTS',
                   'p4\'s own kinds go only to a socket that asked for them: a deCONZ v2 client never sees one')
    y0 = f.top + 16
    f.text(MX, y0 + 10, 'a WebSocket on', 'f-cap')
    for k, (name, sub) in enumerate(COLS):
        x = XC + k * CW
        f.fits(name, 'f-lab', CW - 8, 'the column')
        f.text(x, y0 + 4, name, 'f-lab')
        f.text(x, y0 + 20, sub, 'f-sub')
    yr = y0 + 40
    for i, (name, sub, cells) in enumerate(ROWS):
        y = yr + i * (RH + RG)
        f.block(MX, y, LW, RH, name, sub, 'tag')
        for k, c in enumerate(cells):
            x = XC + k * CW + 2
            cls = {0: 'f-none', 1: 'f-pass', 2: 'f-amb'}[c]
            f.rect(x, y + RH / 2.0 - 9, 18, 18, cls, rx=3)
            f.text(x + 26, y + RH / 2.0 + 4, {0: 'never', 1: 'every one', 2: 'as asked'}[c],
                   'f-sub' if c == 0 else 'f-msg')
    yb = yr + len(ROWS) * (RH + RG)

    ly = f.legend(yb + 30, [('pass', 'gets every one, queued'), ('amb', "p4's own kind, once asked"),
                            ('none', 'never')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-streams', build, paths=PATHS, symbols=SYMBOLS))
