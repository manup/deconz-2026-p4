#!/usr/bin/env python3
"""A light's state change after the answer: its command sent, its value heard, read, sent again.

    python3 diagrams/api-lights-statechange.py          # images/api-lights-statechange.png
Brief: api-lights-statechange.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/state_change.c', 'src/device/state_change.h', 'src/device/device_request.c']
SYMBOLS = ['STATE_CHANGE_CALL', 'STATE_CHANGE_SENDING', 'STATE_CHANGE_SYNC', 'STATE_CHANGE_READ',
           'STATE_CHANGE_READING', 'STATE_CHANGE_FINISHED', 'STATE_CHANGE_FAILED', 'STATE_CHANGE_REFUSED',
           'STATE_CHANGE_STATE_MS', 'STATE_CHANGE_TIMEOUT_MS', 'STATE_CHANGE_CONFIRM_WITHIN_MS',
           'Device_RequestCommands', 'StateChange_Handle']

R1, R2 = 196, 332
X = {'call': 96, 'send': 316, 'sync': 590, 'read': 590, 'reading': 812}
RX, RW = 920, 128               # the results' column


def build():
    f = figure.Fig(W, 700, 'A LIGHT\'S CHANGE, AFTER THE ANSWER',
                   'its command sent, then its value waited for; read when not heard as sent, sent again when the read disagrees')
    sm = motion.States(f)
    sm.state('call', X['call'], R1, 'queued', 'a send due', w=124)
    sm.state('send', X['send'], R1, 'sending', 'its confirm waited for', w=170)
    sm.state('sync', X['sync'], R1, 'verifying', 'the value waited for', w=170)
    sm.state('read', X['read'], R2, 'queued', 'a read due', w=140)
    sm.state('reading', X['reading'], R2, 'reading', 'its confirm waited for', w=170)
    sm.start('call', 'w', 30)

    def result(y, name, sub, kind='blk'):
        f.block(RX, y - 24, RW, 48, name, sub, kind)

    result(R1, 'finished', 'at its value: done')
    result(R2 + 40, 'refused', 'not SUCCESS')
    result(R2 + 104, 'failed', 'after 180 s')

    e = {}
    e['send'] = sm.edge('call', 'send', 'e', 'w', off=(-10, -10), label='turn', at=(X['call'] + 80, R1 - 18),
                        room=60)
    e['unsent'] = sm.edge('send', 'call', 'w', 'e', off=(12, 12), back=True, label='not sent, or',
                          sub='20 s, no confirm', at=(X['call'] + 70, R1 + 44), room=110)
    e['sync'] = sm.edge('send', 'sync', 'e', 'w', label='confirmed', at=(X['send'] + 85 + 30, R1 - 8),
                        anchor='start', room=70)
    e['done'] = [sm.port('sync', 'e', -10), (RX - 2, R1 - 10)]
    f.line(e['done'], 'f-out', 'ink')
    f.text(X['sync'] + 95, R1 - 18, 'heard at its value, any time', 'f-msg')
    e['read'] = sm.edge('sync', 'read', 's', 'n', off=(-30, -30), label='5 s, not heard',
                        sub='at its value', at=(X['sync'] - 40, R1 + 62), anchor='end', room=150)
    e['reading'] = sm.edge('read', 'reading', 'e', 'w', label='turn', at=(X['read'] + 92, R2 - 8),
                           anchor='start', room=40)
    e['back'] = sm.edge('reading', 'sync', 'n', 'e', off=(0, 10), via=[(X['reading'], R1 + 10)],
                        label='confirmed', at=(X['reading'] + 8, R2 - 54), room=90)
    top = R1 - 72
    e['again'] = sm.edge('sync', 'call', 'n', 'n', off=(0, 0), via=[(X['sync'], top), (X['call'], top)],
                         label='5 s after a read, still not at its value: sent again',
                         at=(X['call'] + 12, top - 6), room=440)

    # what ends a change from any state
    bx = RX - 22
    f.line([(bx, R2 + 10), (bx, R2 + 104)], 'f-out')
    f.line([(bx, R2 + 40), (RX - 2, R2 + 40)], 'f-out', 'ink')
    f.line([(bx, R2 + 104), (RX - 2, R2 + 104)], 'f-out', 'ink')
    f.text(bx - 6, R2 + 66, 'from any', 'f-sub', 'end')
    f.text(bx - 6, R2 + 80, 'state', 'f-sub', 'end')

    # the readout: what the client reads meanwhile
    ry = R2 + 160
    f.group(MX, ry, W - 2 * MX, 'GET /lights/5', 'state.bri as the light last said it; a changed event when it changes')
    jx, jy = MX, ry + 32
    m = motion.Motion(f, 'api-lights-statechange', period=27)
    # the result a request hopes for, as device-state-change marks it; in motion the state it is in
    m.still(motion.rect(RX, R1 - 24, RW, 48, 'f-amb') + motion.text(RX + 12, R1 - 3, 'finished', 'f-aid') +
            motion.text(RX + 12, R1 + 13, 'at its value: done', 'f-asub'))
    m.still(motion.text(jx, jy, '"bri": 180  until the light says 254, then  "bri": 254', 'f-msg'))
    m.still(motion.text(jx, jy + 20, 'the PUT was answered before any of this: [{"success": {"/lights/5/state/bri": 254}}]',
                        'f-sub'))

    def bri(v, t0, t1):
        m.at(t0, t1, m.text(jx, jy, '"bri": %d' % v, 'f-msg'), 0)

    def say(t0, t1, words):
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    def go(edge, t, k=0.35):
        m.at(t - k, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - k, t)

    def done(t0, t1):
        m.at(t0, t1, motion.rect(RX, R1 - 24, RW, 48, 'f-now') + motion.text(RX + 12, R1 - 3, 'finished', 'f-aid') +
             motion.text(RX + 12, R1 + 13, 'at its value: done', 'f-asub'))

    # a report lost: read back, the read's answer at its value
    m.at(0, 0.8, sm.hot('call'))
    say(0, 1.6, 'PUT {"bri": 254}, answered at once; Move to Level due at the light\'s next turn')
    bri(180, 0, 8.0)
    go('send', 0.8)
    m.at(0.8, 1.6, sm.hot('send'))
    go('sync', 1.6)
    m.at(1.6, 6.6, sm.hot('sync'))
    say(1.6, 6.6, 'its APS confirm came: the report waited for, 5 s; it is lost on its way')
    go('read', 6.6)
    m.at(6.6, 7.0, sm.hot('read'))
    go('reading', 7.0)
    m.at(7.0, 7.6, sm.hot('reading'))
    say(6.6, 8.0, 'not heard: state/bri read')
    go('back', 7.6)
    m.at(7.6, 8.0, sm.hot('sync'))
    go('done', 8.0, 0.3)
    done(8.0, 10.4)
    bri(254, 8.0, 10.4)
    say(8.0, 10.4, 'the read\'s answer says 254: finished, and the changed event tells it')

    # the light missed it: its report and the read both say 180, so it is sent again
    m.at(10.4, 11.2, sm.hot('call'))
    say(10.4, 12.1, 'PUT {"bri": 254} again, from 180')
    bri(180, 10.4, 24.5)
    go('send', 11.2)
    m.at(11.2, 12.1, sm.hot('send'))
    go('sync', 12.1)
    m.at(12.1, 17.1, sm.hot('sync'))
    say(12.1, 17.1, 'confirmed, but the light missed it: its report says 180, no event, 5 s waited')
    go('read', 17.1)
    m.at(17.1, 17.5, sm.hot('read'))
    go('reading', 17.5)
    m.at(17.5, 18.1, sm.hot('reading'))
    go('back', 18.1)
    m.at(18.1, 23.1, sm.hot('sync'))
    say(17.1, 23.1, 'read back, in case the report was stale: it says 180 too; 5 s waited again')
    go('again', 23.1, 0.6)
    m.at(23.1, 23.5, sm.hot('call'))
    say(23.1, 24.5, 'sent again')
    go('send', 23.5)
    m.at(23.5, 24.1, sm.hot('send'))
    go('sync', 24.1)
    m.at(24.1, 24.5, sm.hot('sync'))
    go('done', 24.5, 0.3)
    done(24.5, 27.0)
    bri(254, 24.5, 27.0)
    say(24.5, 27.0, 'its report says 254: finished')

    keys = [('blk', 'a state, a result'), ('out', 'what moves it'), ('back', 'its send tried again')]
    ly = f.legend(jy + 52, keys)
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
    sys.exit(figure.main('api-lights-statechange', build, paths=PATHS, symbols=SYMBOLS))
