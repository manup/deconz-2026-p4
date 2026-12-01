#!/usr/bin/env python3
"""A group's lights kept on the lights: Add Group paced and retried, the membership checked.

    python3 diagrams/api-groups-membership.py          # images/api-groups-membership.png
Brief: api-groups-membership.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
LX = MX + 96                     # the lanes start
CW = 140                         # a moment's column; the last is wider
LH = 92                          # a lane

PATHS = ['src/group/group.c', 'src/group/group.h', 'src/api_write/api_write_group.c']
SYMBOLS = ['Group_AddLight', 'Group_Turn', 'GROUP_OP_ADD', 'GROUP_OP_READ', 'GROUP_PACE_MS', 'GROUP_RETRY_MS',
           'GROUP_TRIES_MAX', 'GROUP_READ_EVERY_MS', 'GROUP_READ_HEARD_MS']

MOMENTS = ['0 s', '0.25 s', '10.25 s', '20.25 s', '30.25 s', 'its next check']

# per light: (column, command, outcome, kind of outcome)
LANES = [
    ('light 5', [(0, 'Add Group 3', 'SUCCESS: done', 'blk'),
                 (5, 'Get Group Membership', 'lists 3: nothing to do', 'blk')]),
    ('light 6', [(1, 'Add Group 3', 'no answer', 'gap'),
                 (2, 'Add Group 3', 'again: no answer', 'gap'),
                 (3, 'Add Group 3', 'third: no answer', 'gap'),
                 (4, None, 'given up', 'gap'),
                 (5, 'Get Group Membership', 'lists 1, not 3: so again', 'blk')]),
]


def cx(col):
    return LX + col * CW


def build():
    f = figure.Fig(W, 460, 'A GROUP\'S LIGHTS, KEPT ON THE LIGHTS',
                   'PUT /groups/3 {"lights": ["5", "6"]}: each light told one command at a time, retried, '
                   'and checked now and then')
    y = f.top + 18
    for name, cells in LANES:
        mid = y + 14
        f.text(MX, mid + 4, name, 'f-lab')
        f.line([(LX - 8, mid), (W - MX, mid)], 'f-life')
        for col, command, outcome, kind in cells:
            x = cx(col) + 4
            if command:
                w = CW - 10 if col < 5 else W - MX - x
                f.block(x, mid - 14, w, 28, command, None, 'blk')
            f.text(x + 2, mid + 32, outcome, 'f-sub' if kind == 'blk' or command else 'f-err')
            f.fits(outcome, 'f-sub', (CW if col < 5 else W - MX - x) - 8, 'the lane %r' % name)
        y += LH
    # light 6's lost group, added again at the check
    x = cx(5) + 4
    f.block(x, y - 38, W - MX - x, 28, 'Add Group 3', None, 'blk')
    f.text(x + 2, y + 6, 'SUCCESS: done', 'f-sub')
    y += 30

    # the moments, not to scale
    f.line([(LX - 8, y), (W - MX, y)], 'f-rule')
    for i, label in enumerate(MOMENTS):
        f.line([(cx(i) + 4, y), (cx(i) + 4, y + 5)], 'f-tick')
        f.text(cx(i) + 4, y + 19, label, 'f-axl')
    gx = cx(5) - 10
    f.raw('<path class="f-br" d="M%g %g L%g %g M%g %g L%g %g"/>'
          % (gx - 6, y + 6, gx, y - 6, gx, y + 6, gx + 6, y - 6))
    f.text(LX, y + 42, 'not to scale: one command each 250 ms, an answer waited for 10 s, three tries; '
           'every 30 minutes each light heard in the last 5 is asked what it holds', 'f-sub')

    ly = f.legend(y + 74, [('tag', 'a command to one light')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-groups-membership', build, paths=PATHS, symbols=SYMBOLS))
