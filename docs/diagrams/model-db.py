#!/usr/bin/env python3
"""How the model is kept: copies cross from the core queue to the store's thread and back.

    python3 diagrams/model-db.py --root <deconz-2026-p4>     # images/model-db.png
Brief: model-db.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

EW, BW, G, BH = 84, 132, 28, 52      # the two ends, steps, gaps, row height
X = [MX + EW + G + i * (BW + G) for i in range(4)]
XR = X[3] + BW + G                   # the tables, at the right
W = XR + EW + MX

PATHS = ['src/model/model_db.c', 'src/model/model_db_group.c', 'src/model/model_db_rule.c',
         'src/model/model_db_sensor.c', 'src/model/model_restore.c', 'src/device/device_interview.c',
         'src/device/device_parse.c', 'src/core/core_actor.c', 'src/core/core.c', 'src/core/core_db_sync.c']
SYMBOLS = ['ModelDb_Read', 'ModelDb_Write', 'ModelDb_WriteItems', 'ModelRestore_Items',
           'Model_CopyItemsDue', 'Model_ItemsStored', 'Model_ToDbDevice', 'Device_Restore']


def build():
    f = figure.Fig(W, 600, 'KEEPING THE MODEL',
                   'the tables stay on the core queue; only copies cross to the store\'s thread')
    rt = f.top + 40                 # at the start
    rb = rt + BH + 84               # while running, and at the stop
    pad = 12

    # the threads, behind the steps; the copies sit between them, in neither
    f.band(X[0] - pad, rt - 30, BW + 2 * pad, rb + BH + pad - (rt - 30), 'STORE THREAD')
    f.band(X[2] - pad, rt - 30, 2 * BW + G + 2 * pad, rb + BH + pad - (rt - 30), 'CORE QUEUE')

    # the two ends
    f.block(MX, rt, EW, rb + BH - rt, 'zll.db', None, 'keep', center=True)
    f.block(XR, rt, EW, rb + BH - rt, 'tables', None, 'blk', center=True)

    # at the start: deCONZ v2's rows become devices and values
    f.block(X[0], rt, BW, BH, 'model_db', 'reads deCONZ v2 rows', center=True)
    f.block(X[1], rt, BW, BH, 'the load', 'every kept device', 'amb', center=True)
    f.block(X[2], rt, BW, BH, 'device layer', 'adds each, matches', center=True)
    f.block(X[3], rt, BW, BH, 'model_restore', 'gives values back', center=True)
    ym = rt + BH / 2.0
    for a, b in ((MX + EW, X[0]), (X[0] + BW, X[1]), (X[1] + BW, X[2]), (X[2] + BW, X[3]),
                 (X[3] + BW, XR)):
        f.arrow([(a + 1, ym), (b - 2, ym)])
    f.text(X[1] + BW / 2.0, rt + BH + 22, 'at the start', 'f-sub', 'middle')

    # while running: what is due goes out, one device at a time
    f.block(X[3], rb, BW, BH, 'model_restore', 'picks what is due', center=True)
    f.block(X[2], rb, BW, BH, 'core_db_sync', 'lends it, one by one', center=True)
    f.block(X[1], rb, BW, BH, 'a save', 'one device\'s rows', 'amb', center=True)
    f.block(X[0], rb, BW, BH, 'model_db', 'writes as deCONZ v2', center=True)
    ym = rb + BH / 2.0
    for a, b in ((XR, X[3] + BW), (X[3], X[2] + BW), (X[2], X[1] + BW), (X[1], X[0] + BW),
                 (X[0], MX + EW)):
        f.arrow([(a - 1, ym), (b + 2, ym)])
    f.text(X[1] + BW / 2.0, rb - 12, 'while running, and at the stop', 'f-sub', 'middle')

    ly = f.legend(rb + BH + pad + 36, [('amb', 'a copy, lent to the store'), ('blk', 'a step'),
                                       ('band', 'the thread it runs on'),
                                       ('keep', 'deCONZ v2\'s file')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('model-db', build, paths=PATHS, symbols=SYMBOLS))
