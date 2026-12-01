#!/usr/bin/env python3
"""A state change's states, played through a write the device's first report does not confirm.

    python3 diagrams/device-state-change.py          # images/device-state-change.png
Brief: device-state-change.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/state_change.h', 'src/device/state_change.c', 'src/device/device_request.c']
SYMBOLS = ['STATE_CHANGE_CALL', 'STATE_CHANGE_WRITING', 'STATE_CHANGE_SYNC', 'STATE_CHANGE_READ',
           'STATE_CHANGE_READING', 'STATE_CHANGE_SENDING', 'STATE_CHANGE_FINISHED', 'STATE_CHANGE_FAILED',
           'STATE_CHANGE_REFUSED', 'STATE_CHANGE_CANCELLED', 'STATE_CHANGE_REPLACED', 'STATE_CHANGE_GONE',
           'StateChange_Start', 'STATE_CHANGE_STATE_MS', 'STATE_CHANGE_TIMEOUT_MS', 'STATE_CHANGE_CONFIRM_WITHIN_MS']

Y1, Y2 = 200, 370
X = {'call': 150, 'writing': 450, 'sync': 790}


def build():
    f = figure.Fig(W, 820, 'A REQUEST SEEN THROUGH',
                   'written, then the values awaited; a target not at its value is written again, one unheard '
                   'is read back')
    sm = motion.States(f)
    sm.state('call', X['call'], Y1, 'CALL', 'a write due', w=150)
    sm.state('writing', X['writing'], Y1, 'WRITING', 'its confirm, 20 s', w=190)
    sm.state('sync', X['sync'], Y1, 'SYNC', 'the values awaited, 5 s', w=210)
    sm.state('sending', X['call'], Y2, 'SENDING', 'a command\'s frame', w=150)
    sm.state('reading', X['writing'], Y2, 'READING', 'its confirm, 20 s', w=190)
    sm.state('read', X['sync'], Y2, 'READ', 'a read due', w=210)
    sm.start('call', 'w', 40)
    f.text(MX, Y1 - 40, 'StateChange_Start', 'f-msg')

    e = {}
    e['write'] = sm.edge('call', 'writing', 'e', 'w', off=(-10, -10), label='turn', at=(300, Y1 - 18),
                         anchor='middle', room=120)
    e['more'] = sm.edge('writing', 'call', 'w', 'e', off=(12, 12), label='another due', sub='or not sent',
                        at=(300, Y1 + 30), anchor='middle', room=120)
    e['written'] = sm.edge('writing', 'sync', 'e', 'w', label='the last confirmed', at=(615, Y1 - 8),
                           anchor='middle', room=135)
    top = Y1 - 25 - 52
    e['again'] = sm.edge('sync', 'call', 'n', 'n', off=(-40, 30),
                         via=[(X['sync'] - 40, top), (X['call'] + 30, top)],
                         label='5 s passed: one heard not at its value: written again',
                         at=(X['call'] + 42, top - 6), room=600)
    e['unheard'] = sm.edge('sync', 'read', 's', 'n', off=(40, 40), label='5 s passed:',
                           sub='one unheard: read', at=(X['sync'] + 48, Y1 + 72), room=140)
    e['turnr'] = sm.edge('read', 'reading', 'w', 'e', label='turn', at=(620, Y2 - 8), anchor='middle',
                         room=120)
    mid = (Y1 + Y2) / 2.0 + 6
    e['readback'] = sm.edge('reading', 'sync', 'n', 's', off=(40, -50),
                            via=[(X['writing'] + 40, mid), (X['sync'] - 50, mid)])
    f.text(X['writing'] + 48, mid - 8, 'confirmed: the values awaited again', 'f-sub')
    e['send'] = sm.edge('call', 'sending', 's', 'n', off=(-30, -30), label='turn',
                        sub='its frames first', at=(X['call'] - 38, mid + 4), anchor='end', room=110)
    e['sent'] = sm.edge('sending', 'call', 'n', 's', off=(30, 30), label='confirmed',
                        at=(X['call'] + 38, mid + 4), room=110)
    low, east = Y2 + 52, X['sync'] + 105 + 105
    e['sentall'] = sm.edge('sending', 'sync', 's', 'e', via=[(X['call'], low), (east, low), (east, Y1)],
                           label='the last frame confirmed, nothing to write', at=(X['call'] + 12, low + 18),
                           room=420)

    # the result, which ends it from any state
    ry = Y2 + 104
    f.group(MX, ry, W - 2 * MX, 'the result', 'from any state, at once')
    by = ry + 24
    bw = (W - 2 * MX - 3 * 16) / 4.0
    res = [('FINISHED', 'every target heard at its value', 'blk'),
           ('FAILED', '180 s after the start', 'blk'),
           ('REFUSED', 'a status not SUCCESS', 'blk'),
           ('CANCELLED, REPLACED, GONE', 'ended from outside', 'blk')]
    bx = [MX + i * (bw + 16) for i in range(4)]
    for x, (name, sub, kind) in zip(bx, res):
        f.block(x, by, bw, 48, name, sub, kind)

    # what the change holds
    gy = by + 48 + 48
    f.group(MX, gy, W - 2 * MX, 'config/heatsetpoint',
            'PUT /sensors/7/config {"heatsetpoint": 2200}, its one target')
    jx, jy = MX, gy + 34
    m = motion.Motion(f, 'device-state-change', period=14)
    still1 = 'target 2200 · heard 2150, a report from before the write · written again · heard 2200'
    still2 = 'the change ends the moment every target is heard at its value'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))
    m.still(motion.rect(bx[0], by, bw, 48, 'f-amb') + motion.text(bx[0] + 12, by + 21, 'FINISHED', 'f-aid') +
            motion.text(bx[0] + 12, by + 37, 'every target heard at its value', 'f-asub'))

    tr = 0.3

    def go(edge, t):
        m.at(t - tr, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - tr, t)

    def say(t0, t1, mono, words):
        m.at(t0, t1, m.text(jx, jy, mono, 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    say(0, 1.0, 'target 2200 · not heard since', 'the request taken: its change started')
    m.at(0.3, 1.0, motion.hotEdge([(X['call'] - 115, Y1), (X['call'] - 75, Y1)]))
    m.at(1.0, 1.6, sm.hot('call'))
    say(1.0, 1.6, 'target 2200 · CALL', 'the device may be sent to: its turn')
    go('write', 1.6)
    m.at(1.6, 2.2, sm.hot('writing'))
    say(1.6, 2.2, 'target 2200 · WRITING', 'Write Attributes sent; its confirm comes back')
    go('written', 2.2)
    m.at(2.2, 7.2, sm.hot('sync'))
    m.steps(2.2, 1.0, [m.text(X['sync'] + 10, Y1 - 34, 'awaited: %d s' % s, 'f-num') for s in (5, 4, 3, 2, 1)])
    say(2.2, 3.4, 'target 2200 · not heard', 'the values awaited')
    say(3.4, 7.2, 'target 2200 · heard 2150 · not at its value', 'a report the device sent before the write: '
        'no verdict until the wait is over')
    go('again', 7.2)
    m.at(7.2, 7.8, sm.hot('call'))
    say(7.2, 7.8, 'target 2200 · CALL', 'heard not at its value: written again')
    go('write', 7.8)
    m.at(7.8, 8.4, sm.hot('writing'))
    say(7.8, 8.4, 'target 2200 · WRITING', 'the second write; confirmed')
    go('written', 8.4)
    m.at(8.4, 9.6, sm.hot('sync'))
    m.steps(8.4, 1.0, [m.text(X['sync'] + 10, Y1 - 34, 'awaited: %d s' % s, 'f-num') for s in (5,)])
    m.at(9.4, 9.6, m.text(X['sync'] + 10, Y1 - 34, 'awaited: 4 s', 'f-num'), 0)
    say(8.4, 9.6, 'target 2200 · not heard', 'the values awaited')
    m.at(9.6, 14.0, motion.rect(bx[0] - 3, by - 3, bw + 6, 54, 'f-now', rx=3))
    m.at(9.6, 14.0, motion.text(bx[0] + 12, by + 21, 'FINISHED', 'f-aid'))
    m.at(9.6, 14.0, motion.text(bx[0] + 12, by + 37, 'every target heard at its value', 'f-asub'))
    say(9.6, 14.0, 'target 2200 · heard 2200 · at its value', 'the device reports 2200: FINISHED, the request '
        'answered')

    keys = [('blk', 'a state, a result'), ('out', 'as labelled')]
    ly = f.legend(jy + 56, keys)
    # amber is the hoped-for result in the still, the state it is in while it plays: one meaning at a time
    lx = MX + sum(18 + S2 + figure.textW(w, 'f-sub') + figure.S5 for _, w in keys)

    def key(cls, words):
        return motion.rect(lx, ly - 9, 18, 12, cls, rx=1) + m.text(lx + 18 + S2, ly, words, 'f-sub')

    m.still(key('f-amb', 'the result a request hopes for'))
    m.at(0, m.period, key('f-now', 'the state it is in, then its result'))
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-state-change', build, paths=PATHS, symbols=SYMBOLS))
