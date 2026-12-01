#!/usr/bin/env python3
"""deCONZ v2's change events: the items a core message sets marked per light or sensor and part,
told once the message is done, one event per part, and one the same as its last left out.

    python3 diagrams/rest-changes.py          # images/rest-changes.png
Brief: rest-changes.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
XA, AW = MX + 12, 170
XB, BW = 262, 170
XC, CW = 474, 196
XG, GW = 716, 140         # the question
XD, DW = 904, 144         # its two ends
BH, BG = 46, 14

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_lights.c', 'src/rest/rest_groups.c']
SYMBOLS = ['REST_M_CHANGES', 'REST_PART_STATE', 'REST_PART_CONFIG', 'REST_PART_ATTR', 'MODEL_EVENT_ITEM_CHANGED',
           'DcFnv1a_64']


def build():
    f = figure.Fig(W, 560, 'CHANGE EVENTS',
                   'items marked while the core\'s message runs, told once it is done: one event a part, '
                   'none that says nothing new')
    top = f.top + 40
    ya = [top + i * (BH + BG) for i in range(3)]
    yb = ya[1]
    bot = ya[2] + BH
    f.band(MX, top - 30, AW + 24, bot + 12 - (top - 30), "ONE CORE MESSAGE")
    for y, item in zip(ya, ('state/on', 'state/bri', 'state/ct')):
        f.block(XA, y, AW, BH, item, 'light 3: changed')
    f.text(XB, top - 12, 'marked', 'f-cap')
    f.block(XB, yb, BW, BH, 'light 3', 'parts: state', 'blk')
    f.text(XC, top - 12, 'told', 'f-cap')
    yc1, yc2 = ya[0] + (BH + BG) / 2.0, ya[1] + (BH + BG) / 2.0
    f.block(XC, yc1, CW, BH, 'light 3, state', 'its changed event')
    f.block(XC, yc2, CW, BH, 'group 5, state', 'all_on, any_on: a group of it')
    f.block(XG, yb, GW, BH, 'as last told?', 'its text\'s hash', 'tag')
    f.block(XD, yc1, DW, BH, 'queued', 'sent when lent a place', 'blk')
    f.rect(XD, yc2, DW, BH, 'f-fail', rx=2)
    f.text(XD + 12, yc2 + BH / 2.0 - 3, 'left out', 'f-id')
    f.text(XD + 12, yc2 + BH / 2.0 + 13, 'it says nothing new', 'f-sub')

    e = {}
    for i, y in enumerate(ya):
        pts = [(XA + AW + 2, y + BH / 2.0), (XA + AW + 28, y + BH / 2.0), (XA + AW + 28, yb + BH / 2.0),
               (XB - 2, yb + BH / 2.0)]
        f.line(pts, 'f-out', 'ink' if i == 1 else None)
        e['item%d' % i] = pts
    xm = XB + BW + 30
    e['tell'] = [(XB + BW + 2, yb + BH / 2.0), (xm, yb + BH / 2.0)]
    f.line(e['tell'], 'f-out')
    f.line([(xm, yc1 + BH / 2.0), (xm, yc2 + BH / 2.0)], 'f-out')
    e['t1'] = e['tell'] + [(xm, yc1 + BH / 2.0), (XC - 2, yc1 + BH / 2.0)]
    e['t2'] = e['tell'] + [(xm, yc2 + BH / 2.0), (XC - 2, yc2 + BH / 2.0)]
    f.arrow([(xm, yc1 + BH / 2.0), (XC - 2, yc1 + BH / 2.0)])
    f.arrow([(xm, yc2 + BH / 2.0), (XC - 2, yc2 + BH / 2.0)])
    f.text(XB, yb + BH + 18, 'REST_M_CHANGES, behind the', 'f-sub')
    f.text(XB, yb + BH + 32, 'message on the core queue', 'f-sub')
    xg = XC + CW + 22
    e['g1'] = [(XC + CW + 2, yc1 + BH / 2.0), (xg, yc1 + BH / 2.0), (xg, yb + BH / 2.0), (XG - 2, yb + BH / 2.0)]
    e['g2'] = [(XC + CW + 2, yc2 + BH / 2.0), (xg, yc2 + BH / 2.0), (xg, yb + BH / 2.0), (XG - 2, yb + BH / 2.0)]
    f.line(e['g1'], 'f-out')
    f.line(e['g2'], 'f-out', 'ink')
    xo = XG + GW + 22
    e['q'] = [(XG + GW + 2, yb + BH / 2.0), (xo, yb + BH / 2.0), (xo, yc1 + BH / 2.0), (XD - 2, yc1 + BH / 2.0)]
    e['out'] = [(XG + GW + 2, yb + BH / 2.0), (xo, yb + BH / 2.0), (xo, yc2 + BH / 2.0), (XD - 2, yc2 + BH / 2.0)]
    f.line(e['q'], 'f-out', 'ink')
    f.line(e['out'], 'f-out', 'ink')
    f.text(xo + 4, yc1 + BH / 2.0 - 6, 'no', 'f-sub')
    f.text(xo + 4, yc2 + BH / 2.0 + 14, 'yes', 'f-sub')

    cy = bot + 64
    f.group(MX, cy, W - 2 * MX, 'now', 'played on the site: light 3 reports three values, then light 4 turns on')
    m = motion.Motion(f, 'rest-changes', period=14)
    hot = motion.rect(XB, yb, BW, BH, 'f-amb', rx=2) + motion.text(XB + 12, yb + BH / 2.0 - 3, 'light 3', 'f-aid') + \
        motion.text(XB + 12, yb + BH / 2.0 + 13, 'parts: state', 'f-asub')
    m.still(hot)
    m.still(motion.text(MX, cy + 30, 'three items, one event: a light\'s state told whole, once', 'f-msg'))
    m.still(motion.text(MX, cy + 48, 'a group\'s state told with its lights\', and only when its text changed',
                        'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, cy + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, cy + 48, words, 'f-sub'), 0)

    def go(k, t0, t1):
        m.at(t0, t1 + 0.3, motion.hotEdge(e[k]))
        m.travel(e[k], t0, t1)

    def lit(x, y, w, name, sub, t0, t1):
        m.at(t0, t1, motion.rect(x - 2, y - 2, w + 4, BH + 4, 'f-now', rx=3) +
             motion.text(x + 12, y + BH / 2.0 - 3, name, 'f-aid') + motion.text(x + 12, y + BH / 2.0 + 13, sub,
                                                                                'f-asub'))

    say(0.2, 2.6, 'light 3 reports on, bri and ct', 'each item changed marks light 3\'s state, once')
    go('item0', 0.4, 0.9)
    go('item1', 1.0, 1.5)
    go('item2', 1.6, 2.1)
    lit(XB, yb, BW, 'light 3', 'parts: state', 0.9, 3.0)
    say(2.6, 4.2, 'the core\'s message done', 'the REST actor\'s own message tells each part marked')
    go('t1', 2.8, 3.4)
    go('t2', 2.8, 3.4)
    say(4.2, 6.2, 'two events', 'light 3\'s state, then group 5\'s, which light 3 is in; neither as last told')
    go('g1', 3.8, 4.3)
    go('g2', 3.8, 4.3)
    go('q', 4.5, 5.0)
    lit(XD, yc1, DW, 'queued', 'sent when lent a place', 5.0, 6.2)

    lit(XA, ya[0], AW, 'state/on', 'light 4: changed', 6.8, 8.4)
    say(6.6, 9.0, 'light 4 turns on', 'marked, and told once the message is done')
    go('item0', 7.0, 7.5)
    lit(XB, yb, BW, 'light 4', 'parts: state', 7.5, 9.0)
    go('t1', 8.4, 9.0)
    go('t2', 8.4, 9.0)
    say(9.0, 13.6, 'group 5 was any_on already', 'its text hashes as its last: left out; light 4\'s goes')
    go('g1', 9.2, 9.7)
    go('g2', 9.2, 9.7)
    go('q', 10.0, 10.5)
    go('out', 10.0, 10.5)
    m.at(10.5, 13.6, motion.rect(XD - 2, yc2 - 2, DW + 4, BH + 4, 'f-now', rx=3) +
         motion.text(XD + 12, yc2 + BH / 2.0 - 3, 'left out', 'f-aid') +
         motion.text(XD + 12, yc2 + BH / 2.0 + 13, 'it says nothing new', 'f-asub'))

    ly = f.legend(cy + 84, [('blk', 'an item, a mark, an event'), ('amb', 'many items, one mark'),
                            ('fail', 'not sent'), ('band', 'while the core\'s message runs')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-changes', build, paths=PATHS, symbols=SYMBOLS))
