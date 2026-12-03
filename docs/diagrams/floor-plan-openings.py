#!/usr/bin/env python3
"""Placing a door or a window: the same rule on every wall, seen from inside the room.

    python3 diagrams/floor-plan-openings.py --root <p4>  # images/floor-plan-openings.png
Brief: floor-plan-openings.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = figure.PAGE
RW, RH = 520, 380        # the room's inside
T = 16                   # a wall's thickness
GAP = 124                # a door's width
PATHS = ['graphics/opening/door.json', 'graphics/opening/window.json']


def build():
    f = figure.Fig(W, 640, 'PLACING A DOOR OR A WINDOW',
                   'the same on every wall: from inside the room it opens into, going clockwise')
    x0 = (W - RW) / 2.0
    y0 = f.top + 70
    x1, y1 = x0 + RW, y0 + RH

    # the gaps, each (start, end) along its wall, start the end reached first going clockwise
    top = (x0 + 190, x0 + 190 + GAP)
    right = (y0 + 110, y0 + 110 + GAP)
    bottom = (x1 - 190, x1 - 190 - GAP)
    left = (y1 - 110, y1 - 110 - GAP)

    # the walls, outside the room, broken at the gaps
    f.rect(x0 - T, y0 - T, top[0] - (x0 - T), T, 'f-brd', 0)
    f.rect(top[1], y0 - T, x1 + T - top[1], T, 'f-brd', 0)
    f.rect(x1, y0, T, right[0] - y0, 'f-brd', 0)
    f.rect(x1, right[1], T, y1 - right[1], 'f-brd', 0)
    f.rect(x0 - T, y1, bottom[1] - (x0 - T), T, 'f-brd', 0)
    f.rect(bottom[0], y1, x1 + T - bottom[0], T, 'f-brd', 0)
    f.rect(x0 - T, y0, T, left[1] - y0, 'f-brd', 0)
    f.rect(x0 - T, left[0], T, y1 - left[0], 'f-brd', 0)

    # each opening: the way it runs along its gap, the door's leaf and swing from the far end
    def opening(at, hinge, leaf):
        f.arrow([at, (hinge[0] - (hinge[0] - at[0]) * 0.06, hinge[1] - (hinge[1] - at[1]) * 0.06)])
        f.line([hinge, leaf], 'f-out')
        f.raw('<path class="f-back" d="M%g %g A%g %g 0 0 %d %g %g"/>'
              % (at[0], at[1], GAP, GAP, sweep(at, hinge, leaf), leaf[0], leaf[1]))
        f.raw('<circle class="f-amb" cx="%g" cy="%g" r="6"/>' % at)

    def sweep(at, hinge, leaf):
        ax, ay = at[0] - hinge[0], at[1] - hinge[1]
        lx, ly = leaf[0] - hinge[0], leaf[1] - hinge[1]
        return 1 if ax * ly - ay * lx > 0 else 0

    opening((top[0], y0), (top[1], y0), (top[1], y0 + GAP))
    opening((x1, right[0]), (x1, right[1]), (x1 - GAP, right[1]))
    opening((bottom[0], y1), (bottom[1], y1), (bottom[1], y1 - GAP))
    opening((x0, left[0]), (x0, left[1]), (x0 + GAP, left[1]))

    # what each wall's opening is turned by, and its at
    f.text((top[0] + top[1]) / 2.0, y0 - T - 14, 'top wall: rotation 0', 'f-msg', 'middle')
    f.text(top[0] - 4, y0 + 22, 'at', 'f-lab', 'end')
    f.text(x1 + T + 14, (right[0] + right[1]) / 2.0 + 4, 'right wall: rotation 90', 'f-msg')
    f.text(x1 - 12, right[0] - 8, 'at', 'f-lab', 'end')
    f.text((bottom[0] + bottom[1]) / 2.0, y1 + T + 24, 'bottom wall: rotation 180', 'f-msg', 'middle')
    f.text(bottom[0] + 4, y1 - 12, 'at', 'f-lab')
    f.text(x0 - T - 14, (left[0] + left[1]) / 2.0 + 4, 'left wall: rotation 270', 'f-msg', 'end')
    f.text(x0 + 12, left[0] + 18, 'at', 'f-lab')

    # the plan's frame: the room's inside corner, x to the right, y down, in millimetres
    k = 12
    f.arrow([(x0 + k, y0 + k), (x0 + k + 80, y0 + k)])
    f.arrow([(x0 + k, y0 + k), (x0 + k, y0 + k + 80)])
    f.text(x0 + k + 88, y0 + k + 4, 'x', 'f-lab')
    f.text(x0 + k - 4, y0 + k + 100, 'y', 'f-lab')
    f.text(x0 + k + 10, y0 + k + 22, '0, 0', 'f-num')

    # clockwise, in the middle of the room
    cx, cy, r = (x0 + x1) / 2.0, (y0 + y1) / 2.0, 46
    f.raw('<path class="f-out" d="M%g %g A%g %g 0 1 1 %g %g" marker-end="url(#a-ink)"/>'
          % (cx - r, cy, r, r, cx, cy + r))
    f.text(cx, cy + 4, 'clockwise', 'f-sub', 'middle')

    ly = f.legend(y1 + T + 70, [('amb', 'at: the end of the gap reached first, going clockwise'),
                                ('out', 'the way the opening runs, and a door\'s leaf'),
                                ('back', 'a door\'s swing')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('floor-plan-openings', build, paths=PATHS))
