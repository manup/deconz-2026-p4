#!/usr/bin/env python3
"""zll.db's tables by who writes them: one file, each table one writer, through the one store.

    python3 diagrams/model-zlldb.py          # images/model-zlldb.png
Brief: model-zlldb.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/model/model_keep.c', 'src/model/model_keep.h', 'src/model/model_keep_alarm.c',
         'src/model/model_keep_config.c', 'src/net/net_state_db.c', 'src/rest/rest_keys.c', 'src/store/store.h']
SYMBOLS = ['ModelKeep_Read', 'ModelKeep_Write', 'Store_Submit']

CH, CG = 26, 6                       # a table's chip, the gap between two


def chips(f, x, y, w, names, kind='blk'):
    """Table names in a row, wrapping inside w; returns the y under the last row and each chip's box."""
    cx, boxes = x, {}
    for n in names:
        cw = figure.textW(n, 'f-msg') + 2 * S2 + 4
        if cx + cw > x + w and cx > x:
            cx, y = x, y + CH + CG
        f.rect(cx, y, cw, CH, 'f-' + kind, rx=2)
        f.text(cx + S2 + 2, y + CH / 2.0 + 4, n, 'f-msg')
        f.fits(n, 'f-msg', cw - 2 * S2, 'its chip')
        boxes[n] = (cx, y, cw)
        cx += cw + CG
    return y + CH, boxes


def build():
    f = figure.Fig(W, 600, 'ZLL.DB',
                   "one file, deCONZ v2's tables and p4's own; each table has one writer, all through the store")
    top = f.top + 20
    c1x, c1w = MX, 600
    c2x = c1x + c1w + 40
    c2w = W - MX - c2x

    f.group(c1x, top, c1w, 'the core actor', "its saves, written by model_keep: deCONZ v2's tables")
    y = top + 24
    groups = [('a device', ['devices', 'device_descriptors', 'sub_devices', 'resource_items',
                            'dev_resource_items', 'zcl_values', 'device_gui']),
              ("the REST API's resources", ['nodes', 'sensors', 'groups', 'scenes', 'rules', 'schedules',
                                            'resourcelinks']),
              ('the alarm system', ['alarm_systems', 'alarm_systems_devices', 'alarm_systems_ritems', 'secrets']),
              ('read only', ['config2'])]
    for label, names in groups:
        f.text(c1x, y + 12, label, 'f-sub')
        y, _ = chips(f, c1x, y + 20, c1w, names)
        y += 16
    y1 = y

    f.group(c2x, top, c2w, 'network 0', "net_state_db.c: p4's own tables")
    ny, nb = chips(f, c2x, top + 44, c2w, ['net_network', 'net_key', 'net_window', 'net_keypair', 'net_child'])
    for n in ('net_network', 'net_keypair', 'net_child'):
        x, yy, cw = nb[n]
        f.rect(x, yy, cw, CH, 'f-amb', rx=2)
        f.text(x + S2 + 2, yy + CH / 2.0 + 4, n, 'f-aid')
    f.text(c2x, ny + 20, 'model_keep reads the three lit ones too:', 'f-sub')
    f.text(c2x, ny + 34, 'their IEEE addresses only, never a key column', 'f-sub')

    ay = ny + 70
    f.group(c2x, ay, c2w, 'the REST actor', 'rest_keys.c')
    chips(f, c2x, ay + 20, c2w, ['auth'])

    # the store, the only connection, under them all
    sy = max(y1, ay + 60) + 24
    f.block(MX, sy, W - 2 * MX, 50, 'store', 'the one connection: each actor lends it a job of its own tables', 'tag')
    for x, y0 in ((c1x + c1w / 2.0, y1 - 8), (c2x + c2w / 2.0, ay + 20 + CH + 10)):
        f.line([(x, y0), (x, sy - 2)], 'f-out', 'ink', tail=True)
    zy = sy + 50 + 30
    f.block(MX, zy, W - 2 * MX, 40, 'zll.db', "deCONZ v2's file, extended, never migrated", 'keep', center=True)
    f.arrow([(W / 2.0, sy + 50 + 1), (W / 2.0, zy - 2)])

    ly = f.legend(zy + 40 + 34, [('blk', 'a table'), ('amb', 'read by another writer too: addresses only'),
                                 ('tag', 'the store'), ('keep', "deCONZ v2's file")])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('model-zlldb', build, paths=PATHS, symbols=SYMBOLS))
