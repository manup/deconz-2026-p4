#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""The zdp module and its neighbours. The brief is zdp-overview.brief.md.

The device profile codec, in amber, between the device module above and base below; net sits
beside device and never meets it, model beside it reads and writes the descriptors it keeps.

    python3 diagrams/zdp-overview.py          # images/zdp-overview.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, D  # noqa: E402

W = 960
BH = 56
PATHS = ['src/zdp/zdp_codec.c', 'src/device', 'src/zcl_server', 'src/net', 'src/model/model_keep.c',
         'src/model/model_neighbor.c', 'src/base/u_bstream_ex.h']


def build():
    f = figure.Fig(W, 600, 'THE ZDP MODULE',
                   'the device profile\'s frames for device and zcl_server; it keeps nothing and '
                   'sends nothing')

    # the columns: the band and the codec on the left, net and model on the right
    sideW = 220
    bandX0, bandX1 = MX, W - MX - sideW - 80
    sideX = W - MX - sideW

    # ---- device, and net beside it
    y1 = f.top + 8
    f.block(bandX0, y1, bandX1 - bandX0, BH, 'device, zcl_server',
            'the interview ' + D + ' bindings ' + D + ' neighbours ' + D + ' a device\'s leave '
            + D + ' a node\'s manufacturer')
    f.block(sideX, y1, sideW, BH, 'net', 'to and from the radio')
    ym = y1 + BH / 2.0
    f.line([(bandX1 + 2, ym), (sideX - 2, ym)], 'f-out', 'ink', tail=True)
    f.text((bandX1 + sideX) / 2.0, ym - 8, 'frames', 'f-sub', 'middle')

    # ---- the band: the codec
    yb = y1 + BH + 84
    pad = S3
    bandH = 14 + S3 + BH + pad + 6
    f.band(bandX0, yb, bandX1 - bandX0, bandH, 'zdp')
    cy = yb + 14 + S3 + 6
    cx = bandX0 + pad
    cw = bandX1 - bandX0 - 2 * pad
    f.block(cx, cy, cw, BH, 'zdp_codec', 'descriptors ' + D + ' bindings ' + D + ' neighbour tables '
            + D + ' leave', 'amb')

    # device <-> the band: what goes down, what comes back
    mid = (bandX0 + bandX1) / 2.0
    dx, ux = mid - 70, mid + 70
    f.arrow([(dx, y1 + BH + 2), (dx, yb - 2)])
    f.arrow([(ux, yb - 2), (ux, y1 + BH + 2)], back=True)
    ty = y1 + BH + 38
    f.text(dx - S2, ty, 'what to send', 'f-sub', 'end')
    f.text(dx - S2, ty + 14, 'a frame received', 'f-sub', 'end')
    f.text(ux + S2, ty, 'the octets to send', 'f-sub')
    f.text(ux + S2, ty + 14, 'what the frame holds', 'f-sub')

    # ---- model beside the band
    f.block(sideX, cy, sideW, BH, 'model', 'keeps descriptors in zll.db')
    a, b = cx + cw + 2, sideX - 2
    f.arrow([(b, cy + 18), (a, cy + 18)])
    f.arrow([(a, cy + BH - 14), (b, cy + BH - 14)], back=True)
    f.text((a + b) / 2.0 + 6, cy + 10, 'a descriptor', 'f-sub', 'middle')

    # ---- base under the band
    y3 = yb + bandH + 56
    f.block(bandX0, y3, bandX1 - bandX0, BH, 'base', 'byte streams: the only module it builds on')
    f.arrow([(mid, cy + BH + 2), (mid, y3 - 2)])

    ly = f.legend(y3 + BH + 40, [('amb', 'the subject: the codec'), ('blk', 'a module'),
                                  ('band', 'the zdp module'), ('out', 'what is handed over'), ('back', 'what comes back')])
    f.h = ly + S3
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zdp-overview', build, paths=PATHS))
