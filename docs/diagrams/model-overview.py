#!/usr/bin/env python3
"""The model's parts and the neighbours that work on it, by the thread they run on.

    python3 diagrams/overview.py --root <deconz-2026-p4>     # images/overview.png
Brief: overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 900
BH = 52
X0 = MX + 24                    # the content column, inside the bands
X1 = W - MX - 24
LW = 250                        # the left column: core actor, model_restore, model_db
MXL = X0 + LW + 90              # the right column: device layer, REST API, the tables
GAP = 84                        # room for an arrow and its label

PATHS = ['src/core/core_actor.c', 'src/core/core.c', 'src/device/device.h', 'src/rest/rest_devices.c',
         'src/model/model.c', 'src/model/model_item.c', 'src/model/model_group.c',
         'src/model/model_uid.c', 'src/model/model_restore.c', 'src/model/model_db.c',
         'src/model/model_db_group.c', 'src/model/model_db_rule.c', 'src/model/model_db_sensor.c',
         'src/store/store.h']


def under(f, x, y, w, h, name):
    """A band drawn under everything drawn so far: the thread that runs it."""
    n = len(f.parts)
    f.band(x, y, w, h, name)
    added = f.parts[n:]
    del f.parts[n:]
    f.parts[:0] = added


def label(f, x, y, name, sub):
    f.text(x, y, name, 'f-msg')
    if sub:
        f.text(x, y + 15, sub, 'f-sub')


def build():
    f = figure.Fig(W, 900, 'THE MODEL',
                   'passive data on the core queue; only model_db, on the store\'s thread, '
                   'touches zll.db')

    # ---- the core queue: the neighbours, then the model's parts
    yb = f.top
    ya = yb + 34
    rw = (X1 - MXL - S3) / 2.0
    f.block(X0, ya, LW, BH, 'core actor', 'owns the model, hears its events', 'tag')
    f.block(MXL, ya, rw, BH, 'device layer', 'what a device does', 'tag')
    f.block(MXL + rw + S3, ya, rw, BH, 'REST API', 'answers /devices', 'tag')

    # the device layer's events reach the core actor through the model's sink
    ym = ya + BH / 2.0
    f.arrow([(MXL - 2, ym), (X0 + LW + 2, ym)])
    f.text((MXL + X0 + LW) / 2.0, ym - 8, 'events', 'f-msg', 'middle')
    f.text((MXL + X0 + LW) / 2.0, ym + 18, 'its sink', 'f-sub', 'middle')

    yt = ya + BH + GAP
    f.group(X0, yt - 18, X1 - X0, 'src/model/')
    f.block(X0, yt, LW, BH, 'model_restore', 'the tables to copies and back')
    f.block(MXL, yt, X1 - MXL, BH + 8, 'model: the tables',
            'devices ' + figure.D + ' their resources ' + figure.D + ' their items', 'amb')
    yh = yt + BH + 8 + S3
    hw = (X1 - MXL - 2 * S3) / 3.0
    f.block(MXL, yh, hw, BH, 'model_item', 'a value and its rules')
    f.block(MXL + hw + S3, yh, hw, BH, 'model_group', 'config/group\'s groups')
    f.block(MXL + 2 * (hw + S3), yh, hw, BH, 'model_uid', 'deCONZ v2 uniqueids')
    core_bottom = yh + BH + S4

    # arrows from the neighbours down to the model
    dx = MXL + rw / 2.0
    f.arrow([(dx, ya + BH + 2), (dx, yt - 2)])
    label(f, dx + S2, ya + BH + 22, 'fills it', 'devices, resources, items')
    rx = MXL + rw + S3 + rw / 2.0
    f.arrow([(rx, ya + BH + 2), (rx, yt - 2)])
    label(f, rx + S2, ya + BH + 22, 'reads it', None)
    cx = X0 + LW / 2.0
    f.arrow([(cx, ya + BH + 2), (cx, yt - 2)])
    label(f, cx + S2, ya + BH + 22, 'asks for copies', 'of what is due to be kept')
    # model_restore reads and writes the tables
    f.line([(X0 + LW + 2, yt + BH / 2.0), (MXL - 2, yt + BH / 2.0)], 'f-out', 'ink', tail=True)

    under(f, MX, yb, W - 2 * MX, core_bottom - yb, 'CORE QUEUE')

    # ---- the store's thread: model_db alone
    ys = core_bottom + 66
    yk = ys + 34
    f.block(X0, yk, LW, BH, 'model_db', 'deCONZ v2\'s tables, read and written')
    under(f, MX, ys, LW + 48, BH + 34 + S4, 'STORE THREAD')
    f.line([(cx, yt + BH + 2), (cx, yk - 2)], 'f-out', 'ink', tail=True)
    label(f, cx + S2, core_bottom + 24, 'copies', 'lent to the store by the core actor')

    # ---- outside: the file and the other program that uses it
    yz = yk + BH + S4 + 56
    f.line([(cx, yk + BH + 2), (cx, yz - 2)], 'f-out', 'ink', tail=True)
    f.block(X0, yz, LW, BH, 'zll.db', None, 'keep', center=True)
    f.block(MXL, yz, 300, BH, 'deCONZ v2', 'reads and writes the same rows', 'tag')
    f.line([(X0 + LW + 2, yz + BH / 2.0), (MXL - 2, yz + BH / 2.0)], 'f-out', 'ink', tail=True)

    ly = f.legend(yz + BH + 40, [('amb', 'the subject: the tables'), ('blk', 'a part of the model'),
                                 ('tag', 'a neighbour'), ('keep', 'not p4\'s format'),
                                 ('band', 'the thread it runs on')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('model-overview', build, paths=PATHS))
