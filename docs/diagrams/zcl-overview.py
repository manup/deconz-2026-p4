#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""The zcl module and its neighbours. The brief is zcl-overview.brief.md.

Two codecs, in amber, between the device module above and base below; net sits beside device
and never meets them, model beside them reads and writes the descriptors it keeps.

    python3 diagrams/zcl-overview.py          # images/zcl-overview.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4, D  # noqa: E402

W = 960
BH = 56
PATHS = ['src/zcl/zcl_codec.c', 'src/zcl/zdp_codec.c', 'src/device', 'src/zcl_server', 'src/net', 'src/model/model_keep.c',
         'src/model/model_keep_group.c', 'src/model/model_keep_rule.c', 'src/model/model_keep_sensor.c',
         'src/base/u_bstream_ex.h', 'src/base/u_sstream_ex.h']


def build():
    f = figure.Fig(W, 600, 'THE ZCL MODULE',
                   'two codecs between device, zcl_server and their frames; they keep nothing and '
                   'send nothing')

    # the columns: the band and the codecs on the left, net and model on the right
    sideW = 220
    bandX0, bandX1 = MX, W - MX - sideW - 80
    sideX = W - MX - sideW

    # ---- device, and net beside it
    y1 = f.top + 8
    f.block(bandX0, y1, bandX1 - bandX0, BH, 'device, zcl_server',
            'the interview ' + D + ' bindings ' + D + ' item reads and writes ' + D + ' reports into items '
            + D + ' the coordinator\'s answers')
    f.block(sideX, y1, sideW, BH, 'net', 'to and from the radio')
    ym = y1 + BH / 2.0
    f.line([(bandX1 + 2, ym), (sideX - 2, ym)], 'f-out', 'ink', tail=True)
    f.text((bandX1 + sideX) / 2.0, ym - 8, 'frames', 'f-sub', 'middle')

    # ---- the band: the two codecs
    yb = y1 + BH + 84
    pad = S3
    bandH = 14 + S3 + BH + pad + 6
    f.band(bandX0, yb, bandX1 - bandX0, bandH, 'ZCL')
    cy = yb + 14 + S3 + 6
    cw = (bandX1 - bandX0 - 2 * pad - S4) / 2.0
    zclX = bandX0 + pad
    zdpX = zclX + cw + S4
    f.block(zclX, cy, cw, BH, 'cluster library codec', 'attributes ' + D + ' reporting ' + D
            + ' commands ' + D + ' text', 'amb')
    f.block(zdpX, cy, cw, BH, 'device profile codec', 'descriptors ' + D + ' bindings', 'amb')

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

    # ---- model beside the band, on the device profile codec's side
    f.block(sideX, cy, sideW, BH, 'model', 'keeps descriptors in zll.db')
    a, b = zdpX + cw + 2, sideX - 2
    f.arrow([(b, cy + 18), (a, cy + 18)])
    f.arrow([(a, cy + BH - 14), (b, cy + BH - 14)], back=True)
    f.text((a + b) / 2.0 + 6, cy + 10, 'a descriptor', 'f-sub', 'middle')

    # ---- base under the band
    y3 = yb + bandH + 56
    f.block(bandX0, y3, bandX1 - bandX0, BH, 'base', 'byte and text streams: the only module it builds on')
    for x in (zclX + cw / 2.0, zdpX + cw / 2.0):
        f.arrow([(x, cy + BH + 2), (x, y3 - 2)])

    ly = f.legend(y3 + BH + 40, [('amb', 'the subject: the two codecs'), ('blk', 'a module'),
                                  ('band', 'the zcl module'), ('out', 'what is handed over'), ('back', 'what comes back')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zcl-overview', build, paths=PATHS))
