#!/usr/bin/env python3
"""One item changed: the model tells the core actor through its sink, and the core actor tells
everything that cares, in order.

    python3 diagrams/core-events.py          # images/core-events.png
Brief: core-events.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/core/core_actor.c', 'src/core/core.c', 'src/model/model.h', 'src/rest/rest_actor.c', 'src/rule/rule.h',
         'src/alarm/alarm.h', 'src/core/core_log.h']
SYMBOLS = ['MODEL_EVENT_ITEM_CHANGED', 'CoreActor_Watch', 'Rules_OnItem', 'Alarm_OnItem',
           'CoreLog_ModelEvent']

BH = 50
OUT = [('REST actor', "its watch: the part marked, its event told later"),
       ('rule', 'each rule it triggers checked; pending if every condition holds'),
       ('alarm', 'one of its devices may set it off'),
       ('saving', 'the device due: its items go with its next save'),
       ('core_log', 'a line: the item and its new value')]


def build():
    f = figure.Fig(W, 560, 'ONE ITEM CHANGED',
                   'the model only reports; the core actor tells each part that cares, in this order')
    top = f.top + 20
    n = len(OUT)
    ys = [top + i * (BH + 12) for i in range(n)]
    ym = (ys[0] + ys[-1] + BH) / 2.0

    # the source: the device layer sets an item, the model's sink tells the core actor
    sx, sw = MX, 210
    f.block(sx, ym - 80, sw, BH, 'device layer', 'parses a report: state/on')
    f.block(sx, ym + 30, sw, BH, 'model', 'MODEL_EVENT_ITEM_CHANGED')
    f.arrow([(sx + sw / 2.0, ym - 80 + BH + 1), (sx + sw / 2.0, ym + 30 - 2)])
    f.text(sx + sw / 2.0 + S2, ym - 4, 'sets it', 'f-sub')
    cx, cw = sx + sw + 70, 180
    f.block(cx, ym - 30, cw, 60, 'core actor', 'the model\'s one sink', 'amb')
    sink = [(sx + sw + 1, ym + 30 + BH / 2.0), (sx + sw + 35, ym + 30 + BH / 2.0), (sx + sw + 35, ym),
            (cx - 2, ym)]
    f.line(sink, 'f-out', 'ink')

    # what it tells, in order
    ox = cx + cw + 90
    ow = W - MX - ox
    jx = cx + cw + 40
    f.line([(cx + cw + 1, ym), (jx, ym)], 'f-out')
    f.line([(jx, ys[0] + BH / 2.0), (jx, ys[-1] + BH / 2.0)], 'f-out')
    paths = []
    for i, ((name, sub), y) in enumerate(zip(OUT, ys)):
        f.block(ox, y, ow, BH, name, sub)
        f.arrow([(jx, y + BH / 2.0), (ox - 2, y + BH / 2.0)])
        f.raw('<circle class="f-blk" cx="%g" cy="%g" r="9"/>' % (jx + 22, y + BH / 2.0))
        f.text(jx + 22, y + BH / 2.0 + 4, str(i + 1), 'f-num', 'middle')
        paths.append([(cx + cw + 1, ym), (jx, ym), (jx, y + BH / 2.0), (ox - 2, y + BH / 2.0)])

    m = motion.Motion(f, 'core-events', period=10)
    m.travel([(sx + sw / 2.0, ym - 80 + BH + 1), (sx + sw / 2.0, ym + 30 - 2)], 0.4, 0.9)
    m.travel(sink, 1.0, 1.6)
    t = 1.8
    for i, ((name, sub), y) in enumerate(zip(OUT, ys)):
        m.travel(paths[i], t, t + 0.5)
        m.at(t + 0.5, t + 1.3, motion.rect(ox, y, ow, BH, 'f-now') +
             motion.text(ox + S3, y + BH / 2.0 - 3, name, 'f-aid') +
             motion.text(ox + S3, y + BH / 2.0 + 13, sub, 'f-asub'))
        t += 1.4

    ly = f.legend(ys[-1] + BH + 40, [('amb', 'the core actor: the one place an event fans out'),
                                    ('blk', 'a part told'), ('out', 'a call, on the core thread, in order')])
    f.text(MX, ly + 22, 'The rules are told only once the kept rows are restored, the alarm only once it has started.',
           'f-sub')
    m.end()
    f.h = ly + 22 + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('core-events', build, paths=PATHS, symbols=SYMBOLS))
