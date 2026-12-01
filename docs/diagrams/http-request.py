#!/usr/bin/env python3
"""One request's way: a file on the io thread, or a slot lent and an answer in the store.

    python3 diagrams/http-request.py --root <deconz-2026-p4>    # images/http-request.png
Brief: http-request.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S2, S4  # noqa: E402

W = 1040
XC, XA, XS, XH = 120, 430, 690, 920

PATHS = ['src/http/http_actor.c', 'src/http/http_store.c', 'src/http/http_msg.h']
SYMBOLS = ['HTTP_M_REQUEST', 'HTTP_M_ANSWER', 'HttpStore_Begin', 'HttpStore_Commit',
           'HttpStore_Read', 'HttpStore_Release', 'HTTP_ACTOR_ANSWER_MS']


def frame(f, seq, y0, label):
    """A case's frame, its name set right of the client's lifeline, clear of it."""
    seq.frame('c', 'h', y0, '', pad=70)
    f.text(XC + S2, y0 + 16, label, 'f-cap')


def build():
    f = figure.Fig(W, 1200, "A REQUEST'S WAY",
                   'a file is answered on the io thread; anything else lends its handler a slot '
                   'and comes back through the store')
    seq = figure.Seq(f, {'c': (XC, 'client', None),
                         'a': (XA, 'http actor', 'io thread'),
                         's': (XS, 'store', 'both threads'),
                         'h': (XH, 'handler', 'core thread')}, f.top + S2, head_w=170)
    seq = motion.Replay(seq)

    y0 = seq.y
    seq.skip(30)
    seq.msg('c', 'a', 'GET /index.html')
    seq.msg('a', 'c', '200, or 304 if it has it', 'from the built-in files', back=True)
    frame(f, seq, y0, 'A BUILT-IN FILE')

    y1 = seq.y
    seq.skip(30)
    seq.msg('c', 'a', 'PUT /api/... and its body')
    seq.self_msg('a', 'lend a body slot', 'the body copied into it')
    seq.msg('a', 'h', 'request: tag, slot, path')
    seq.msg('h', 's', 'write the body', 'Begin, then Commit')
    seq.msg('s', 'h', 'its id', back=True)
    seq.msg('h', 'a', 'answer: tag, slot, status, id', 'the slot is the actor\'s again')
    seq.msg('a', 's', 'read the next piece')
    seq.msg('s', 'a', 'a piece', back=True)
    seq.msg('a', 'c', 'the answer, piece by piece', back=True)
    seq.msg('a', 's', 'let it go', 'once all is sent')
    frame(f, seq, y1, 'ANY OTHER REQUEST')

    y2 = seq.y
    seq.skip(30)
    seq.msg('c', 'a', 'a request')
    seq.msg('a', 'h', 'request: tag, slot, path')
    seq.msg('a', 'c', '504', 'no answer in time', back=True)
    seq.skip(10)
    seq.msg('h', 'a', 'the late answer', 'only now is the slot free', amber=True)
    seq.msg('a', 's', 'let it go', 'no one to send it to')
    frame(f, seq, y2, 'NO ANSWER IN TIME')
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request or a call'), ('back', 'what comes back'),
                             ('now', 'what gives a late slot back'),
                             ('alt', 'one case')])
    m = motion.Motion(f, 'http-request', period=20)
    seq.play(m)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('http-request', build, paths=PATHS, symbols=SYMBOLS))
