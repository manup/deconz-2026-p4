#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""How a snapshot is gathered and reaches the page. The brief is webapp-snapshot.brief.md.

    python3 diagrams/webapp-snapshot.py          # images/webapp-snapshot.png
    python3 diagrams/webapp-snapshot.py --check
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import D, S4  # noqa: E402

PATHS = ['src/webapp/stats_actor.c', 'src/webapp/stats_json.c', 'src/runtime/stats.h',
         'src/http/http_msg.h', 'webapp/js/live.js']
SYMBOLS = ['Stats_Ask', 'HttpMsg_PutEvent']


def build():
    f = figure.Fig(1060, 1100, 'A SNAPSHOT',
                   'gathered only when someone waits for one; each thread reports its own numbers')
    seq = figure.Seq(f, {'page': (130, 'page', 'live, in the browser'),
                         'http': (400, 'http actor', 'io thread'),
                         'stats': (680, 'stats actor', 'core thread'),
                         'own': (930, 'other owners', 'store ' + D + ' network 0')},
                     f.top + 8, head_w=180)
    seq = motion.Replay(seq)

    seq.msg('page', 'http', 'WebSocket on /stats', 'the stats actor takes it')
    y0 = seq.y
    seq.skip(22)
    seq.msg('http', 'stats', 'a place for the next frame', 'lent while a socket is open')
    seq.self_msg('stats', 'waits until one is due', 'paced from the last frame')
    seq.msg('stats', 'own', 'asks for a report', 'the http actor is asked too')
    seq.msg('own', 'stats', 'its report', 'a copy, made on its own thread', back=True, amber=True)
    seq.note('stats', 'own', 'one too late: its last report goes in, marked not answered', pad=60)
    seq.self_msg('stats', 'reads what core owns', 'model ' + D + ' DDFs ' + D + ' atoms ' + D + ' runtime')
    seq.self_msg('stats', 'writes the snapshot', 'JSON, kept in the http store')
    seq.msg('stats', 'http', 'the snapshot', 'the latest: it replaces the one before')
    seq.msg('http', 'page', 'a frame: the snapshot', 'a slow socket skips to the newest', back=True)
    seq.frame('page', 'own', y0, 'WHILE A SOCKET IS OPEN, AGAIN AND AGAIN', pad=100)

    y1 = seq.y
    seq.skip(22)
    seq.msg('page', 'http', 'GET /stats', 'only when the socket will not open')
    seq.msg('http', 'stats', 'the request', 'joins a round under way, or starts one')
    seq.msg('stats', 'http', 'the answer', 'the same snapshot', back=True)
    seq.msg('http', 'page', '200, the snapshot', back=True)
    seq.frame('page', 'own', y1, 'OR, POLLED', pad=100)

    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a message'), ('back', 'an answer'),
                             ('now', 'each owner reports itself'),
                             ('alt', 'when it happens')])
    m = motion.Motion(f, 'webapp-snapshot', period=16)
    seq.play(m)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('webapp-snapshot', build, paths=PATHS, symbols=SYMBOLS))
