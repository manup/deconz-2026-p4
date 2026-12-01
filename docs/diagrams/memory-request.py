#!/usr/bin/env python3
"""A REST request's memory: where its bytes sit from arrival to answer, and when each piece is
free again. The lifelines are pieces of memory, not actors.

    python3 diagrams/memory-request.py --root <deconz-2026-p4>    # images/memory-request.png
Brief: memory-request.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S2, S4  # noqa: E402

W = figure.PAGE
XC, XN, XS, XR, XM, XA = 96, 280, 466, 652, 838, 1016

PATHS = ['src/http/http_actor.c', 'src/http/http_store.c', 'src/rest/rest_actor.c',
         'src/http/http_msg.h']
SYMBOLS = ['HTTP_M_REQUEST', 'HTTP_M_ANSWER', 'HttpActor_Slot', 'HttpStore_Begin', 'HttpStore_Commit',
           'HttpStore_Read', 'HttpStore_Release', 's_body', 's_tokens', 'HTTP_ACTOR_PIECE_BYTES']


def held(f, x, y0, y1, label, left=False):
    """How long a lent piece holds the request's bytes: a bar on its lifeline, under the arrows."""
    f.parts.insert(0, '<rect class="f-tag" x="%g" y="%g" width="10" height="%g" rx="1"/>'
                   % (x - 5, y0, y1 - y0))
    f.parts.insert(0, '<rect class="f-band" x="%g" y="%g" width="10" height="%g" rx="1"/>'
                   % (x - 5, y0, y1 - y0))
    if left:
        f.text(x - 10, y1 + 14, label, 'f-sub', 'end')
    else:
        f.text(x + 10, y1 - 2, label, 'f-sub')


def build():
    f = figure.Fig(W, 900, "A REQUEST'S MEMORY",
                   'the bytes go from one piece of memory to the next; the messages between the '
                   'threads carry only a number')
    seq = figure.Seq(f, {'c': (XC, 'client', None),
                         'n': (XN, 'connection', 'io thread'),
                         's': (XS, 'body slot', 'lent'),
                         'r': (XR, 'REST actor', 'core thread, its buffers'),
                         'm': (XM, 'model and devices', 'core thread'),
                         'a': (XA, 'answer store', 'lent')}, f.top + S2, head_w=158, step=40)
    seq = motion.Replay(seq)
    seq.msg('c', 'n', 'PUT .../state', 'into its buffer')
    s0 = seq.msg('n', 's', 'the body, copied')
    seq.msg('n', 'r', 'request message', "the slot's number, not the body")
    seq.msg('s', 'r', 'copied out', 'then parsed into tokens')
    seq.msg('r', 'm', 'read or changed', 'their tables, in place')
    a0 = seq.msg('r', 'a', 'the answer, as JSON', 'written straight into the store')
    s1 = seq.msg('r', 'n', 'answer message', "the slot back, the answer's id")
    seq.msg('a', 'n', 'a piece at a time', "into the connection's own buffer", back=True)
    seq.msg('n', 'c', 'the answer', back=True)
    a1 = seq.self_msg('a', 'let go', 'after the last piece', side='left')
    end = seq.end()
    held(f, XS, s0, s1, 'free again', left=True)
    held(f, XA, a0, a1 + 14, 'free again')

    ly = f.legend(end + 30, [('out', 'a copy, a call or a message'), ('back', 'what comes back'),
                             ('band', 'how long a lent piece holds it')])
    # the lent swatch keeps its keyline, as the bars have one
    x = figure.MX + 2 * (18 + S2 + figure.S5) + figure.textW('a copy, a call or a message', 'f-sub') + \
        figure.textW('what comes back', 'f-sub')
    f.rect(x, ly - 9, 18, 12, 'f-tag', rx=1)
    m = motion.Motion(f, 'memory-request', period=13)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('memory-request', build, paths=PATHS, symbols=SYMBOLS))
