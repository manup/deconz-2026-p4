#!/usr/bin/env python3
"""The page's link to the process, as live.js keeps it: a WebSocket on /stats, opened again after a
wait; after two that never opened, a GET tells a proxy from a process that is down.

    python3 diagrams/webapp-live.py          # images/webapp-live.png
Brief: webapp-live.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
R1, R2 = 190, 360
X = {'connecting': 190, 'open': 520, 'closed': 355, 'probe': 680, 'polling': 930}

PATHS = ['webapp/js/live.js', 'webapp/js/state.js', 'src/webapp/stats_actor.c']
SYMBOLS = ['STATS_ACTOR_PUSH_MS']


def build():
    f = figure.Fig(W, 640, "THE PAGE'S LINK",
                   'a WebSocket on /stats, opened again after a wait; two that never open, and a GET asks why')
    sm = motion.States(f)
    sm.state('connecting', X['connecting'], R1, 'connecting', 'a socket asked', w=170)
    sm.state('open', X['open'], R1, 'open', 'a frame each second', w=170)
    sm.state('closed', X['closed'], R2, 'closed', 'waiting to try again', w=180)
    sm.state('probe', X['probe'], R2, 'GET /stats', 'is p4 up?', w=160)
    sm.state('polling', X['polling'], R2, 'polling', 'a GET each second', w=170)
    sm.start('connecting', 'w', 40)

    e = {}
    e['opens'] = sm.edge('connecting', 'open', 'e', 'w', label='it opens', sub='failures back to 0',
                         at=(X['connecting'] + 98, R1 - 22), room=150)
    rm = (R1 + R2) / 2.0
    e['never'] = sm.edge('connecting', 'closed', 's', 'n', off=(30, -45), via=[(X['connecting'] + 30, rm),
                                                                               (X['closed'] - 45, rm)])
    f.text(X['connecting'] + 38, rm - 22, 'never opened', 'f-msg')
    f.text(X['connecting'] + 38, rm - 8, 'one more failure', 'f-sub')
    e['closes'] = sm.edge('open', 'closed', 's', 'n', off=(0, 45), via=[(X['open'], rm), (X['closed'] + 45, rm)])
    f.text(X['open'] + 8, rm - 22, 'it closes', 'f-msg')
    f.text(X['open'] + 8, rm - 8, 'it had opened: 1 s', 'f-sub')
    e['again'] = sm.edge('closed', 'connecting', 'w', 's', off=(0, -40), via=[(X['connecting'] - 40, R2)])
    f.text(X['connecting'] - 80, R2 + 40, 'after 1 s, or 2 s after one failure', 'f-sub')
    e['ask'] = sm.edge('closed', 'probe', 'e', 'w', label='2 failed', at=(X['closed'] + 98, R2 - 8), room=60)
    e['poll'] = sm.edge('probe', 'polling', 'e', 'w', label='answered', at=(X['probe'] + 88, R2 - 22), room=80)
    f.text(X['probe'] + 88, R2 - 8, 'a proxy', 'f-sub')
    top = R1 - 70
    e['down'] = sm.edge('probe', 'connecting', 'n', 'n', off=(30, 0),
                        via=[(X['probe'] + 30, top), (X['connecting'], top)],
                        label='not answered: p4 is down; a socket again in 5 s', at=(X['connecting'] + 12, top - 6),
                        room=500)

    ry = R2 + 92
    f.group(MX, ry, W - 2 * MX, 'link', "what the page's masthead shows: connecting, open, closed, polling")
    m = motion.Motion(f, 'webapp-live', period=14)
    m.still(sm.hot('polling'))
    m.still(motion.text(MX, ry + 30, 'polling is for good: a proxy that drops the upgrade still passes a GET',
                        'f-msg'))
    m.still(motion.text(MX, ry + 48, 'the same snapshot either way, joined to a round under way or one started',
                        'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, ry + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, ry + 48, words, 'f-sub'), 0)

    def go(k, t, tr=0.3):
        m.at(t - tr, t + 0.2, motion.hotEdge(e[k]))
        m.travel(e[k], t - tr, t)

    def be(state, t0, t1):
        m.at(t0, t1, sm.hot(state))

    # behind a proxy that drops the upgrade
    be('connecting', 0.0, 0.5)
    say(0.0, 0.5, 'the page loads behind a proxy', 'a socket asked of /stats')
    go('never', 0.8)
    be('closed', 0.8, 2.8)
    say(0.5, 2.8, 'never opened', 'one failure: the next socket in 2 s')
    go('again', 3.0, 0.2)
    be('connecting', 3.0, 3.4)
    go('never', 3.7)
    be('closed', 3.7, 4.0)
    say(2.8, 4.0, 'never opened again', 'two failures: ask with a GET')
    go('ask', 4.3)
    be('probe', 4.3, 4.7)
    go('poll', 5.0)
    be('polling', 5.0, 7.6)
    say(4.0, 7.6, 'answered: p4 is up', 'the upgrade does not get through, so the page polls each second')
    # a socket that works, and p4 restarted
    be('open', 8.0, 9.6)
    say(8.0, 9.6, 'another page, no proxy', 'a frame each second on its socket')
    go('closes', 9.9)
    be('closed', 9.9, 10.9)
    say(9.6, 10.9, 'p4 restarts: the socket closes', 'it had opened: the next socket in 1 s')
    go('again', 11.1, 0.2)
    be('connecting', 11.1, 11.5)
    go('opens', 11.8)
    be('open', 11.8, 13.8)
    say(10.9, 13.8, 'open again', 'the frames resume')

    ly = f.legend(ry + 84, [('blk', 'a link'), ('now', 'polling: the page gave up on sockets'),
                            ('out', 'what moves it on')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('webapp-live', build, paths=PATHS, symbols=SYMBOLS))
