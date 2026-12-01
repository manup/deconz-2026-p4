#!/usr/bin/env python3
"""The interview's states, played through a new device with two endpoints and a lost answer.

    python3 diagrams/device-interview.py          # images/device-interview.png
Brief: device-interview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072

PATHS = ['src/device/interview.h', 'src/device/interview.c', 'src/device/device_interview.c']
SYMBOLS = ['INTERVIEW_IDLE', 'INTERVIEW_NODE_DESC', 'INTERVIEW_ACTIVE_EP', 'INTERVIEW_SIMPLE_DESC',
           'INTERVIEW_BASIC', 'INTERVIEW_READ', 'INTERVIEW_DONE', 'INTERVIEW_FAILED', 'INTERVIEW_EV_START',
           'INTERVIEW_ATTEMPTS', 'Interview_Handle']

Y1, Y2 = 172, 352
X = {'idle': 110, 'node': 340, 'active': 600, 'simple': 880}
BUS = 262                  # the shortcuts to DONE
UNDER = 418                # nothing to read
SW = 172


def build():
    f = figure.Fig(W, 760, 'A NEW DEVICE\'S INTERVIEW',
                   'one request out at a time; each state asks again after a failed attempt, three in all '
                   '(times not to scale)')
    sm = motion.States(f)
    sm.state('idle', X['idle'], Y1, 'IDLE', 'never asked', w=130)
    sm.state('node', X['node'], Y1, 'NODE_DESC', 'Node_Desc_req', w=SW)
    sm.state('active', X['active'], Y1, 'ACTIVE_EP', 'Active_EP_req', w=SW)
    sm.state('simple', X['simple'], Y1, 'SIMPLE_DESC', 'Simple_Desc_req, each', w=184)
    sm.state('basic', X['simple'], Y2, 'BASIC', 'manufacturer, model', w=184)
    sm.state('read', X['active'], Y2, 'READ', 'what a matchexpr reads', w=SW + 16)
    sm.state('done', X['node'], Y2, 'DONE', 'the match runs next', w=SW)
    sm.state('failed', X['idle'], Y2, 'FAILED', 'asked again if heard', w=150)
    sm.start('idle', 'n', 34)

    e = {}
    e['start'] = sm.edge('idle', 'node', 'e', 'w', off=(-8, -8), label='START',
                         at=((X['idle'] + 65 + X['node'] - 86) / 2.0, Y1 - 16), anchor='middle', room=80)
    e['node'] = sm.edge('node', 'active', 'e', 'w', label='answered', at=(470, Y1 - 8), anchor='middle', room=80)
    e['active'] = sm.edge('active', 'simple', 'e', 'w', label='answered', at=(737, Y1 - 8), anchor='middle',
                          room=96)
    top = Y1 - 25 - 34
    e['loop'] = sm.edge('simple', 'simple', 'n', 'n', off=(-44, 44),
                        via=[(X['simple'] - 44, top), (X['simple'] + 44, top)],
                        label='the next endpoint', at=(X['simple'], top - 6), anchor='middle', room=160)
    e['basic'] = sm.edge('simple', 'basic', 's', 'n', off=(50, 50))
    f.fits('one serves Basic', 'f-sub', W - MX - (X['simple'] + 58), 'its label')
    f.text(X['simple'] + 58, BUS - 4, 'the last, and', 'f-sub')
    f.text(X['simple'] + 58, BUS + 10, 'one serves Basic', 'f-sub')
    e['read'] = sm.edge('basic', 'read', 'w', 'e', label='to read', at=(737, Y2 - 8), anchor='middle',
                        room=96)
    e['done'] = sm.edge('read', 'done', 'w', 'e', label='all read', at=(470, Y2 - 8), anchor='middle', room=80)
    rtop = Y2 - 25 - 30
    e['rloop'] = sm.edge('read', 'read', 'n', 'n', off=(-44, 44),
                         via=[(X['active'] - 44, rtop), (X['active'] + 44, rtop)])
    f.text(X['active'] + 52, rtop + 12, 'the next item', 'f-sub')

    # the shortcuts to DONE, on one line
    dx = X['node'] + 40
    e['noep'] = [(X['active'], Y1 + 25), (X['active'], BUS), (dx, BUS), (dx, Y2 - 25)]
    f.line(e['noep'], 'f-out', 'ink')
    f.text(X['active'] + 8, BUS - 22, 'no endpoints', 'f-sub')
    e['nobasic'] = [(X['simple'] - 50, Y1 + 25), (X['simple'] - 50, BUS), (X['active'], BUS)]
    f.line(e['nobasic'], 'f-out')
    e['nobasic'] += [(dx, BUS), (dx, Y2 - 25)]
    f.text(X['simple'] - 58, BUS - 22, 'none serves Basic', 'f-sub', 'end')
    e['noread'] = [(X['simple'], Y2 + 25), (X['simple'], UNDER), (X['node'], UNDER), (X['node'], Y2 + 25)]
    f.line(e['noread'], 'f-out', 'ink')
    f.text((X['simple'] + X['node']) / 2.0, UNDER + 16, 'nothing to read before the match', 'f-sub', 'middle')

    # failed, from any state that asks; started again from there
    fy = Y2 + 25
    f.line([(X['idle'], fy + 44), (X['idle'], fy + 2)], 'f-out', 'ink')
    f.text(X['idle'], fy + 60, 'the 3rd attempt failed,', 'f-sub', 'middle')
    f.text(X['idle'], fy + 74, 'in any state that asks', 'f-sub', 'middle')
    fx = X['idle'] + 40
    e['again'] = [(fx, Y2 - 25), (fx, BUS + 14), (X['node'] - 40, BUS + 14), (X['node'] - 40, Y1 + 25)]
    f.line(e['again'], 'f-out', 'ink')
    f.text(fx + 8, BUS + 6, 'START again', 'f-sub')

    # what the device layer holds, as the interview goes
    ry = 520
    f.group(MX, ry, W - 2 * MX, 'the interview', 'its step counts every request sent; an event of another '
            'step is dropped')
    jx, jy = MX, ry + 34
    m = motion.Motion(f, 'device-interview', period=27)
    still1 = 'step 1 ... 7: one request each, attempt 1 of 3 on entering a state'
    still2 = 'two endpoints, Basic on the first, one item a matchexpr reads: seven requests, one sent twice'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(sm.hot('done'))
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))

    tr = 0.4

    def go(edge, t):
        m.at(t - tr, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - tr, t)

    def phase(state, t0, t1, mono, words):
        m.at(t0, t1, sm.hot(state))
        m.at(t0, t1, m.text(jx, jy, mono, 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    phase('idle', 0, 1.6, 'step 0 · IDLE', 'a new device announces itself: START')
    go('start', 1.6)
    phase('node', 1.6, 4.4, 'step 1 · NODE_DESC · attempt 1 of 3', 'sent and confirmed; answered: its node descriptor')
    go('node', 4.4)
    phase('active', 4.4, 7.0, 'step 2 · ACTIVE_EP · attempt 1 of 3', 'answered: two endpoints')
    go('active', 7.0)
    phase('simple', 7.0, 9.8, 'step 3 · SIMPLE_DESC · endpoint 1 of 2 · attempt 1 of 3',
          'confirmed; no answer within 10 s: the deadline costs an attempt')
    m.at(9.8, 12.4, sm.hot('simple'))
    m.at(9.8, 12.4, m.text(jx, jy, 'step 4 · SIMPLE_DESC · endpoint 1 of 2 · attempt 2 of 3', 'f-msg'), 0)
    m.at(9.8, 12.4, m.text(jx, jy + 20, 'asked again under a new step; answered: it serves Basic', 'f-sub'), 0)
    go('loop', 12.4)
    phase('simple', 12.4, 15.0, 'step 5 · SIMPLE_DESC · endpoint 2 of 2 · attempt 1 of 3',
          'the next endpoint, its own three attempts; answered')
    go('basic', 15.0)
    phase('basic', 15.0, 17.8, 'step 6 · BASIC · attempt 1 of 3',
          'manufacturer name and model read; its DDFs\' matchexprs name one item')
    go('read', 17.8)
    phase('read', 17.8, 20.6, 'step 7 · READ · item 1 of 1 · attempt 1 of 3', 'answered: the item is set')
    go('done', 20.6)
    phase('done', 20.6, 27.0, 'step 7 · DONE', 'every question answered: the device goes to the match')

    ly = f.legend(ry + 84, [('blk', 'a state of the interview'), ('out', 'answered, or as labelled'),
                            ('amb', 'done: what the match waits for')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-interview', build, paths=PATHS, symbols=SYMBOLS))
