#!/usr/bin/env python3
"""A new light's and a new sensor's REST id, drawn as deCONZ v2 draws them, from the same ids held.

    python3 diagrams/model-rest-ids.py          # images/model-rest-ids.png
Brief: model-rest-ids.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/model/model_rest_id.h', 'src/model/model_rest_id.c']
SYMBOLS = ['MODEL_REST_ID_LOWEST_FREE', 'MODEL_REST_ID_AFTER_LARGEST', 'ModelRestIds_Draw', 'ModelRestIds_Use']

HELD = [1, 2, 3, 5, 6, 9]            # every id a row holds, a deleted one's too
N = 12
LX = MX + 210
CW = (W - MX - LX) / float(N)
CH = 40


def build():
    f = figure.Fig(W, 460, 'A NEW REST ID',
                   'every id a row holds is never drawn again; lights fill the lowest gap, sensors never fill one')
    rows = [('/lights', 'MODEL_REST_ID_LOWEST_FREE', 'the lowest from 1 no row holds', 1, 4),
            ('/sensors', 'MODEL_REST_ID_AFTER_LARGEST', 'up from the largest held below 1000', 9, 10)]
    y = f.top + 34
    geo = []
    for name, draw, sub, start, new in rows:
        f.text(MX, y + 14, name, 'f-id')
        f.text(MX, y + 30, sub, 'f-sub')
        f.text(MX, y - 10, draw, 'f-axl')
        for i in range(1, N + 1):
            x = LX + (i - 1) * CW
            if i in HELD:
                f.rect(x + 1, y, CW - 2, CH, 'f-blk')
            else:
                f.rect(x + 1, y, CW - 2, CH, 'f-gap')
            f.text(x + CW / 2.0, y + CH / 2.0 + 4.5, str(i), 'f-id', 'middle')
        geo.append((y, start, new))
        y += CH + 66

    m = motion.Motion(f, 'model-rest-ids', period=10)

    def drawn(yy, i):
        x = LX + (i - 1) * CW
        return (motion.rect(x + 1, yy, CW - 2, CH, 'f-now') +
                motion.text(x + CW / 2.0, yy + CH / 2.0 + 4.5, str(i), 'f-aid', 'middle'))

    for yy, start, new in geo:
        m.still(drawn(yy, new))
    # on the site: each draw walks from where it starts to the first id no row holds
    t = 0.5
    for yy, start, new in geo:
        for i in range(start, new + 1):
            x = LX + (i - 1) * CW
            m.at(t, t + 0.7, motion.rect(x - 1, yy - 4, CW + 2, CH + 8, 'f-alt'))
            t += 0.7
        m.at(t - 0.7, 9.6, drawn(yy, new))
        t += 0.6

    ny = y - 30
    f.text(MX, ny, 'A new id is written in a row of its own, so deCONZ v2 finds it there too; a kept '
           'id of 1000, its old Daylight sensor\'s, starts no draw.', 'f-sub')
    ly = f.legend(ny + 34, [('blk', 'an id a row holds'), ('gap', 'free'), ('now', 'the id drawn for the new one')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('model-rest-ids', build, paths=PATHS, symbols=SYMBOLS))
