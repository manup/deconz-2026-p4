#!/usr/bin/env python3
"""config/group's entries allocated as deCONZ v2 allocates them: "auto" becomes a group of the
device's own uniqueid, found again in every later run.

    python3 diagrams/model-group.py          # images/model-group.png
Brief: model-group.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/model/model_group.h', 'src/model/model_group.c', 'src/model/model_uid.h']
SYMBOLS = ['MODEL_GROUP_AUTO_FIRST', 'MODEL_GROUP_AUTO_LAST', 'ModelUid_Group']

EW, EH = 96, 44                      # a config/group entry
BEFORE = ['auto', 'auto', 'null']
AFTER = ['20001', '20002', 'null']
GROUPS = [('20000', "another device's", 'blk'), ('20001', '<mac>', 'amb'), ('20002', '<mac>-1', 'amb')]


def build():
    f = figure.Fig(W, 460, 'CONFIG/GROUP, ALLOCATED',
                   "\"auto\" becomes the group whose uniqueid is the device's, made at the first free id from 20000")
    top = f.top + 40
    bx = MX
    gys = [top + i * (EH + 8) for i in range(3)]
    by = gys[2] + EH + 46                 # the entries as the DDF gives them, under the groups' rows
    f.text(bx, by + EH + 20, 'config/group', 'f-lab')
    f.text(bx + figure.textW('config/group', 'f-lab') + S2, by + EH + 20, 'as the DDF gives it', 'f-sub')
    bxs = [bx + i * EW for i in range(3)]
    for i, (x, v) in enumerate(zip(bxs, BEFORE)):
        f.block(x, by, EW, EH, '"%s"' % v, 'entry %d' % i, 'blk', center=True)

    gx = bx + 3 * EW + 70
    gw = 260
    f.group(gx, top - 16, gw, 'the groups', 'by id and uniqueid')
    for (gid, uid, kind), y in zip(GROUPS, gys):
        f.rect(gx, y, gw, EH, 'f-' + ('blk' if kind == 'blk' else 'gap'))
        f.text(gx + S3, y + EH / 2.0 + 4.5, gid, 'f-id')
        f.text(gx + 90, y + EH / 2.0 + 4, uid, 'f-sub')

    ax = gx + gw + 70
    f.group(ax, top - 16, 3 * EW, 'config/group', 'as zll.db keeps it')
    axs = [ax + i * EW for i in range(3)]
    for i, (x, v) in enumerate(zip(axs, AFTER)):
        f.block(x, top, EW, EH, '"%s"' % v if v == 'null' else v, 'entry %d' % i, 'blk', center=True)

    # each entry's way: through its group, into the entry kept
    paths = []
    for i in range(2):
        y = gys[i + 1] + EH / 2.0
        p = [(bxs[i] + EW / 2.0, by - 1), (bxs[i] + EW / 2.0, y), (gx - 2, y)]
        f.arrow(p)
        q = [(gx + gw + 1, y), (axs[i] + EW / 2.0, y), (axs[i] + EW / 2.0, top + EH + 2)]
        f.arrow(q)
        paths.append((p, q))
    f.text(bxs[2] + EW / 2.0, by - 26, 'left alone', 'f-sub', 'middle')

    ny = by + EH + 56
    f.text(MX, ny, 'The first entry\'s uniqueid is the mac, each later one\'s the mac and "-i". In every later run, '
           'in p4 or deCONZ v2, a group', 'f-sub')
    f.text(MX, ny + 16, 'of that uniqueid is found again, so the device keeps its ids; a group missing for an id is '
           'made at it.', 'f-sub')

    m = motion.Motion(f, 'model-group', period=11)

    def lit(gid, uid, y):
        return (motion.rect(gx, y, gw, EH, 'f-now') + motion.text(gx + S3, y + EH / 2.0 + 4.5, gid, 'f-aid') +
                motion.text(gx + 90, y + EH / 2.0 + 4, uid, 'f-asub'))

    for k in (1, 2):
        m.still(lit(GROUPS[k][0], GROUPS[k][1], gys[k]))
    t = 0.5
    for i in range(2):
        p, q = paths[i]
        m.at(t, t + 1.2, motion.rect(bxs[i] - 3, by - 3, EW + 6, EH + 6, 'f-alt'))
        m.travel(p, t + 0.3, t + 1.1)
        m.at(t + 0.4, t + 1.2, m.text(MX, ny + 40, 'entry %d: no group of uniqueid %s; the first id free from '
                                      '20000 is %s' % (i, GROUPS[i + 1][1], GROUPS[i + 1][0]), 'f-msg'), 0)
        m.at(t + 1.1, 10.6, lit(GROUPS[i + 1][0], GROUPS[i + 1][1], gys[i + 1]))
        m.travel(q, t + 1.4, t + 2.1)
        m.at(t + 1.2, t + 2.6, m.text(MX, ny + 40, 'made: %s, uniqueid %s' % GROUPS[i + 1][:2], 'f-msg'), 0)
        t += 2.8
    m.at(t, 10.6, m.text(MX, ny + 40, 'the device bound to 20001 and 20002', 'f-msg'), 0)
    m.still(motion.text(MX, ny + 40, 'the device bound to 20001 and 20002', 'f-msg'))

    ly = f.legend(ny + 72, [('blk', 'an entry, a group there already'), ('now', 'a group made for the device'),
                            ('out', 'an entry allocated')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('model-group', build, paths=PATHS, symbols=SYMBOLS))
