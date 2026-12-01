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

PATHS = ['tools/grph', 'src/http/http_conn.c', 'src/rest/rest_graphics_api.c', 'src/graphics/graphics_files.c',
         'src/graphics/graphics_check.c']
SYMBOLS = ['GraphicsFiles_Take', 'GraphicsFiles_Put', 'GraphicsCheck_Feed', 'HttpConn_StreamBody',
           'HTTP_CONN_DRAIN_MS']


def build():
    f = figure.Fig(W, 900, 'AN UPLOAD',
                   'the head checked before a byte of the body is read; the file checked before it is served')
    seq = figure.Seq(f, {'client': (110, 'client', 'tools/grph, or any'),
                         'http': (390, 'http', 'its connection'),
                         'gfx': (670, 'graphics', 'its files, checked'),
                         'ev': (960, 'event stream', 'sockets that asked')}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)

    seq.msg('client', 'http', 'PUT …/graphics/plan/ground', 'its head: 3078 octets, Expect: 100-continue')
    seq.msg('http', 'gfx', 'the head alone', 'GraphicsFiles_Take: its name, length, room')
    seq.msg('gfx', 'http', 'take it', 'into a part file of its own', back=True)
    seq.msg('http', 'client', '100 Continue', 'as it asked', back=True)
    seq.msg('client', 'http', 'the body', '3078 octets')
    seq.self_msg('http', 'written to the part file')
    seq.msg('http', 'gfx', 'the part file', 'GraphicsFiles_Put: read back, checked')
    seq.self_msg('gfx', 'moved into place', 'over any upload of its name')
    seq.msg('gfx', 'ev', 'changed plan/ground', 'or added, for a name new', back=True)
    seq.msg('gfx', 'http', '[{"success": {hash, size}}]', back=True)
    seq.msg('http', 'client', '200', back=True, amber=True)
    seq.note('client', 'ev', 'refused at the head or the check: its status, the connection closed after '
             'at most 2 s more of the body')
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request or a step'), ('back', 'an answer or an event'),
                             ('now', 'served from now on')])
    m = motion.Motion(f, 'api-graphics-upload', period=14)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-graphics-upload', build, paths=PATHS, symbols=SYMBOLS))
