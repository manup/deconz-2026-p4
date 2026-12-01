#!/usr/bin/env python3
"""A binding round's states, played through a device's first round and the round its unbind starts.

    python3 diagrams/device-bind-round.py          # images/device-bind-round.png
Brief: device-bind-round.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/bind_round.h', 'src/device/bind_round.c', 'src/device/device_bind.c']
SYMBOLS = ['BIND_ROUND_OFF', 'BIND_ROUND_READY', 'BIND_ROUND_READ_TABLE', 'BIND_ROUND_CREATE',
           'BIND_ROUND_READ_CONFIG', 'BIND_ROUND_CONFIGURE', 'BIND_ROUND_REMOVE', 'BindRound_Start',
           'BindRound_RetryMs', 'BIND_ROUND_CHECK_MS', 'BIND_ROUND_FRESH_MS', 'BIND_ROUND_MGMT_NOT_SUPPORTED']

YO, Y1, Y2, Y3 = 128, 214, 400, 590
BUS = 270
XJ = 290
XL, XF = 36, 52            # the way back to READY: done, and failed


def build():
    f = figure.Fig(W, 900, 'A BINDING ROUND',
                   'the DDF\'s bindings made and their reports checked, one request at a time; any step that '
                   'fails ends the round (times not to scale)')
    sm = motion.States(f)
    sm.state('off', 330, YO, 'OFF', 'not started', w=150)
    sm.state('ready', 330, Y1, 'READY', 'waits for its deadline', w=190)
    sm.state('table', 640, Y1, 'READ_TABLE', 'Mgmt_Bind_req, a page', w=200)
    f.band(240, BUS + 30, W - MX - 240, 230)
    f.text(W - MX - S2, BUS + 44, 'EACH BINDING, IN TURN', 'f-cap', 'end')
    sm.state('create', 480, Y2 - 50, 'CREATE', 'not bound, or bound 30 min ago', w=210)
    sm.state('config', 710, Y2, 'READ_CONFIG', 'its reports read back', w=200)
    sm.state('configure', 955, Y2, 'CONFIGURE', 'as the DDF has them', w=170)
    sm.state('remove', 540, Y3, 'REMOVE', 'Unbind_req, a stray', w=170)
    sm.start('off', 'w', 40)

    e = {}
    e['start'] = sm.edge('off', 'ready', 's', 'n', label='BindRound_Start', at=(338, YO + 50), room=200)
    top = Y1 - 25 - 30
    e['page'] = sm.edge('table', 'table', 'n', 'n', off=(-44, 44), via=[(596, top), (684, top)])
    f.text(692, top + 12, 'the next page', 'f-sub')
    e['round'] = sm.edge('ready', 'table', 'e', 'w', label='due', at=(482, Y1 - 8), anchor='middle', room=90)

    # into the bindings: the table read, or none to read
    j = (XJ, Y2)
    e['whole'] = [(640, Y1 + 25), (640, BUS), (XJ, BUS), (XJ, Y2 - 6)]
    f.line(e['whole'], 'f-out', 'ink')
    f.text(648, BUS - 10, 'read to its end', 'f-sub')
    f.line([(330, Y1 + 25), (330, BUS)], 'f-out')
    f.text(338, BUS - 10, 'no Mgmt_Bind_req', 'f-sub')
    f.raw('<circle class="k-ink" cx="%g" cy="%g" r="6"/>' % j)

    e['create'] = [(XJ + 6, Y2), (340, Y2), (340, Y2 - 50), (380, Y2 - 50)]
    f.line(e['create'], 'f-out', 'ink')
    e['skip'] = [(340, Y2), (340, Y2 + 44), (590, Y2 + 44), (590, Y2 + 10), (610, Y2 + 10)]
    f.line(e['skip'], 'f-out', 'ink')
    e['skip'] = [(XJ + 6, Y2)] + e['skip']
    f.text(348, Y2 + 60, 'bound already', 'f-sub')
    e['bound'] = [(580, Y2 - 50), (590, Y2 - 50), (590, Y2 - 10), (610, Y2 - 10)]
    f.line(e['bound'], 'f-out', 'ink')
    f.text(598, Y2 - 30, 'bound', 'f-msg')
    e['differs'] = sm.edge('config', 'configure', 'e', 'w', off=(-10, -10), label='differs',
                           at=(840, Y2 - 18), anchor='middle', room=58)
    e['taken'] = sm.edge('configure', 'config', 'w', 'e', off=(10, 10), label='taken',
                         at=(840, Y2 + 30), anchor='middle', room=58)
    ny = Y2 + 92
    e['next'] = [(710, Y2 + 25), (710, ny), (266, ny), (266, Y2), (XJ - 6, Y2)]
    f.line(e['next'], 'f-out', 'ink')
    f.text(488, ny + 16, 'as the DDF has them: the next binding', 'f-sub', 'middle')

    # after the last binding
    by = Y3
    e['strays'] = [(XJ, Y2 + 6), (XJ, by), (455, by)]
    f.line(e['strays'], 'f-out', 'ink')
    f.text(XJ + 8, by - 30, 'after the last:', 'f-sub')
    f.text(XJ + 8, by - 16, 'strays to remove', 'f-sub')
    e['done'] = [(XJ, by), (XL, by), (XL, Y1 + 8), (235, Y1 + 8)]
    f.line(e['done'], 'f-out', 'ink')
    e['done'] = [(XJ, Y2 + 6)] + e['done']
    f.text(XL + 8, by + 16, 'none: done, the next in 1 h', 'f-sub')
    e['again'] = [(625, Y3), (1044, Y3), (1044, Y1), (740, Y1)]
    f.line(e['again'], 'f-out', 'ink')
    f.text(1036, Y3 - 8, 'removed: a new round at once', 'f-sub', 'end')
    e['refused'] = [(540, Y3 + 25), (540, Y3 + 52), (XL, Y3 + 52), (XL, by)]
    f.line(e['refused'], 'f-out')
    e['refused'] += [(XL, Y1 + 8), (235, Y1 + 8)]
    f.text(548, Y3 + 46, 'refused: done', 'f-sub')

    # failed: back to READY, later each time
    e['failed'] = [(240, BUS + 90), (XF, BUS + 90), (XF, Y1 - 8), (235, Y1 - 8)]
    f.arrow(e['failed'], back=True)
    f.text(XF + 10, BUS + 108, 'a step failed: the', 'f-sub')
    f.text(XF + 10, BUS + 122, 'round again in 5 s,', 'f-sub')
    f.text(XF + 10, BUS + 136, 'then 10, 20 ... 1 h', 'f-sub')

    # the round as the device layer holds it
    ry = Y3 + 100
    f.group(MX, ry, W - 2 * MX, 'the round', 'a step for every request, as the interview counts them')
    jx, jy = MX, ry + 34
    m = motion.Motion(f, 'device-bind-round', period=30)
    still1 = 'a first round reads every report back; a later one only those not read back within the hour'
    still2 = 'BindRound_Start makes a round due at once; a sleeper\'s waits until it is heard'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))

    tr = 0.4

    def go(edge, t, run=tr):
        m.at(t - run, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - run, t)

    def phase(state, t0, t1, mono, words):
        if state:
            m.at(t0, t1, sm.hot(state))
        m.at(t0, t1, m.text(jx, jy, mono, 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    phase('off', 0, 1.4, 'OFF', 'a DDF of two bindings to the coordinator; the interview and the match are done')
    go('start', 1.8)
    phase('ready', 1.8, 3.0, 'READY · round 1 · due now', 'a first round, due at once')
    go('round', 3.0)
    phase('table', 3.0, 4.6, 'READ_TABLE · step 1 · page 1', 'the table, a page at a time')
    go('page', 5.0)
    phase('table', 5.0, 6.6, 'READ_TABLE · step 2 · page 2', 'the last page: binding 1 not in it, binding 2 there, '
          'one stray to the coordinator')
    go('whole', 7.4, 0.8)
    go('create', 8.0, 0.6)
    phase('create', 8.0, 9.6, 'CREATE · step 3 · binding 1', 'not in the table: Bind_req')
    go('bound', 10.0)
    phase('config', 10.0, 11.6, 'READ_CONFIG · step 4 · binding 1', 'its reports read back: not as the DDF has them')
    go('differs', 12.0)
    phase('configure', 12.0, 13.6, 'CONFIGURE · step 5 · binding 1', 'Configure Reporting with the DDF\'s intervals')
    go('taken', 14.0)
    phase('config', 14.0, 15.6, 'READ_CONFIG · step 6 · binding 1', 'read back again: as the DDF has them')
    go('next', 16.4, 0.8)
    go('skip', 17.2, 0.8)
    phase('config', 17.2, 18.8, 'READ_CONFIG · step 7 · binding 2', 'bound already: its reports read back, as the DDF '
          'has them')
    go('next', 19.6, 0.8)
    go('strays', 20.2, 0.6)
    phase('remove', 20.2, 21.8, 'REMOVE · step 8', 'after the last binding: the stray removed')
    go('again', 22.6, 0.8)
    phase('table', 22.6, 24.2, 'READ_TABLE · step 9 · round 2', 'removed: a new round at once, the table read anew')
    go('whole', 25.0, 0.8)
    go('done', 25.8, 0.8)
    phase('ready', 25.8, 30.0, 'READY · next round in 1 h', 'each binding bound, each report read back within the '
          'hour: nothing asked; done')
    phase(None, 24.2, 25.8, 'round 2 · bindings 1 and 2', 'bound, made within 30 min, reports fresh: no request')

    ly = f.legend(ry + 84, [('blk', 'a state of the round'), ('out', 'as labelled'),
                            ('back', 'failed: the round again, later'), ('band', 'once per binding')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-bind-round', build, paths=PATHS, symbols=SYMBOLS))
