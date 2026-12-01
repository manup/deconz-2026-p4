#!/usr/bin/env python3
"""A scene made and recalled: each light stores its own state, one groupcast recalls them all.

    python3 diagrams/api-groups-scenes.py          # images/api-groups-scenes.png
Brief: api-groups-scenes.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/group/group.c', 'src/group/group.h', 'src/api_write/api_write_scene.c', 'src/model/model_scene.h']
SYMBOLS = ['Group_SceneMake', 'Group_SceneRecall', 'GROUP_SCENE_ADD', 'GROUP_SCENE_STORE', 'GROUP_SCENE_RECALL',
           'MODEL_SCENE_TT_DEFAULT', 'Group_ReadBack']

L5, L6 = 750, 950


def build():
    f = figure.Fig(W, 900, 'A SCENE, MADE AND RECALLED',
                   'each light keeps its own state of the scene; the gateway keeps a copy for GET')
    seq = figure.Seq(f, {'client': (110, 'client', 'REST'),
                         'gw': (474, 'gateway', 'p4'),
                         'l5': (L5, 'light 5', 'in group 3'),
                         'l6': (L6, 'light 6', 'in group 3')}, f.top + 8, head_w=180)
    seq = motion.Replay(seq)

    def cast(name, sub):
        y = seq.msg('gw', 'l6', name, sub, amber=True)
        f.raw('<circle class="k-ink" cx="%g" cy="%g" r="4"/>' % (L5, y))

    y0 = seq.y
    seq.skip(18)
    seq.msg('client', 'gw', 'POST /groups/3/scenes', '{"name": "Evening"}')
    seq.self_msg('gw', 'each light\'s state copied', 'of those reachable: on, bri, colour')
    cast('Add Scene 3, 1, 1 s', 'empty: only its transition time')
    cast('Store Scene 3, 1', 'each light stores what it shows')
    seq.msg('gw', 'client', '[{"success": {"id": "1"}}]', back=True)
    seq.frame('client', 'l6', y0, 'MAKE', pad=70)

    y1 = seq.y
    seq.skip(18)
    seq.msg('client', 'gw', 'PUT /groups/3/scenes/1/recall')
    cast('Recall Scene 3, 1', 'each light goes to its own')
    seq.msg('gw', 'client', '[{"success": {"id": "1"}}]', back=True)
    seq.self_msg('gw', 'wait 2 s', 'the scene\'s transition time, then 1 s')
    seq.msg('gw', 'l5', 'read its state', 'then light 6, 250 ms on')
    seq.msg('l5', 'gw', 'its state', back=True)
    seq.frame('client', 'l6', y1, 'RECALL', pad=70)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a request, a command'), ('back', 'an answer'),
                             ('now', 'one message to the group\'s address'), ('alt', 'one call')])
    m = motion.Motion(f, 'api-groups-scenes', period=13)
    seq.play(m, step=1.05)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-groups-scenes', build, paths=PATHS, symbols=SYMBOLS))
