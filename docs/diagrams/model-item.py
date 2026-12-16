#!/usr/bin/env python3
"""One gate for every value: whoever sets an item, model_item's rules decide refused, set or changed.

    python3 diagrams/model-item.py          # images/model-item.png
Brief: model-item.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/model/model_item.h', 'src/model/model_item.c', 'src/model/model_restore.c', 'src/device/device.c',
         'src/core/core_actor.c', 'src/core/core.c']
SYMBOLS = ['ModelItem_Set', 'ModelItem_SetText', 'MODEL_ITEM_REFUSED', 'MODEL_ITEM_SET', 'MODEL_ITEM_CHANGED',
           'MODEL_EVENT_ITEM_SET', 'MODEL_EVENT_ITEM_CHANGED', 'coreSetItem']

BH = 56
SETTERS = [('a DDF script', 'through the device layer'), ('a REST request', 'coreSetItem'),
           ('a kept row', 'from zll.db, at the start')]
OUTS = [('MODEL_ITEM_REFUSED', 'not of its type, or out of its range'),
        ('MODEL_ITEM_SET', 'the same value again'),
        ('MODEL_ITEM_CHANGED', 'another value')]
EFFECTS = ['a TypeError, an error, a row left out', 'MODEL_EVENT_ITEM_SET', 'MODEL_EVENT_ITEM_CHANGED']


def build():
    f = figure.Fig(W, 560, 'ONE GATE FOR EVERY VALUE',
                   'whoever sets an item, the same rules of its type decide what the value becomes')
    top = f.top + 24
    ys = [top + i * (BH + 18) for i in range(3)]
    ym = ys[1] + BH / 2.0
    sx, sw = MX, 220
    for (name, sub), y in zip(SETTERS, ys):
        f.block(sx, y, sw, BH, name, sub)
    gx, gw = sx + sw + 70, 200
    f.block(gx, ym - 40, gw, 80, 'model_item', 'its type, its range', 'amb')
    jx = sx + sw + 32
    ins = []
    for y in ys:
        f.line([(sx + sw + 1, y + BH / 2.0), (jx, y + BH / 2.0)], 'f-out')
        ins.append([(sx + sw + 1, y + BH / 2.0), (jx, y + BH / 2.0), (jx, ym), (gx - 2, ym)])
    f.line([(jx, ys[0] + BH / 2.0), (jx, ys[2] + BH / 2.0)], 'f-out')
    f.arrow([(jx, ym), (gx - 2, ym)])

    ox = gx + gw + 70
    ow = 230
    kx = gx + gw + 32
    f.line([(gx + gw + 1, ym), (kx, ym)], 'f-out')
    f.line([(kx, ys[0] + BH / 2.0), (kx, ys[2] + BH / 2.0)], 'f-out')
    outs = []
    for (name, sub), y in zip(OUTS, ys):
        f.block(ox, y, ow, BH, name, sub, 'blk')
        f.arrow([(kx, y + BH / 2.0), (ox - 2, y + BH / 2.0)])
        outs.append([(gx + gw + 1, ym), (kx, ym), (kx, y + BH / 2.0), (ox - 2, y + BH / 2.0)])
    ex = ox + ow + 16
    for word, y in zip(EFFECTS, ys):
        f.fits(word, 'f-sub' if word[0] == 'a' else 'f-msg', W - MX - ex, 'an effect')
        f.text(ex, y + BH / 2.0 + 4, word, 'f-sub' if word[0] == 'a' else 'f-msg')
    f.text(ex, ys[1] + BH / 2.0 + 20, 'to the core actor', 'f-sub')
    f.text(ex, ys[2] + BH / 2.0 + 20, 'to the core actor', 'f-sub')
    f.text(MX, ys[2] + BH + 34, 'A kept row only sets the value: no event, nothing marked due. A value is '
           'written back as text, for the log and for zll.db, by the same part.', 'f-sub')

    m = motion.Motion(f, 'model-item', period=12)
    # a script sets state/on true (changed); a request sets it true again (set); a kept bri of "abc" (refused)
    cases = [(0, 2, 'state/on: true, it was false'), (1, 1, 'state/on: true again'),
             (2, 0, 'state/bri: "abc", not a number')]
    cy = ys[2] + BH + 74
    f.group(MX, cy, W - 2 * MX, 'three values', 'one after another')
    for k, (si, oi, words) in enumerate(cases):
        t = 0.4 + k * 3.8
        m.travel(ins[si], t, t + 0.8)
        m.at(t + 0.8, t + 1.8, motion.rect(gx, ym - 40, gw, 80, 'f-alt'))
        m.travel(outs[oi], t + 1.6, t + 2.3)
        y = ys[oi]
        m.at(t + 2.3, t + 3.6, motion.rect(ox, y, ow, BH, 'f-now') +
             motion.text(ox + S3, y + BH / 2.0 - 3, OUTS[oi][0], 'f-aid') +
             motion.text(ox + S3, y + BH / 2.0 + 13, OUTS[oi][1], 'f-asub'))
        m.at(t, t + 3.6, m.text(MX, cy + 28, '%s  %s  %s' % (SETTERS[si][0], figure.D, words), 'f-msg'), 0)
    m.still(motion.text(MX, cy + 28, 'state/on true, it was false: CHANGED  ' + figure.D + '  true again: SET  ' +
                        figure.D + '  a kept bri of "abc": REFUSED', 'f-msg'))

    ly = f.legend(cy + 60, [('amb', 'the one gate'), ('blk', 'who sets it, what it becomes'),
                            ('out', 'a value and its answer')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('model-item', build, paths=PATHS, symbols=SYMBOLS))
