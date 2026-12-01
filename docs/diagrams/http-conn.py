#!/usr/bin/env python3
"""One connection's life as http_conn runs it: a head, a body, the answer awaited and written, the
next request; a WebSocket after a 101; a refusal written, then closed.

    python3 diagrams/http-conn.py          # images/http-conn.png
Brief: http-conn.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
R1, R2 = 184, 364
X = {'head': 130, 'body': 390, 'waiting': 660, 'writing': 620, 'socket': 940, 'closed': 940}

PATHS = ['src/http/http_conn.c', 'src/http/http_conn.h', 'src/http/http_actor.h']
SYMBOLS = ['HTTP_CONN_HEAD', 'HTTP_CONN_BODY', 'HTTP_CONN_WAITING', 'HTTP_CONN_WRITING', 'HTTP_CONN_SOCKET',
           'HTTP_CONN_CLOSED', 'HTTP_CONN_HEAD_MS', 'HTTP_CONN_BODY_MS', 'HTTP_CONN_WRITE_MS', 'HTTP_CONN_FRAME_MS',
           'HTTP_CONN_PING_MS', 'HTTP_ACTOR_ANSWER_MS', 'HttpConn_Upgrade', 'HttpConn_Expire']


def build():
    f = figure.Fig(W, 640, "A CONNECTION'S LIFE",
                   'one request at a time, answered in turn; every state but WAITING has a deadline of its own')
    sm = motion.States(f)
    sm.state('head', X['head'], R1, 'HEAD', 'a head in 10 s', w=170)
    sm.state('body', X['body'], R1, 'BODY', 'its body in 30 s', w=170)
    sm.state('waiting', X['waiting'], R1, 'WAITING', 'the answer: 504 at 2 s', w=190)
    sm.state('writing', X['writing'], R2, 'WRITING', 'sent in 30 s', w=170)
    sm.state('socket', X['socket'], R1, 'SOCKET', 'frames; idle 30 s: a ping', w=180)
    sm.state('closed', X['closed'], R2, 'CLOSED', 'the socket closed', w=180)
    sm.start('head', 'n', 36)

    e = {}
    e['body'] = sm.edge('head', 'body', 'e', 'w', label='a body', at=(X['head'] + 96, R1 - 8), room=80)
    e['all'] = sm.edge('body', 'waiting', 'e', 'w', label='all in', at=(X['body'] + 96, R1 - 8), room=80)
    top = R1 - 70
    e['none'] = sm.edge('head', 'waiting', 'n', 'n', off=(40, -30),
                        via=[(X['head'] + 40, top), (X['waiting'] - 30, top)],
                        label='no body', at=(X['head'] + 52, top - 6), room=200)
    e['answer'] = sm.edge('waiting', 'writing', 's', 'n', off=(-40, 0), label='answered',
                          at=(X['waiting'] - 32, (R1 + R2) / 2.0 + 4), room=90)
    e['next'] = sm.edge('writing', 'head', 'w', 's', via=[(X['head'], R2)],
                        label='sent: the next request', at=(X['head'] + 16, R2 - 8), room=300)
    rm = (R1 + R2) / 2.0 + 10
    e['refused'] = sm.edge('head', 'writing', 's', 'n', off=(50, -50),
                           via=[(X['head'] + 50, rm), (X['writing'] - 50, rm)])
    f.line([(X['body'], R1 + 25), (X['body'], rm)], 'f-out')
    f.text(X['head'] + 62, rm + 18, 'refused: 400 · 408 · 413 · 431 · 501 · 505', 'f-msg')
    f.text(X['head'] + 62, rm + 34, 'its answer written here, closed after it', 'f-sub')
    e['up'] = sm.edge('waiting', 'socket', 'e', 'w', label='101', at=(X['waiting'] + 105, R1 - 8), room=60)
    e['bye'] = sm.edge('socket', 'closed', 's', 'n', label='a close', sub='or a frame not sent in 30 s',
                       at=(X['socket'] - 10, (R1 + R2) / 2.0 - 2), anchor='end', room=160)
    e['last'] = sm.edge('writing', 'closed', 'e', 'w', label='close after', at=(X['writing'] + 95, R2 - 8),
                        room=130)
    for i, line in enumerate(['a body begun', 'drained first']):
        f.fits(line, 'f-sub', 130, 'the edge close after')
        f.text(X['writing'] + 95, R2 + 16 + 14 * i, line, 'f-sub')

    # the readout
    ry = R2 + 76
    f.group(MX, ry, W - 2 * MX, 'now', 'played on the site: two requests on one connection, a WebSocket, a refusal')
    m = motion.Motion(f, 'http-conn', period=26)
    m.still(sm.hot('waiting'))
    m.still(motion.text(MX, ry + 30, 'WAITING has no deadline here: the http actor answers 504 itself', 'f-msg'))
    m.still(motion.text(MX, ry + 48, 'and the handler keeps the body slot until its answer comes, however late',
                        'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, ry + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, ry + 48, words, 'f-sub'), 0)

    tr = 0.4

    def go(edge, t):
        m.at(t - tr, t + 0.2, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - tr, t)

    def be(state, t0, t1):
        m.at(t0, t1, sm.hot(state))

    be('head', 0.0, 1.6)
    say(0.0, 1.6, 'GET /api/<apikey>/lights', 'a head read whole, no body: the request handed out')
    go('none', 2.0)
    be('waiting', 2.0, 3.4)
    say(1.6, 3.4, 'at its handler', 'nothing is read meanwhile, so pipelined requests keep their order')
    go('answer', 3.8)
    be('writing', 3.8, 5.0)
    say(3.4, 5.0, '200', 'the answer sent, its body in pieces from the store')
    go('next', 5.4)
    be('head', 5.4, 6.6)
    say(5.0, 6.6, 'PUT /api/<apikey>/lights/3/state', 'kept alive: the next request, Content-Length: 12')
    go('body', 7.0)
    be('body', 7.0, 7.8)
    say(6.6, 7.8, 'its body', '12 octets, read and kept')
    go('all', 8.2)
    be('waiting', 8.2, 9.4)
    go('answer', 9.8)
    be('writing', 9.8, 10.8)
    say(7.8, 10.8, 'answered, sent', 'the slot given back, the answer\'s body let go once it is out')
    go('next', 11.2)
    be('head', 11.2, 12.4)
    say(10.8, 12.4, 'GET /api/<apikey>/devices/requests', 'Upgrade: websocket, its Sec-WebSocket-Key checked by the http actor')
    go('none', 12.8)
    be('waiting', 12.8, 13.8)
    go('up', 14.2)
    be('socket', 14.2, 17.6)
    say(12.4, 17.6, '101 Switching Protocols', 'frames both ways; an event at a time; a ping once idle 30 s')
    go('bye', 18.0)
    be('closed', 18.0, 19.2)
    say(17.6, 19.2, 'a close from the client', 'its code given back, then closed')

    be('head', 19.6, 21.0)
    say(19.6, 21.0, 'a new connection: POST /api', 'Transfer-Encoding: chunked, which no write here takes')
    go('refused', 21.4)
    be('writing', 21.4, 22.8)
    say(21.0, 22.8, '501', 'its answer written by the connection itself, no handler asked')
    go('last', 23.2)
    be('closed', 23.2, 25.6)
    say(22.8, 25.6, 'closed after it', 'the connection ends once the answer is out')

    ly = f.legend(ry + 84, [('blk', 'a state'), ('now', 'WAITING: the deadline is the actor\'s'),
                            ('out', 'what moves it on')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('http-conn', build, paths=PATHS, symbols=SYMBOLS))
