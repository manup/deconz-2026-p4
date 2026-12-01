#!/usr/bin/env python3
"""The round of neighbour tables: the coordinator's, then each reachable router's, one a minute;
an end device is in its parent's table, an unreachable router skipped.

    python3 diagrams/api-devices-neighbors.py          # images/api-devices-neighbors.png
Brief: api-devices-neighbors.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/device_neighbors.c', 'src/device/device.h', 'src/model/model_neighbor.h']
SYMBOLS = ['DEVICE_NEIGHBORS_FIRST_MS', 'DEVICE_NEIGHBORS_EVERY_MS', 'DeviceNeighborRound', 'ZDP_MGMT_LQI_REQ',
           'neighbors', 'lastread']

NW, NH = 190, 50


def build():
    f = figure.Fig(W, 640, 'THE ROUND OF NEIGHBOUR TABLES',
                   'one table a minute, in turn; not to scale: the loop plays minutes in seconds')
    cy = f.top + 140
    N = {'coord': (140, cy, 'coordinator', 'its own, by loopback'),
         'r1': (430, cy - 92, 'router 1', 'reachable'),
         'r2': (430, cy + 92, 'router 2', 'reachable'),
         'e1': (740, cy - 92, 'end device', 'in its parent\'s table'),
         'r3': (740, cy + 92, 'router 3', 'unreachable: skipped')}
    links = [('coord', 'r1'), ('coord', 'r2'), ('r1', 'r2'), ('r1', 'e1'), ('r2', 'r3')]
    w = {}
    for a, b in links:
        f.line([N[a][:2], N[b][:2]], 'f-rule')
    for k, (x, y, name, sub) in N.items():
        nw = w.get(k, NW)
        kind = 'gap' if k in ('e1', 'r3') else 'blk'
        f.block(x - nw / 2.0, y - NH / 2.0, nw, NH, name, sub, kind)

    def hot(k):
        x, y, name, sub = N[k]
        return (motion.rect(x - NW / 2.0, y - NH / 2.0, NW, NH, 'f-now') +
                motion.text(x - NW / 2.0 + 12, y - 3, name, 'f-aid') +
                motion.text(x - NW / 2.0 + 12, y + 13, sub, 'f-asub'))

    # the timeline: the reads in turn
    ty = cy + 92 + NH / 2.0 + 64
    reads = [('network up', '', None), ('30 s', 'coordinator', 'coord'), ('+1 min', 'router 1', 'r1'),
             ('+1 min', 'router 2', 'r2'), ('+1 min', 'coordinator', 'coord'), ('+1 min', 'router 1', 'r1')]
    x0, dx = MX + 40, 180
    f.line([(x0, ty), (x0 + dx * (len(reads) - 1) + 60, ty)], 'f-out', 'ink')
    xs = []
    for i, (when, whose, _k) in enumerate(reads):
        x = x0 + i * dx
        xs.append(x)
        f.raw('<path class="f-tickm" d="M%g %g V%g"/>' % (x, ty - 6, ty + 6))
        f.text(x, ty - 12, when, 'f-num', 'middle')
        if whose:
            f.text(x, ty + 22, whose, 'f-sub', 'middle')
    f.text(xs[-1] + 80, ty + 4, '…', 'f-num')
    f.text(MX, ty + 52, 'each table replaces the last one read of its device; GET …/neighbors shows it, '
           'with lastread, the time it was read', 'f-sub')
    f.fits('each table replaces the last one read of its device; GET …/neighbors shows it, '
           'with lastread, the time it was read', 'f-sub', W - 2 * MX, 'the note')

    m = motion.Motion(f, 'api-devices-neighbors', period=18)
    m.still(hot('r1'))
    step = 3.0
    m.travel([(xs[0], ty), (xs[-1], ty)], 0.4, 0.4 + step * (len(reads) - 1))
    for i, (_w, _who, k) in enumerate(reads):
        if not k:
            continue
        t = 0.4 + i * step
        m.at(t - 0.2, t + 1.6, hot(k))
        if k != 'coord':
            pts = [N['coord'][:2], N[k][:2]]
            m.travel(pts, t - 0.6, t - 0.1, '<circle class="f-now" cx="0" cy="0" r="4"/>')

    ly = f.legend(ty + 84, [('blk', 'a table read'), ('gap', 'no table read'), ('now', 'the one read now'),
                            ('out', 'time')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-devices-neighbors', build, paths=PATHS, symbols=SYMBOLS))
