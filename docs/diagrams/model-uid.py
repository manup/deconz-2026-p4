#!/usr/bin/env python3
"""deCONZ v2's uniqueids, character by character: the device's mac, then what names a sub-device
or a group.

    python3 diagrams/model-uid.py          # images/model-uid.png
Brief: model-uid.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/model/model_uid.h', 'src/model/model_uid.c']
SYMBOLS = ['ModelUid_Mac', 'ModelUid_SubDevice', 'ModelUid_Group', 'ModelUid_DeviceOf', 'MODEL_UID_MAX']

MAC = '00:11:22:33:44:55:66:77'
U = 19.0                             # px per character
X0 = MX + 170
H = 44


def build():
    f = figure.Fig(W, 520, 'UNIQUEIDS',
                   "every uniqueid begins with its device's mac; what follows names a sub-device or a group")
    rows = [('a device', 'ModelUid_Mac', [(MAC, 'its IEEE address, lower case', 23, 'blk')]),
            ('a sub-device', 'ModelUid_SubDevice', [(MAC, 'its device', 23, 'blk'), ('-01', 'endpoint', 3, 'blk'),
                                                   ('-0702', 'cluster', 5, 'blk')]),
            ('a group', 'ModelUid_Group', [(MAC, 'the device it was made for', 23, 'blk'),
                                           ('-1', 'entry', 2, 'blk')])]
    y = f.top + 30
    cells = []
    for name, fn, fields in rows:
        f.text(MX, y + 18, name, 'f-msg')
        f.text(MX, y + 34, fn, 'f-axl')
        x = X0
        at = 0
        row = []
        for text, sub, units, kind in fields:
            w = units * U
            f.block(x, y, w, H, text, sub, kind, center=True)
            f.text(x + 2, y - S1, str(at), 'f-bit')
            row.append((x, y, w, text, sub))
            x += w
            at += units
        f.text(x + 2, y - S1, str(at), 'f-bit')
        cells.append(row)
        y += H + 40
    notes = [(1, 'the cluster only when the DDF states one'),
             (2, "config/group's second entry on; the first is the mac alone")]
    for r, words in notes:
        x, yy, w, _, _ = cells[r][-1]
        f.fits(words, 'f-sub', W - MX - x - w - S3, 'a note')
        f.text(x + w + S3, yy + H / 2.0 + 4, words, 'f-sub')
    ny = y - 10
    f.text(MX, ny, 'ModelUid_DeviceOf reads a device back from any of them: the first 16 hex digits, the colons '
           'skipped, either case.', 'f-sub')

    m = motion.Motion(f, 'model-uid', period=9)

    def lit(x, yy, w, text, sub):
        return (motion.rect(x, yy, w, H, 'f-now') + motion.text(x + w / 2.0, yy + H / 2.0 - 3, text, 'f-aid', 'middle') +
                motion.text(x + w / 2.0, yy + H / 2.0 + 13, sub, 'f-asub', 'middle'))

    # on the site: the mac lit in all three, then what follows in each
    m.at(0.4, 2.6, ''.join(lit(*row[0]) for row in cells))
    m.at(0.4, 2.6, m.text(MX, ny + 22, 'the same 23 characters open every one', 'f-msg'), 0)
    t = 2.8
    for r, row in enumerate(cells[1:], 1):
        for c in row[1:]:
            m.at(t, t + 2.0, lit(*c))
        t += 2.2
    m.at(2.8, 5.0, m.text(MX, ny + 22, 'a sub-device: the endpoint, and the cluster when the DDF says', 'f-msg'), 0)
    m.at(5.0, 7.2, m.text(MX, ny + 22, 'a group allocated for config/group: its entry from the second on', 'f-msg'), 0)
    m.still(''.join(lit(*row[0]) for row in cells))
    m.still(motion.text(MX, ny + 22, 'zll.db and the REST API carry them as they are', 'f-msg'))
    m.at(7.4, 9.0, m.text(MX, ny + 22, 'zll.db and the REST API carry them as they are', 'f-msg'), 0)

    ly = f.legend(ny + 56, [('blk', 'a part of the uniqueid'), ('now', "the device's mac, which opens every one")])
    f.text(MX, ly + 22, 'the numbers over each part count characters', 'f-sub')
    m.end()
    f.h = ly + 22 + S4
    return f


S1 = figure.S1

if __name__ == '__main__':
    sys.exit(figure.main('model-uid', build, paths=PATHS, symbols=SYMBOLS))
