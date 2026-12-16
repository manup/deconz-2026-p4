#!/usr/bin/env python3
"""A link's id: the lowest from 1 not given in this run; a deleted link's id is given again only
after a restart.

    python3 diagrams/api-resourcelinks-ids.py          # images/api-resourcelinks-ids.png
Brief: api-resourcelinks-ids.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/model/model_resourcelink.c', 'src/model/model_resourcelink.h', 'src/core/core_actor.c', 'src/core/core.c']
SYMBOLS = ['ModelResourceLinks_Make', 'ModelResourceLinks_Delete', 'ModelResourceLinks_HoldIds']

# (the call, its answer, each id's slot after it: 'link', 'held' or 'free', the slot it touched)
STEPS = [
    ('POST three links', 'ids 1, 2, 3', ['link', 'link', 'link', 'free', 'free'], [0, 1, 2]),
    ('DELETE /resourcelinks/2', 'its id held for the run', ['link', 'held', 'link', 'free', 'free'], [1]),
    ('POST', '"id": "4", not 2', ['link', 'held', 'link', 'link', 'free'], [3]),
    ('the gateway restarts', 'zll.db holds 1, 3 and 4', ['link', 'free', 'link', 'link', 'free'], [1]),
    ('POST', '"id": "2" again', ['link', 'link', 'link', 'link', 'free'], [1]),
]
RH, RG = 44, 10
CX0, SW, SG = 470, 104, 8
KIND = {'link': ('blk', 'a link'), 'held': ('gap', 'not given'), 'free': ('none', 'free')}


def build():
    f = figure.Fig(W, 520, 'A LINK\'S ID',
                   'the lowest from 1 not given in this run: a deleted link\'s id comes back only after a restart')
    hy = f.top + 8
    f.text(MX, hy + 10, 'the call', 'f-lab')
    f.text(CX0, hy + 10, 'the ids from 1, after it', 'f-lab')
    y0 = hy + 24
    m = motion.Motion(f, 'api-resourcelinks-ids', period=13)
    for r, (call, answer, slots, touched) in enumerate(STEPS):
        y = y0 + r * (RH + RG)
        f.block(MX, y, 410, RH, call, answer, 'tag')
        for i, st in enumerate(slots):
            x = CX0 + i * (SW + SG)
            kind = KIND[st][0]
            if kind == 'none':
                f.rect(x, y, SW, RH, 'f-none')
                f.text(x + SW / 2.0, y + RH / 2.0 + 4, 'free', 'f-sub', 'middle')
            else:
                f.block(x, y, SW, RH, str(i + 1), KIND[st][1] if st == 'held' else None, kind, center=True)
        t = 0.4 + r * 2.5
        lit = ''
        for i in touched:
            x = CX0 + i * (SW + SG)
            lit += motion.rect(x, y, SW, RH, 'f-now')
            if slots[i] == 'held':
                lit += motion.text(x + SW / 2.0, y + RH / 2.0 - 3, str(i + 1), 'f-aid', 'middle')
                lit += motion.text(x + SW / 2.0, y + RH / 2.0 + 13, 'not given', 'f-asub', 'middle')
            elif slots[i] == 'free':
                lit += motion.text(x + SW / 2.0, y + RH / 2.0 + 4, 'free', 'f-asub', 'middle')
            else:
                lit += motion.text(x + SW / 2.0, y + RH / 2.0 + 4.5, str(i + 1), 'f-aid', 'middle')
        m.still(lit)
        m.at(t, t + 2.5, lit + motion.rect(MX - 4, y - 4, CX0 + 5 * (SW + SG) - SG - MX + 8, RH + 8, 'f-alt', rx=3))
    yb = y0 + len(STEPS) * (RH + RG)
    ly = f.legend(yb + 18, [('blk', 'a link\'s id'), ('gap', 'deleted: not given again in this run'),
                            ('none', 'free'), ('now', 'what the call touched')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-resourcelinks-ids', build, paths=PATHS, symbols=SYMBOLS))
