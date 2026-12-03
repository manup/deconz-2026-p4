#!/usr/bin/env python3
"""How a picture on the plan follows a device: a resource link names both.

    python3 diagrams/floor-plan-binding.py --root <p4>   # images/floor-plan-binding.png
Brief: floor-plan-binding.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

LW, MW, RW, G = 250, 330, 250, 96     # the plan's, the links' and the devices' columns, the gaps
XL = MX + 12
XM = XL + LW + G
XR = XM + MW + G
W = XR + RW + 12 + MX
BH, ST = 52, 20                        # a row's height, the space between rows

PATHS = ['graphics/opening/door.json', 'graphics/opening/window.json', 'graphics/mark/light.json',
         'graphics/mark/device.json', 'src/api_write/api_write_resourcelink.c', 'webapp/js/plan.js']


def build():
    f = figure.Fig(W, 520, 'HOW THE PLAN FOLLOWS DEVICES',
                   'the plan names no device; a resource link names an instance by its id, '
                   'then the device it follows')
    pad = 12
    y0 = f.top + 30
    rows = [y0 + i * (BH + ST) for i in range(4)]
    bottom = rows[3] + BH + pad

    # the three columns' bands first, so every arrow is drawn over them
    f.band(XL - pad, y0 - 30, LW + 2 * pad, bottom - (y0 - 30), 'THE PLAN, home/ground')
    f.band(XM - pad, y0 - 30, MW + 2 * pad, bottom - (y0 - 30), 'RESOURCE LINKS')
    f.band(XR - pad, y0 - 30, RW + 2 * pad, bottom - (y0 - 30), 'THE USER\'S DEVICES')

    # the plan file on the gateway, its instances
    f.block(XL, rows[0], LW, BH, 'living room door', 'instance 11')
    f.block(XL, rows[1], LW, BH, 'living room light', 'instance 20')
    f.block(XL, rows[2], LW, BH, 'front door', 'instance 10')
    f.block(XL, rows[3], LW, BH, 'door contact', 'instance 28')

    # the links, one per bound instance
    f.text(XM + MW / 2.0, rows[0] + BH / 2.0 + 4, 'no link: only a picture', 'f-sub', 'middle')
    links = [(rows[1], '/graphics/home/ground/20', 'then /devices/00:0b:57:ff:fe:00:00:01'),
             (rows[2], '/graphics/home/ground/10', 'then /devices/00:15:8d:00:01:00:00:09'),
             (rows[3], '/graphics/home/ground/28', 'then /devices/00:15:8d:00:01:00:00:09')]
    for y, first, then in links:
        f.block(XM, y, MW, BH, first, then, 'amb')
        ym = y + BH / 2.0
        f.arrow([(XM - 1, ym), (XL + LW + 2, ym)])
        f.arrow([(XM + MW + 1, ym), (XR - 2, ym)])

    # the user's devices, as the REST API names them
    f.block(XR, rows[1], RW, BH, 'the Living room light', '/devices/00:0b:57:ff:fe:00:00:01', 'brd')
    f.block(XR, rows[2], RW, rows[3] + BH - rows[2], 'the Front door sensor', '/devices/00:15:8d:00:01:00:00:09', 'brd')

    ly = f.legend(bottom + 34, [('amb', 'a resource link'), ('blk', 'an instance in the plan'),
                                ('brd', 'a device')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('floor-plan-binding', build, paths=PATHS))
