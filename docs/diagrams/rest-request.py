#!/usr/bin/env python3
"""One REST request, from the http actor to the rest actor and back.

    python3 diagrams/rest-request.py --root <deconz-2026-p4>    # images/rest-request.png
Brief: rest-request.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import D, S4  # noqa: E402

PATHS = ['src/rest/rest_actor.c', 'src/http/http_store.h', 'src/core/core_actor.h']
SYMBOLS = ['HTTP_M_REQUEST', 'HTTP_M_ANSWER']


def build():
    f = figure.Fig(figure.PAGE, 900, 'A REQUEST',
                   'the body is lent, the answer is written into the http store, '
                   'only its id goes back')
    seq = figure.Seq(f, {'client': (110, 'REST client', 'over HTTP'),
                         'http': (330, 'http actor', 'http thread'),
                         'store': (550, 'http store', 'both threads use it'),
                         'rest': (780, 'rest_actor', 'core thread'),
                         'core': (1000, 'core_actor', 'core thread')}, f.top + 8, head_w=180)
    seq = motion.Replay(seq)
    seq.msg('client', 'http', 'GET /api/<apikey>/devices/…', 'any path that is not a file')
    seq.msg('http', 'rest', 'HTTP_M_REQUEST', 'with a body slot, lent until the answer')
    seq.self_msg('rest', 'route ' + D + ' API key ' + D + ' resource', 'an API key not known: 403')
    seq.msg('rest', 'core', 'reads the model', 'a plain call')
    seq.msg('rest', 'store', 'the answer\'s JSON', 'written in place, however long', amber=True)
    seq.msg('rest', 'http', 'HTTP_M_ANSWER', 'status and the answer\'s id; the slot back', back=True)
    seq.msg('http', 'store', 'copies it out', 'in pieces, then lets it go')
    seq.msg('http', 'client', '200 and the JSON', back=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a message or a call'), ('back', 'an answer'),
                             ('now', 'where the answer lives until it is sent')])
    m = motion.Motion(f, 'rest-request', period=10)
    seq.play(m)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-request', build, paths=PATHS, symbols=SYMBOLS))
