#!/usr/bin/env python3
"""A body that goes to a file: its head held for the handler, the body streamed to the file once
taken, or the refusal written and the rest of the body drained before the connection closes.

    python3 diagrams/http-held.py          # images/http-held.png
Brief: http-held.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
R1, R2 = 176, 356
X = {'head': 120, 'held': 375, 'stream': 640, 'waiting': 910, 'writing': 375, 'drain': 640, 'closed': 910}

PATHS = ['src/http/http_conn.c', 'src/http/http_conn.h', 'src/http/http_actor.c', 'src/http/http_msg.h']
SYMBOLS = ['HTTP_CONN_HELD', 'HTTP_CONN_STREAM', 'HTTP_CONN_DRAIN', 'HTTP_CONN_WAITING', 'HTTP_CONN_WRITING',
           'HTTP_CONN_CLOSED', 'HTTP_CONN_STREAM_MS', 'HTTP_CONN_DRAIN_MS', 'HTTP_CONN_DRAIN_MAX', 'HTTP_MSG_TAKE',
           'HttpConn_StreamBody', 'HTTP_ACTOR_FILES_AT_ONCE', 'httpRouteHeld']


def build():
    f = figure.Fig(W, 600, 'A BODY TO A FILE',
                   'its head goes to the handler first; taken, the body streams to a file; refused, it is drained')
    sm = motion.States(f)
    sm.state('head', X['head'], R1, 'HEAD', 'a head in 10 s', w=160)
    sm.state('held', X['held'], R1, 'HELD', 'its head at the handler', w=190)
    sm.state('stream', X['stream'], R1, 'STREAM', 'into its file, 120 s', w=180)
    sm.state('waiting', X['waiting'], R1, 'WAITING', 'its body in the file', w=180)
    sm.state('writing', X['writing'], R2, 'WRITING', 'the refusal, 30 s', w=190)
    sm.state('drain', X['drain'], R2, 'DRAIN', '2 s, 4 MiB at most', w=180)
    sm.state('closed', X['closed'], R2, 'CLOSED', 'the socket closed', w=180)
    sm.start('head', 'n', 36)

    e = {}
    e['held'] = sm.edge('head', 'held', 'e', 'w', label='a PUT of', sub='/graphics/…', at=(X['head'] + 88, R1 - 22),
                        room=90)
    e['take'] = sm.edge('held', 'stream', 'e', 'w', label='taken', sub='100 Continue', at=(X['held'] + 103, R1 - 22),
                        room=80)
    e['all'] = sm.edge('stream', 'waiting', 'e', 'w', label='all in', sub='synced', at=(X['stream'] + 98, R1 - 22),
                       room=80)
    e['no'] = sm.edge('held', 'writing', 's', 'n', label='refused', sub='400 · 403 · 413 · 503 · 507',
                      at=(X['held'] + 10, (R1 + R2) / 2.0 - 4), room=150)
    # the usual 413 and 503 are the http actor's own, before the head reaches its handler
    for k, (line, cls) in enumerate((('413 and 503: mostly the http actor\'s own,', 'f-sub'),
                                     ('in httpRouteHeld, before the handler', 'f-sub'))):
        f.fits(line, cls, X['held'] - 10 - MX, 'the note beside refused')
        f.text(X['held'] - 10, (R1 + R2) / 2.0 - 4 + k * 14, line, cls, 'end')
    rm = (R1 + R2) / 2.0 + 30
    e['late'] = sm.edge('stream', 'writing', 's', 'n', off=(-50, 50),
                        via=[(X['stream'] - 50, rm), (X['writing'] + 50, rm)])
    f.text(X['stream'] - 42, rm - 26, 'not all in time: 408', 'f-msg')
    f.text(X['stream'] - 42, rm - 12, 'the part file removed', 'f-sub')
    e['sent'] = sm.edge('writing', 'drain', 'e', 'w', label='sent', at=(X['writing'] + 103, R2 - 8), room=70)
    e['end'] = sm.edge('drain', 'closed', 'e', 'w', label='all come', sub='or time is up',
                       at=(X['drain'] + 98, R2 - 22), room=85)
    f.text(X['waiting'], R1 + 46, 'then answered as any request', 'f-sub', 'middle')

    ry = R2 + 76
    f.group(MX, ry, W - 2 * MX, 'now')
    m = motion.Motion(f, 'http-held', period=19)
    m.still(sm.hot('drain'))
    m.still(motion.text(MX, ry + 30, 'a refusal closes the connection, but only once the client can read it',
                        'f-msg'))
    m.still(motion.text(MX, ry + 48, 'closing on octets unread would reset the connection before the answer is read',
                        'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, ry + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, ry + 48, words, 'f-sub'), 0)

    def go(edge, t, tr=0.4):
        m.at(t - tr, t + 0.2, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - tr, t)

    def be(state, t0, t1):
        m.at(t0, t1, sm.hot(state))

    be('head', 0.0, 1.4)
    say(0.0, 1.4, 'PUT /api/<apikey>/graphics/plan/house', 'Content-Length: 2048, Expect: 100-continue')
    go('held', 1.8)
    be('held', 1.8, 3.4)
    say(1.4, 3.4, 'held', 'its head to the REST actor, not an octet of its body read')
    go('take', 3.8)
    be('stream', 3.8, 6.4)
    say(3.4, 6.4, 'taken, with a file', '100 Continue sent; the body written to in-<tag>.part as it comes')
    go('all', 6.8)
    be('waiting', 6.8, 8.8)
    say(6.4, 8.8, 'all in, synced', 'the request to the handler again, its body in the file, now the handler\'s')

    be('head', 9.4, 10.6)
    say(9.4, 10.6, 'PUT /api/<apikey>/graphics/Plan/House', 'Content-Length: 2048')
    go('held', 11.0)
    be('held', 11.0, 12.0)
    go('no', 12.4)
    be('writing', 12.4, 13.6)
    say(10.6, 13.6, '400', 'not a name of the library\'s: refused, and closed after the answer')
    go('sent', 14.0)
    be('drain', 14.0, 16.0)
    say(13.6, 16.0, 'drained', 'what of the body comes read and dropped, 2 s at most; the writing side shut')
    go('end', 16.4)
    be('closed', 16.4, 18.6)
    say(16.0, 18.6, 'closed', 'the client has read its answer')

    ly = f.legend(ry + 84, [('blk', 'a state'), ('now', 'DRAIN: why a refusal is read'),
                            ('out', 'what moves it on')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('http-held', build, paths=PATHS, symbols=SYMBOLS))
