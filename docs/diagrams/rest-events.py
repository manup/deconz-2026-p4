#!/usr/bin/env python3
"""How a request's handled event reaches the WebSocket of /devices/requests.

    python3 diagrams/rest-events.py --root <deconz-2026-p4>    # images/rest-events.png
Brief: rest-events.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_devices_api.c', 'src/core/core_actor.h',
         'src/device/device_request.c']
SYMBOLS = ['HTTP_M_REQUEST', 'HTTP_M_ANSWER', 'HTTP_M_EVENT_READY', 'HTTP_M_EVENT']


def build():
    f = figure.Fig(figure.PAGE, 1300, 'HANDLED EVENTS',
                   'written when the model tells it, sent when the http actor has a place for it '
                   'and no answer is being written')
    seq = figure.Seq(f, {'client': (120, 'WebSocket client', 'over HTTP'),
                         'http': (400, 'http actor', 'http thread'),
                         'rest': (700, 'rest_actor', 'core thread'),
                         'core': (980, 'core_actor', 'core thread')}, f.top + 8, head_w=190)
    seq = motion.Replay(seq)
    seq.msg('client', 'http', 'GET …/devices/requests', 'a WebSocket handshake')
    seq.msg('http', 'rest', 'HTTP_M_REQUEST', 'an upgrade, its API key known')
    seq.msg('rest', 'http', 'HTTP_M_ANSWER', '101: a socket of the requests stream', back=True)
    seq.msg('http', 'rest', 'HTTP_M_EVENT_READY', 'a place for the next event')

    seq.skip(16)
    seq.label('A REQUEST ENDS', x=136)
    seq.skip(6)
    seq.msg('core', 'rest', 'request handled', 'a plain call, as the model tells it')
    seq.self_msg('rest', 'written as JSON', 'at once: the request is gone after the call', side='left')
    seq.msg('rest', 'http', 'HTTP_M_EVENT', 'into the place, to the requests stream', back=True)
    seq.msg('http', 'client', 'the handled event', back=True)
    seq.msg('http', 'rest', 'HTTP_M_EVENT_READY', 'the next place, once that one is out')

    seq.skip(16)
    seq.label('WHILE AN ANSWER IS BEING WRITTEN', x=136)
    seq.skip(6)
    seq.msg('http', 'rest', 'HTTP_M_REQUEST', 'POST …/commands: the same items again')
    seq.msg('rest', 'core', 'asks for the commands', 'a plain call')
    seq.msg('core', 'rest', 'request handled', 'the open one is replaced', amber=True)
    seq.self_msg('rest', 'written, kept', 'the answer is being written', side='left')
    seq.msg('rest', 'http', 'HTTP_M_EVENT', 'the event that waited, once the answer is in', back=True)
    seq.msg('rest', 'http', 'HTTP_M_ANSWER', 'the new request\'s id', back=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a message or a call'), ('back', 'an answer or an event'),
                             ('now', 'an event that has to wait')])
    m = motion.Motion(f, 'rest-events', period=18)
    seq.play(m)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-events', build, paths=PATHS, symbols=SYMBOLS))
