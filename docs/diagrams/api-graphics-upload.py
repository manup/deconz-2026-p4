#!/usr/bin/env python3
"""An upload: its head checked before a byte of the body is read, the body written to a part
file, checked as it is read back, then put in place and told.

    python3 diagrams/api-graphics-upload.py          # images/api-graphics-upload.png
Brief: api-graphics-upload.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['tools/grph', 'src/http/http_conn.c', 'src/rest/rest_graphics_api.c', 'src/graphics/graphics_check.c']
SYMBOLS = ['HTTP_CONN_DRAIN_MS']


def build():
    f = figure.Fig(W, 900, 'AN UPLOAD',
                   'the head checked before a byte of the body is read; the file checked before it is served')
    seq = figure.Seq(f, {'client': (110, 'client', 'tools/grph, or any'),
                         'gw': (540, 'gateway', 'its graphics'),
                         'ev': (960, 'event stream', 'sockets that asked')}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)

    seq.msg('client', 'gw', 'PUT …/graphics/plan/ground', 'its head: 3078 octets, Expect: 100-continue')
    seq.self_msg('gw', 'the head alone checked', 'its API key, name, length, the room left')
    seq.msg('gw', 'client', '100 Continue', 'as it asked', back=True)
    seq.msg('client', 'gw', 'the body', '3078 octets')
    seq.self_msg('gw', 'kept apart, then checked', 'served only once the whole file passes')
    seq.self_msg('gw', 'put in place', 'over any upload of its name')
    seq.msg('gw', 'ev', 'changed plan/ground', 'or added, for a name new', back=True)
    seq.msg('gw', 'client', '200 [{"success": {hash, size}}]', back=True, amber=True)
    seq.note('client', 'ev', 'refused at the head: its status, the rest of the body drained 2 s at most; '
             'at the check: its status')
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request, or a step of the gateway'), ('back', 'an answer or an event'),
                             ('now', 'served from now on')])
    m = motion.Motion(f, 'api-graphics-upload', period=14)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-graphics-upload', build, paths=PATHS, symbols=SYMBOLS))
