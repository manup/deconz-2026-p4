#!/usr/bin/env python3
"""Saving: core_db_sync submits one save job at a time, a device's rows and another row in turn.

    python3 diagrams/core-save.py          # images/core-save.png
Brief: core-save.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/core/core_db_sync.c', 'src/store/store.h', 'src/model/model_db.h']
SYMBOLS = ['CoreDbSync_Next', 'Store_Submit', 'STORE_M_JOB_DONE', 'MODEL_DB_ITEMS_WRITE_MAX', 'Device_ToDbDevice',
           'Model_CopyItemsDue', 'Model_ItemsStored']


def itemsPerSave():
    """The items one save writes at most, read from model_db.h."""
    with open(os.path.join(figure.ROOT, 'src/model/model_db.h')) as f:
        m = re.search(r'#define MODEL_DB_ITEMS_WRITE_MAX (\d+)', f.read())
    if not m:
        raise SystemExit('core-save: MODEL_DB_ITEMS_WRITE_MAX is no longer a number')
    return int(m.group(1))


# each device slot: (name, rows due, items due)
SLOTS = [('A', False, True), ('B', False, False), ('C', True, True), ('D', False, False),
         ('E', False, True), ('', False, False), ('F', False, False), ('', False, False)]
ROWS = ['rule', 'schedule', 'resource link', 'alarm', 'scene', 'group', 'coordinator', 'virtual sensor']
SW, SH = 112, 58


def build():
    f = figure.Fig(W, 640, 'SAVING, ONE AT A TIME',
                   'core_db_sync submits one save job; once the store answers it, the next changed row goes')
    top = f.top + 30
    n = len(SLOTS)
    gap = (W - 2 * MX - n * SW) / float(n - 1)
    xs = [MX + i * (SW + gap) for i in range(n)]
    f.group(MX, top - 14, W - 2 * MX, 'the devices', 'in slot order from the last one saved, each marked changed by the events about it')

    def due(i, rows, items, lit=False):
        x, y = xs[i], top + 4
        out = ''
        for k, (on, word) in enumerate(((rows, 'rows'), (items, 'items'))):
            cx = x + 10 + k * 50
            if on:
                out += motion.rect(cx, y + SH - 22, 44, 14, 'f-now' if lit else 'f-pass', rx=3)
                out += motion.text(cx + 22, y + SH - 11.5, word, 'f-bit', 'middle').replace(
                    'class="f-bit"', 'class="f-bit" style="fill: var(--on-amber)"')
        return out

    for i, (name, rows, items) in enumerate(SLOTS):
        kind = 'blk' if name else 'gap'
        f.rect(xs[i], top + 4, SW, SH, 'f-' + kind)
        if name:
            f.text(xs[i] + 10, top + 24, 'device ' + name, 'f-id')

    # the save, the store, the answer
    ly0 = top + SH + 66
    lx, lw = MX + 200, 300
    f.block(lx, ly0, lw, 56, 'the save', "a device's rows, up to %d items, or one other row" % itemsPerSave(), 'amb')
    stx = lx + lw + 160
    stw = W - MX - stx
    f.block(stx, ly0, stw, 56, 'store', 'runs it on its thread', 'tag')
    lend = [(lx + lw + 1, ly0 + 16), (stx - 2, ly0 + 16)]
    back = [(stx - 1, ly0 + 40), (lx + lw + 2, ly0 + 40)]
    f.arrow(lend)
    f.arrow(back, back=True)
    f.text(lx + lw + 10, ly0 + 10, 'Store_Submit', 'f-msg')
    f.text(lx + lw + 10, ly0 + 58, 'STORE_M_JOB_DONE', 'f-msg')
    pick = [(xs[0] + SW / 2.0, top + SH + 5), (xs[0] + SW / 2.0, ly0 + 28), (lx - 2, ly0 + 28)]
    f.arrow(pick)
    f.text(xs[0] + SW / 2.0 + S2, top + SH + 30, 'the next changed', 'f-sub')

    # the other rows, one a save, in turn with the devices
    ry = ly0 + 56 + 58
    f.group(MX, ry - 14, W - 2 * MX, 'the other rows', 'one a save job, in turn with a device\'s, the first due in this order')
    rn = len(ROWS)
    rw = (W - 2 * MX - (rn - 1) * 8) / float(rn)
    rxs = [MX + i * (rw + 8) for i in range(rn)]
    for x, name in zip(rxs, ROWS):
        f.block(x, ry + 2, rw, 34, name, None, 'blk', center=True)
    f.text(MX, ry + 62, 'A queued delete goes before both. At the stop every item is marked changed and a state item\'s store delay is '
           'skipped; the stop is reported once the last save is answered.', 'f-sub')

    m = motion.Motion(f, 'core-save', period=12)
    for i, (name, rows, items) in enumerate(SLOTS):
        if name:
            m.still(due(i, rows, items))
    # the played run: A, a rule's row, C, then E
    order = [i for i, s in enumerate(SLOTS) if s[1] or s[2]]
    t = 0.4
    cleared = set()
    for step, i in enumerate(order):
        # the marks as they stand until this one is lent
        for j, (name, rows, items) in enumerate(SLOTS):
            if name and j not in cleared and (rows or items):
                m.at(t, t + 2.4 if j != i else t + 0.8, due(j, rows, items, lit=(j == i)), 0)
        p = [(xs[i] + SW / 2.0, top + SH + 5), (xs[i] + SW / 2.0, ly0 + 28), (lx - 2, ly0 + 28)]
        if i != 0:
            p = [(xs[i] + SW / 2.0, top + SH + 5), (xs[i] + SW / 2.0, ly0 - 20), (lx + lw / 2.0, ly0 - 20),
                 (lx + lw / 2.0, ly0 - 2)]
        m.travel(p, t + 0.2, t + 0.8)
        m.travel(lend, t + 0.9, t + 1.3)
        m.travel(back, t + 1.8, t + 2.2)
        cleared.add(i)
        t += 2.4
        if step == 0:
            # a device's save answered: a rule's row next
            m.at(t, t + 2.0, motion.rect(rxs[0], ry + 2, rw, 34, 'f-now') +
                 motion.text(rxs[0] + rw / 2.0, ry + 23.5, ROWS[0], 'f-aid', 'middle'))
            m.travel(lend, t + 0.3, t + 0.7)
            m.travel(back, t + 1.1, t + 1.5)
            t += 2.0

    lg = f.legend(ry + 96, [('pass', 'changed: its row, its items'), ('amb', 'the save job, with the store until answered'),
                            ('back', 'its answer')])
    m.end()
    f.h = lg + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('core-save', build, paths=PATHS, symbols=SYMBOLS))
