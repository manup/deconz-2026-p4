#!/usr/bin/env python3
"""A rule from a switch's press to its actions: which event triggers it, the conditions read,
the actions run at the core's next turn.

    python3 diagrams/rule-run.py          # images/rule-run.png
Brief: rule-run.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/rule/rule.c', 'src/rule/rule.h', 'src/core/core_actor.c', 'src/core/core.c', 'src/api_write/api_write.h']
SYMBOLS = ['Rules_OnItem', 'Rules_Turn', 'RULE_OP_EQ', 'RULE_OP_DX', 'ApiWrite_Action']

AX, AW = MX, 210                    # the events
BX, BW = MX + 210 + 150, 340        # the rule
CX = BX + BW + 64                   # the actions
CW = W - MX - CX
RH = 46


def build():
    f = figure.Fig(W, 600, 'A RULE, FROM A PRESS TO ITS ACTIONS',
                   'an event of the item a rule waits on marks it pending if every condition holds; '
                   'its actions run at the next turn')
    top = f.top + 34
    f.group(AX, top - 14, AW, 'the events', 'of one press')
    f.group(BX, top - 14, BW, 'rule 3', 'its conditions')
    f.group(CX, top - 14, CW, 'its actions', 'in order')

    # the two events one press tells the rules
    e1y, e2y = top + 12, top + 12 + RH + 34
    f.block(AX, e1y, AW, RH, 'state/buttonevent', '/sensors/7, set to 1002')
    f.block(AX, e2y, AW, RH, 'state/lastupdated', 'stamped by the same press')

    # the conditions
    c1y, c2y = e1y, e2y
    conds = [('state/buttonevent  eq 1002', 'read: 1002, not its own event'),
             ('state/lastupdated  dx', 'its own event: any set')]
    for (name, sub), y in zip(conds, (c1y, c2y)):
        f.block(BX, y, BW, RH, name, sub)
    f.text(BX + BW - S3, c1y + RH / 2.0 + 4, 'holds', 'f-ok', 'end')
    f.text(BX + BW - S3, c2y + RH / 2.0 + 4, 'holds', 'f-ok', 'end')

    # which event triggers it: the dx's item alone
    a1 = [(AX + AW + 1, e1y + RH / 2.0), (BX - 2, e1y + RH / 2.0)]
    a2 = [(AX + AW + 1, e2y + RH / 2.0), (BX - 2, e2y + RH / 2.0)]
    f.line(a1, 'f-back', 'line')
    f.text(AX + AW + 10, e1y + RH / 2.0 - 7, 'not a trigger', 'f-err')
    f.arrow(a2)
    f.text(AX + AW + 10, e2y + RH / 2.0 - 7, 'triggers', 'f-msg')
    f.text(AX + AW + 10, e2y + RH / 2.0 + 15, "a dx's item alone", 'f-sub')

    # pending, then the turn
    py = c2y + RH + 44
    pw = 190
    px = BX + (BW - pw) / 2.0
    f.block(px, py, pw, RH, 'pending', 'fires at the next turn', 'amb', center=True)
    down = [(BX + BW / 2.0, c2y + RH + 1), (BX + BW / 2.0, py - 2)]
    f.arrow(down)
    f.text(BX + BW / 2.0 + S2, c2y + RH + 26, 'Rules_OnItem: every condition holds', 'f-sub')

    acts = [('PUT /groups/1/action', '{"on": true}'), ('PUT /lights/3/state', '{"alert": "select"}')]
    ays = [c1y, c2y]
    for (name, sub), y in zip(acts, ays):
        f.block(CX, y, CW, RH, name, sub)
        f.text(CX + CW - S3, y + RH / 2.0 + 4, '200', 'f-ok', 'end')
    turn = [(px + pw + 1, py + RH / 2.0), (CX - 28, py + RH / 2.0), (CX - 28, c1y + RH / 2.0),
            (CX - 2, c1y + RH / 2.0)]
    f.line(turn, 'f-out', 'ink')
    f.arrow([(CX - 28, c2y + RH / 2.0), (CX - 2, c2y + RH / 2.0)])
    f.text(px + pw + 10, py + RH / 2.0 + 18, 'Rules_Turn', 'f-msg')
    f.text(px + pw + 10, py + RH / 2.0 + 32, 'each through api_write, as a client\'s', 'f-sub')
    f.text(CX, c2y + RH + 22, 'a GET, a DELETE or an answer', 'f-sub')
    f.text(CX, c2y + RH + 36, 'other than 200 ends the rest', 'f-sub')

    # on the site: the press played
    m = motion.Motion(f, 'rule-run', period=13)

    def lit(x, y, w, name, sub):
        return (motion.rect(x, y, w, RH, 'f-now') + motion.text(x + S3, y + RH / 2.0 - 3, name, 'f-aid') +
                motion.text(x + S3, y + RH / 2.0 + 13, sub, 'f-asub'))

    m.at(0.4, 2.2, lit(AX, e1y, AW, 'state/buttonevent', '/sensors/7, set to 1002'))
    m.travel(a1, 0.8, 1.4)
    m.at(2.2, 4.8, lit(AX, e2y, AW, 'state/lastupdated', 'stamped by the same press'))
    m.travel(a2, 2.5, 3.1)
    m.at(3.2, 5.2, lit(BX, c1y, BW, conds[0][0], conds[0][1]))
    m.at(3.8, 5.2, lit(BX, c2y, BW, conds[1][0], conds[1][1]))
    m.travel(down, 4.8, 5.2)
    m.at(5.2, 7.0, motion.rect(px - 4, py - 4, pw + 8, RH + 8, 'f-alt'))
    m.travel(turn, 6.8, 7.4)
    m.at(7.4, 9.0, lit(CX, c1y, CW, acts[0][0], acts[0][1]))
    m.travel([(CX - 28, c1y + RH / 2.0), (CX - 28, c2y + RH / 2.0), (CX - 2, c2y + RH / 2.0)], 8.6, 9.0)
    m.at(9.0, 10.6, lit(CX, c2y, CW, acts[1][0], acts[1][1]))

    ly = f.legend(py + RH + 44, [('blk', 'an event, a condition, an action'), ('amb', 'the rule pending'),
                                 ('out', 'what triggers, what runs'), ('back', 'an event that does not trigger')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rule-run', build, paths=PATHS, symbols=SYMBOLS))
