#!/usr/bin/env python3
"""A group switched: one groupcast every light hears, then each light read back, its group's state told.

    python3 diagrams/api-groups-action.py          # images/api-groups-action.png
Brief: api-groups-action.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/api_write/api_write_group.c', 'src/group/group.c', 'src/core/core_actor.c', 'src/rest/rest_actor.c',
         'src/rest/rest_groups.c']
SYMBOLS = ['ApiWriteGroup_Action', 'Device_RequestGroup', 'Group_ReadBack', 'GROUP_PACE_MS',
           'CORE_ACTOR_READ_BACK_MS', 'GROUP_OP_READ_BACK', 'RestGroups_Event', 'any_on', 'all_on']


def build():
    f = figure.Fig(W, 900, 'A GROUP SWITCHED',
                   'one message to the group\'s address, which every light in it hears; then each light read back')
    seq = figure.Seq(f, {'client': (110, 'client', 'REST and its event stream'),
                         'gw': (474, 'gateway', 'p4'),
                         'l5': (750, 'light 5', 'in group 3'),
                         'l6': (950, 'light 6', 'in group 3')}, f.top + 8, head_w=180)
    seq = motion.Replay(seq)
    seq.msg('client', 'gw', 'PUT /groups/3/action {"on": true}')
    seq.msg('gw', 'client', '[{"success": {"/groups/3/action/on": true}}]', 'at once', back=True)
    y = seq.msg('gw', 'l6', 'On, to group 3', 'one groupcast: both lights hear it', amber=True)
    f.raw('<circle class="k-ink" cx="%g" cy="%g" r="4"/>' % (750, y))
    seq.self_msg('gw', 'wait 1.4 s', 'the transition, 0.4 s for the groupcast, 1 s')
    seq.msg('gw', 'l5', 'read its state', 'at its next turn')
    seq.msg('l5', 'gw', 'on', back=True)
    seq.msg('gw', 'client', '"state": {"all_on": false, "any_on": true}', 'group 3\'s changed event', back=True)
    seq.msg('gw', 'l6', 'read its state', '250 ms after the last')
    seq.msg('l6', 'gw', 'on', back=True)
    seq.msg('gw', 'client', '"state": {"all_on": true, "any_on": true}', 'and again, all on now', back=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request, a command, a read'), ('back', 'an answer, a report, an event'),
                             ('now', 'one message for the whole group')])
    m = motion.Motion(f, 'api-groups-action', period=12)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-groups-action', build, paths=PATHS, symbols=SYMBOLS))
