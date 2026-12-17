#!/usr/bin/env python3
"""The layers of a Zigbee frame: which module wraps each on the way out and unwraps it on the way in.

    python3 diagrams/layers.py --root <deconz-2026-p4>    # images/layers.png
Brief: layers.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

BH = 52                          # a module's box
SH = 36                          # a strip's block
RG = 20                          # between rows
PAD = 12                         # inside a band
XO = MX + 14                     # the way out, down
XI = MX + 50                     # the way in, up
XM = MX + 82                     # the modules
MW = 200
HW = 72                          # a header's block
XA = XM + MW + 24 + 4 * HW       # the ZCL or ZDP frame: one column in every row
AW = 160
ZW = 200                         # the stack's zdo, beside aps
XZ = XA + AW + 96
W = XZ + ZW + PAD + MX

# one row per module: (name, sub, strip of (name, kind, width) right to left from the frame's end)
FRAME = ('ZCL or ZDP', 'amb', AW)
ROWS = [('DDF', 'payloads; reads items', [('ZCL payload', 'amb', 120)]),
        ('device', 'ZCL and ZDP, with zcl and zdp', [FRAME, ('APS fields', 'tag', 2 * HW)]),
        ('zigbee', 'carries both, as they are', [('payload', 'gap', AW), ('APS fields', 'gap', 2 * HW)]),
        ('aps', 'the APS frame', [('payload', 'gap', AW), ('APS', 'tag', HW)]),
        ('nwk · mac · rcp', 'every layer under APS', [('payload', 'gap', AW + HW), ('NWK', 'tag', HW),
                                                     ('MAC', 'tag', HW), ('Spinel', 'tag', HW)]),
        ('RCP', 'the radio', [])]

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/zcl/zcl_codec.c', 'src/zdp/zdp_codec.c', 'src/device/device.c', 'src/device/device_parse.c',
         'src/zigbee/zigbee.c', 'src/zigbee/zigbee_msg.c',
         'vendor/phoscon_zbstack/src/zb/aps/aps_frame.c', 'vendor/phoscon_zbstack/src/zb/zdo/zdo.c',
         'vendor/phoscon_zbstack/src/zb/nwk/nwk_frame.c', 'vendor/phoscon_zbstack/src/zb/mac_frame.c',
         'vendor/phoscon_zbstack/src/rcp/spinel.c']
SYMBOLS = ['Apsde_DataRequest', 'ZigbeeApsDataRequest', 'ZclCodec_Command', 'ZdpCodec_NodeDescReq',
           'DeviceParse_CommandPayload', 'DeviceParse_Indication']


def build():
    f = figure.Fig(W, 760, 'LAYERS',
                   'only device and the DDF look inside ZCL and ZDP; each layer below adds its header '
                   'and carries the rest unread')
    y0 = f.top + 40
    ys = [y0 + i * (BH + RG) for i in range(len(ROWS))]
    # the gaps where a band ends and the next begins, and room for the stack's name
    for i in range(2, len(ys)):
        ys[i] += 28
    for i in range(3, len(ys)):
        ys[i] += 24
    ys[5] += 20

    # the threads, and the stack as a group inside the network thread
    xb = XM - PAD
    f.band(xb, ys[0] - 30, W - MX - xb, ys[1] + BH + PAD - (ys[0] - 30), 'CORE THREAD')
    f.band(xb, ys[2] - 30, W - MX - xb, ys[4] + BH + PAD - (ys[2] - 30), 'NETWORK THREAD')
    f.group(XM, ys[3] - 10, W - MX - PAD - XM, 'phoscon_zbstack')

    for (name, sub, strip), y in zip(ROWS, ys):
        kind = 'brt' if name == 'RCP' else 'blk'
        f.block(XM, y, MW, BH, name, sub, kind)
        x = XA + AW
        for sname, skind, sw in strip:
            f.block(x - sw, y + (BH - SH) / 2.0, sw, SH, sname, None, skind, center=True)
            x -= sw

    # the stack's own ZDP, beside aps: in and out at endpoint 0
    ya = ys[3]
    f.block(XZ, ya, ZW, BH, 'zdo', 'requests and announcements', 'blk')
    ym = ya + BH / 2.0
    f.line([(XA + AW + 4, ym), (XZ - 3, ym)], 'f-out', 'ink', tail=True)
    xc = (XA + AW + XZ) / 2.0
    for k, ln in enumerate(['ZDP for the', 'coordinator']):
        f.text(xc, ym + 20 + k * 14, ln, 'f-sub', 'middle')
        f.fits(ln, 'f-sub', XZ - XA - AW - 12, 'the zdo branch')

    # the way out, down; the way in, up
    top, bot = ys[0] + 6, ys[5] + BH / 2.0
    f.arrow([(XO, top), (XO, bot)])
    f.arrow([(XI, bot), (XI, top)])
    f.text(XO, top - 12, 'out', 'f-lab', 'middle')
    f.text(XI, top - 12, 'in', 'f-lab', 'middle')
    f.line([(XO + 2, bot), (XM - 2, bot)], 'f-out')

    ly = f.legend(ys[5] + BH + 40,
                  [('amb', 'ZCL or ZDP, where it is built and read'),
                   ('tag', 'what this module adds and reads'), ('gap', 'carried, not read'),
                   ('band', 'the thread it runs on'), ('brd', 'hardware')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-layers', build, paths=PATHS, symbols=SYMBOLS))
