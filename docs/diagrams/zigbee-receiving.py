#!/usr/bin/env python3
"""The way in: a frame from the air, sorted twice, then offered to everything that waits.

    python3 diagrams/receiving.py --root <deconz-2026-p4>    # images/receiving.png
Brief: receiving.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

PAD = 14
SX, SW = MX + PAD, 214          # the spine
GAP = 132                       # spine to branches, room for an arrow's label
X1, BW1 = SX + SW + GAP, 300    # the branches
W = X1 + BW1 + PAD + MX
BH = 48
SH = 40                         # a side exit's height
WH = 36                         # a waiter's height

PATHS = ['vendor/phoscon_zbstack/src/stack/zb_stack.h', 'src/zigbee/zigbee.c', 'src/device/device.c',
         'src/device/device_interview.c', 'src/device/device_bind.c', 'src/device/device_read.c',
         'src/device/device_request.c', 'src/device/device_match.c', 'src/device/device_parse.c']
SYMBOLS = ['Device_OnIndication', 'Device_OnDeviceAnnce', 'DeviceParse_Indication', 'DeviceMatch_OtaFrame']


def side(f, y, label, name, sub, kind='blk'):
    """A side exit: an arrow out of the spine at y, its label above it, to a box centred on y."""
    f.arrow([(SX + SW + 1, y), (X1 - 2, y)])
    f.text(SX + SW + S2, y - 6, label, 'f-msg')
    f.fits(label, 'f-msg', GAP - 2 * S2, 'the arrow %r' % label)
    f.block(X1, y - SH / 2.0, BW1, SH, name, sub, kind)


def down(f, x, y0, y1, label=None):
    f.arrow([(x, y0 + 1), (x, y1 - 2)])
    if label:
        f.text(x + S2, (y0 + y1) / 2.0 + 4, label, 'f-sub')


def build():
    f = figure.Fig(W, 1100, 'RECEIVING',
                   'sorted by the stack, then by the device; then offered to all that waits')
    cx = SX + SW / 2.0
    y = f.top + 4

    # the air
    f.block(SX, y, SW, 40, 'RCP', 'a frame off the air', 'brt', center=True)
    y0 = y + 40
    y = y0 + 40

    # the network thread: the stack sorts first
    tall = 2 * SH + S2
    f.band(MX, y - 30, W - 2 * MX, tall + 40 + BH + 30 + PAD - 4, 'NETWORK THREAD')
    down(f, cx, y0, y)
    f.block(SX, y, SW, tall, 'phoscon_zbstack', 'sorts what came in')
    side(f, y + SH / 2.0, 'Device_annce', 'a join', 'a new device is added and interviewed')
    side(f, y + SH + S2 + SH / 2.0, 'ZDP request', 'the stack answers it',
         'a request to the coordinator: never passed up', 'gap')
    y1 = y + tall
    y = y1 + 40
    down(f, cx, y1, y, 'everything else')
    f.block(SX, y, SW, BH, 'zigbee', 'an indication')
    y1 = y + BH
    yband = y1 + PAD + 10

    # the core thread: the device sorts next
    y = y1 + 64
    down(f, cx, y1, y, 'a net message, to the core thread')
    f.band(MX, yband + 16, W - 2 * MX, 2000, 'CORE THREAD')   # cut to height below
    band_at = len(f.parts) - 2                                 # its rect and its label
    f.block(SX, y, SW, tall, 'device', 'finds the sender')
    side(f, y + SH / 2.0, 'new', 'added, then interviewed', 'not known, but its IEEE address came along')
    side(f, y + SH + S2 + SH / 2.0, 'unknown', 'dropped', 'no device and no IEEE address', 'gap')
    yk = y + tall
    y = yk + 40

    # the offer: everything that waits on the device looks at the frame
    waiters = [('interview', 'the answer to its step'),
               ('binding round', 'the answer to its step'),
               ('item read', 'the answer to its read'),
               ('request', 'a Default Response to its command'),
               ('OTA answer', 'a Query Next Image: no image, sent back')]
    col = len(waiters) * WH + (len(waiters) - 1) * 6
    oy = y + (col - BH) / 2.0
    down(f, cx, yk, oy, 'known, or added')
    f.block(SX, oy, SW, BH, 'device', 'offers it to what waits', 'amb')
    f.text(X1, y - 8, 'each takes only the answer it waits for', 'f-sub')
    bus = SX + SW + GAP / 2.0
    f.line([(SX + SW + 1, oy + BH / 2.0), (bus, oy + BH / 2.0)], 'f-out')
    mids = []
    for i, (name, sub) in enumerate(waiters):
        wy = y + i * (WH + 6)
        f.block(X1, wy, BW1, WH, name, sub)
        mids.append(wy + WH / 2.0)
        f.arrow([(bus, wy + WH / 2.0), (X1 - 2, wy + WH / 2.0)])
    f.line([(bus, mids[0]), (bus, mids[-1])], 'f-out')

    # then the DDF, for a device that has resources
    y1 = oy + BH
    y = y + col + 32
    down(f, cx, y1, y, 'a device with resources')
    f.block(SX, y, SW, BH, 'DDF parse', 'its items\' functions')
    y1 = y + BH
    y = y1 + 36
    down(f, cx, y1, y)
    f.block(SX, y, SW, BH, 'model', 'the device\'s items set')
    yend = y + BH + PAD

    # the core band ends under the model
    rect = f.parts[band_at]
    f.parts[band_at] = rect.replace('height="2000"', 'height="%g"' % (yend - (yband + 16)))

    ly = f.legend(yend + 36, [('amb', 'where the frame is shared out'), ('blk', 'a step'),
                              ('gap', 'where it ends'), ('band', 'the thread it runs on'),
                              ('brd', 'hardware')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-receiving', build, paths=PATHS, symbols=SYMBOLS))
