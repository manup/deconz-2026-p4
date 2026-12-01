#!/usr/bin/env python3
"""A visit of a device's items due: its states, played through three reads, one tried again, one busy.

    python3 diagrams/device-item-read.py          # images/device-item-read.png
Brief: device-item-read.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/item_read.h', 'src/device/item_read.c', 'src/device/device_read.c']
SYMBOLS = ['ITEM_READ_IDLE', 'ITEM_READ_SENT', 'ITEM_READ_ANSWER', 'ITEM_READ_WAIT', 'ItemRead_Visit',
           'ITEM_READ_ATTEMPTS', 'ITEM_READ_CONFIRM_WITHIN_MS', 'ITEM_READ_ANSWER_RX_ON_MS',
           'ITEM_READ_ANSWER_RX_OFF_MS', 'ItemRead_RestMs']

Y1, Y2 = 176, 346
X = {'idle': 130, 'sent': 500, 'answer': 880}
ITEMS = ['state/on', 'state/bri', 'state/ct']


def build():
    f = figure.Fig(W, 760, 'A VISIT OF THE ITEMS DUE',
                   'one Read Attributes at a time, in the DDF\'s order; each item has three attempts '
                   '(times not to scale)')
    sm = motion.States(f)
    sm.state('idle', X['idle'], Y1, 'IDLE', 'no visit', w=150)
    sm.state('sent', X['sent'], Y1, 'SENT', 'its confirm awaited, 20 s', w=210)
    sm.state('answer', X['answer'], Y1, 'ANSWER', '2 s, or 8 s asleep', w=190)
    sm.state('wait', X['sent'], Y2, 'WAIT', 'the network was full', w=210)
    sm.start('idle', 'n', 34)

    e = {}
    e['visit'] = sm.edge('idle', 'sent', 'e', 'w', off=(-10, -10), label='items due',
                         at=(300, Y1 - 18), anchor='middle', room=150)
    e['end'] = sm.edge('sent', 'idle', 'w', 'e', off=(12, 12), back=True)
    f.text(300, Y1 + 32, 'the last read, or one given', 'f-sub', 'middle')
    f.text(300, Y1 + 46, 'up with nothing answered', 'f-sub', 'middle')
    e['confirmed'] = sm.edge('sent', 'answer', 'e', 'w', off=(-10, -10), label='confirmed',
                             at=(695, Y1 - 18), anchor='middle', room=170)
    e['answered'] = sm.edge('answer', 'sent', 'w', 'e', off=(12, 12), label='answered: the next',
                            at=(695, Y1 + 36), anchor='middle', room=170)
    f.text(695, Y1 + 50, 'none in time: the same again', 'f-sub', 'middle')
    top = Y1 - 25 - 40
    e['loop'] = sm.edge('sent', 'sent', 'n', 'n', off=(-50, 50),
                        via=[(X['sent'] - 50, top), (X['sent'] + 50, top)])
    f.text(X['sent'] + 58, top - 4, 'answered before its confirm: the next', 'f-sub')
    f.text(X['sent'] + 58, top + 10, 'a failed or no confirm: the same again', 'f-sub')
    e['busy'] = sm.edge('sent', 'wait', 's', 'n', off=(-40, -40), label='busy',
                        sub='an attempt spent', at=(X['sent'] - 52, Y2 - 80), anchor='end', room=150)
    e['resend'] = sm.edge('wait', 'sent', 'n', 's', off=(40, 40), label='deadline',
                          sub='after the answer\'s wait', at=(X['sent'] + 52, Y2 - 80), room=170)

    # the visit's queue
    qy = Y2 + 90
    f.group(MX, qy, W - 2 * MX, 'the visit', 'the items due, in the DDF\'s order: the head is read, then the next')
    cy = qy + 26
    cw, cg = 180, 16
    cx = [MX + i * (cw + cg) for i in range(len(ITEMS))]
    for x, name in zip(cx, ITEMS):
        f.block(x, cy, cw, 44, name, 'zcl:attr read', center=True)
    ax = cx[-1] + cw + 24
    jx, jy = ax, cy + 16

    m = motion.Motion(f, 'device-item-read', period=24)
    still1 = 'an item given up waits for its next interval'
    still2 = 'a visit with nothing answered ends at once, and the reads rest'
    f.fits(still1, 'f-msg', W - MX - ax, 'the still readout')
    f.fits(still2, 'f-sub', W - MX - ax, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))

    def head(i, t0, t1, attempt, words):
        m.at(t0, t1, motion.rect(cx[i], cy, cw, 44, 'f-now'))
        m.at(t0, t1, motion.text(cx[i] + cw / 2.0, cy + 19, ITEMS[i], 'f-aid', 'middle'))
        m.at(t0, t1, m.text(cx[i] + cw / 2.0, cy + 35, 'attempt %d of 3' % attempt, 'f-asub', 'middle'), 0)
        m.at(t0, t1, m.text(jx, jy, 'item %d of 3 · step %s' % (i + 1, words[0]), 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words[1], 'f-sub'), 0)

    def done(i, t0, word):
        m.at(t0, 24.0, m.text(cx[i] + cw / 2.0, cy - 6, word, 'f-sub', 'middle'), 0)

    tr = 0.4

    def go(edge, t):
        m.at(t - tr, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - tr, t)

    def st(key, t0, t1):
        m.at(t0, t1, sm.hot(key))

    m.at(0, 1.4, sm.hot('idle'))
    go('visit', 1.8)
    st('sent', 1.8, 3.4)
    head(0, 1.8, 5.4, 1, ('1', 'Read Attributes sent'))
    go('confirmed', 3.8)
    st('answer', 3.8, 5.0)
    go('answered', 5.4)
    done(0, 5.4, 'answered')
    st('sent', 5.4, 7.0)
    head(1, 5.4, 9.0, 1, ('2', 'confirmed; no answer in 2 s'))
    go('confirmed', 7.4)
    st('answer', 7.4, 8.6)
    go('answered', 9.0)
    st('sent', 9.0, 10.6)
    head(1, 9.0, 13.0, 2, ('3', 'the same again, under a new step: answered'))
    go('confirmed', 11.0)
    st('answer', 11.0, 12.6)
    go('answered', 13.0)
    done(1, 13.0, 'answered')
    st('sent', 13.0, 14.2)
    head(2, 13.0, 16.2, 1, ('4', 'the network did not take it: busy'))
    go('busy', 14.6)
    st('wait', 14.6, 15.8)
    go('resend', 16.2)
    st('sent', 16.2, 17.4)
    head(2, 16.2, 20.2, 2, ('5', 'sent at the deadline; answered before its confirm'))
    go('loop', 17.8)
    st('sent', 17.8, 19.8)
    done(2, 20.2, 'answered')
    go('end', 20.2)
    m.at(20.2, 24.0, sm.hot('idle'))
    m.at(20.2, 24.0, m.text(jx, jy, 'the visit done', 'f-msg'), 0)
    m.at(20.2, 24.0, m.text(jx, jy + 20, 'the next when the tick comes back', 'f-sub'), 0)

    ly = f.legend(cy + 44 + 40, [('blk', 'a state, an item due'), ('out', 'as labelled'),
                                 ('back', 'the visit ends')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-item-read', build, paths=PATHS, symbols=SYMBOLS))
