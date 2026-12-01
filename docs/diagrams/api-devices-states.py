#!/usr/bin/env python3
"""An open request's states, as GET shows them, and what moves it between them; played through
an off whose report was lost.

    python3 diagrams/api-devices-states.py          # images/api-devices-states.png
Brief: api-devices-states.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/state_change.c', 'src/device/state_change.h', 'src/device/device_request.c',
         'src/rest/rest_devices.c']
SYMBOLS = ['STATE_CHANGE_CALL', 'STATE_CHANGE_READ', 'STATE_CHANGE_SENDING', 'STATE_CHANGE_WRITING',
           'STATE_CHANGE_SYNC', 'STATE_CHANGE_READING', 'STATE_CHANGE_FINISHED', 'STATE_CHANGE_FAILED',
           'STATE_CHANGE_STATE_MS', 'STATE_CHANGE_TIMEOUT_MS', 'DEVICE_AWAKE_MS', 'queued', 'sending', 'verifying',
           'reading', 'handled']


def build():
    f = figure.Fig(W, 760, 'AN OPEN REQUEST\'S STATES',
                   'played through an off whose report was lost: the 5 s wait at its length, the rest not to scale')
    row1 = f.top + 124
    row2 = row1 + 130
    X = {'queued': 190, 'sending': 440, 'verifying': 690, 'end': 960}
    f.band(66, row1 - 112, 760, row2 - row1 + 162, 'OPEN: GET READS IT, DELETE CANCELS IT')

    sm = motion.States(f)
    sm.state('queued', X['queued'], row1, 'queued', 'a send or a read due', w=170)
    sm.state('sending', X['sending'], row1, 'sending', 'its confirm awaited', w=170)
    sm.state('verifying', X['verifying'], row1, 'verifying', 'values awaited, 5 s', w=170)
    sm.state('reading', X['sending'], row2, 'reading', 'its confirm awaited', w=170)
    sm.state('finished', X['end'], row1, 'finished', 'every target heard', w=150)
    sm.state('failed', X['end'], row2, 'failed', '180 s after the POST', w=150)

    e = {}
    e['send'] = sm.edge('queued', 'sending', 'e', 'w', label='its turn', at=(315, row1 - 8), anchor='middle',
                        room=70)
    e['conf'] = sm.edge('sending', 'verifying', 'e', 'w', label='confirmed', at=(565, row1 - 8), anchor='middle',
                        room=74)
    e['fin'] = sm.edge('verifying', 'finished', 'e', 'w', label='at its value', at=(830, row1 - 8), anchor='middle',
                       room=104)
    top = row1 - 56
    e['again'] = sm.edge('verifying', 'queued', 'n', 'n', off=(0, 0),
                         via=[(X['verifying'], top), (X['queued'], top)],
                         label='the wait over, a target not at its value', at=(X['queued'] + 12, top - 6),
                         room=480)
    e['read'] = sm.edge('queued', 'reading', 's', 'w', via=[(X['queued'], row2)], label='its turn',
                        at=(X['queued'] + 10, row2 - 8), room=80)
    e['readc'] = sm.edge('reading', 'verifying', 'e', 's', via=[(X['verifying'], row2)], label='confirmed',
                         at=(X['verifying'] - 12, row2 - 8), anchor='end', room=100)
    e['fail'] = [(826, row2), (X['end'] - 77, row2)]
    f.arrow(e['fail'])
    sm.start('queued', 'w', 44)
    f.text(MX + 6, row1 - 14, 'POST', 'f-msg')
    f.text(X['queued'] + 12, row1 + 44, 'a sleeper: only within 8 s of being heard', 'f-sub')
    f.fits('a sleeper: only within 8 s of being heard', 'f-sub', 300, 'the queued note')

    # what GET answers meanwhile
    ry = row2 + 84
    f.group(MX, ry, W - 2 * MX, 'GET …/devices/requests/1', 'what it answers')
    jy = ry + 30
    m = motion.Motion(f, 'api-devices-states', period=15)
    m.still(sm.hot('verifying'))
    m.still(motion.text(MX, jy, '{"id": 1, "state": "queued", "sending", "verifying" or "reading", "targets": '
                        '[{"item": "state/on", "value": false, "verified": "unknown"}]}', 'f-msg'))
    m.still(motion.text(MX, jy + 20, 'once it has ended: 404, and its handled event has come with the result', 'f-sub'))
    f.fits('{"id": 1, "state": "queued", "sending", "verifying" or "reading", "targets": '
           '[{"item": "state/on", "value": false, "verified": "unknown"}]}', 'f-msg', W - 2 * MX, 'the readout')

    def get(state, verified='unknown'):
        return m.text(MX, jy, '{"id": 1, "state": "%s", "targets": [{"item": "state/on", "value": false, '
                      '"verified": "%s"}]}' % (state, verified), 'f-msg')

    def say(t0, t1, words):
        m.at(t0, t1, m.text(MX, jy + 20, words, 'f-sub'), 0)

    def go(edge, t):
        m.at(t - 0.4, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - 0.4, t)

    m.at(0.4, 1.4, sm.hot('queued'))
    m.at(0.4, 1.4, get('queued'), 0)
    say(0.4, 1.4, 'POST …/commands [{"command": "off"}]: id 1, its send due')
    go('send', 1.4)
    m.at(1.4, 2.2, sm.hot('sending'))
    m.at(1.4, 2.2, get('sending'), 0)
    say(1.4, 2.2, 'the Off frame sent, its confirm awaited')
    go('conf', 2.2)
    m.at(2.2, 7.2, sm.hot('verifying'))
    m.at(2.2, 7.2, get('verifying'), 0)
    m.steps(2.2, 1.0, [m.text(MX, jy + 20, 'the plug\'s report awaited: %d s left' % s, 'f-sub')
                       for s in (5, 4, 3, 2, 1)])
    go('again', 7.6)
    m.at(7.6, 8.2, sm.hot('queued'))
    m.at(7.6, 8.2, get('queued'), 0)
    say(7.6, 8.2, 'no report came: state/on is read')
    go('read', 8.6)
    m.at(8.6, 9.4, sm.hot('reading'))
    m.at(8.6, 9.4, get('reading'), 0)
    say(8.6, 9.4, 'the read sent, its confirm awaited')
    go('readc', 9.8)
    m.at(9.8, 10.6, sm.hot('verifying'))
    m.at(9.8, 10.6, get('verifying'), 0)
    say(9.8, 10.6, 'the read\'s answer awaited')
    go('fin', 11.0)
    m.at(11.0, 15.0, sm.hot('finished'))
    m.at(11.0, 15.0, m.text(MX, jy, '404; on the socket: {"e": "handled", "id": 1, "result": "finished", ... '
                            '"verified": "synced" ...}', 'f-msg'), 0)
    say(11.0, 15.0, 'state/on heard false: finished, its handled event sent once, the request forgotten')

    ly = f.legend(jy + 50, [('blk', 'a state GET shows, or a result'), ('band', 'open'),
                            ('now', 'where it is'), ('out', 'what moves it')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-devices-states', build, paths=PATHS, symbols=SYMBOLS))
