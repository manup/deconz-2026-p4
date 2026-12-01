#!/usr/bin/env python3
"""A command's change: its frame sent once, a report not at the target read back before any resend.

    python3 diagrams/device-command-verify.py          # images/device-command-verify.png
Brief: device-command-verify.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/state_change.c', 'src/device/device_request.c', 'devices/generic/commands/toggle_command.json']
SYMBOLS = ['STATE_CHANGE_SENDING', 'STATE_CHANGE_SYNC', 'STATE_CHANGE_READ', 'STATE_CHANGE_FINISHED',
           'STATE_CHANGE_STATE_MS']


def build():
    f = figure.Fig(W, 1200, 'A TOGGLE, NEVER SENT TWICE BLINDLY',
                   'a report not at the target may be from before the send: it is read back, and only a read '
                   'that disagrees sends again')
    seq = figure.Seq(f, {'rest': (120, 'REST API', 'the client\'s POST'),
                         'dev': (470, 'device layer', 'the request\'s change'),
                         'plug': (900, 'plug', 'state/on false')}, f.top + S2, head_w=180)
    seq = motion.Replay(seq)

    seq.msg('rest', 'dev', 'POST commands: toggle', 'state/on\'s target: !Item.val, true')
    seq.msg('dev', 'plug', 'On/Off Toggle', 'SENDING: the frame, before any target')
    seq.msg('plug', 'dev', 'confirm', 'SYNC: the values awaited, 5 s', back=True)
    seq.msg('plug', 'dev', 'report: on false', 'sent before the toggle took: no verdict yet', back=True)
    seq.self_msg('dev', '5 s passed', 'heard not at its value: read back first')
    seq.msg('dev', 'plug', 'Read Attributes: on', 'READ, never the toggle again', amber=True)
    seq.msg('plug', 'dev', 'confirm', 'SYNC again', back=True)
    seq.msg('plug', 'dev', 'answer: on true', 'at its value', back=True)
    seq.msg('dev', 'rest', 'handled: finished', 'on the requests WebSocket', back=True)
    y0 = seq.y
    seq.skip(30)
    seq.msg('plug', 'dev', 'answer: on false', 'the read disagrees too', back=True)
    seq.self_msg('dev', '5 s passed', 'read back, and still not at its value')
    seq.msg('dev', 'plug', 'On/Off Toggle', 'only now are the sends sent again, all of them', amber=True)
    x0, x1 = seq.x['dev'] - 60, seq.x['plug'] + 80
    f.rect(x0, y0, x1 - x0, seq.y - y0, 'f-alt', rx=2)
    f.text(seq.x['dev'] + 20, y0 + 16, 'OR, FROM THE ANSWER ON: IT SAYS false', 'f-cap')
    seq.skip(S2)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request, a frame sent'), ('back', 'what comes back'),
                             ('now', 'what keeps a toggle from undoing itself'), ('alt', 'the other answer')])
    m = motion.Motion(f, 'device-command-verify', period=16)
    seq.play(m, step=1.15)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-command-verify', build, paths=PATHS, symbols=SYMBOLS))
