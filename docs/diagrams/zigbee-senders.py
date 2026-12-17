#!/usr/bin/env python3
"""What starts a send: eight senders on the core thread, one send they share, apsde's.

    python3 diagrams/senders.py --root <deconz-2026-p4>    # images/senders.png
Brief: senders.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

PAD = 14
XO, OW = MX, 104                 # the REST client, outside the band
TX0 = XO + OW + 30               # the start column, inside the band
TX1 = TX0 + 232                  # its right edge
SX, SW = TX1 + 34, 210           # the senders
BX, BW = SX + SW + 70, 150       # the one send
NX, NW = BX + BW + 46, 110       # where it goes on
W = NX + NW + MX
BH, RG = 48, 14                  # a sender's height, the gap between them

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/rest/rest_devices_api.c', 'src/device/device_change.c', 'src/device/device_interview.c',
         'src/device/device_bind.c', 'src/device/device_read.c', 'src/device/device_match.c',
         'src/device/device.c', 'src/group/group.c', 'src/zcl_server/zcl_server.c', 'src/zdp/zdp_mgmt_lqi.c']
SYMBOLS = ['Device_ChangeByCommands', 'DeviceInterview_Start', 'DeviceBind_Start', 'DeviceRead_Tick',
           'DeviceMatch_OtaFrame', 'Apsde_DataRequest', 'Group_Turn', 'ZclServer_OnIndication', 'ZdpMgmtLqi_Turn']

# (sender, what it sends, what starts it: two lines)
SENDERS = [('request', 'its commands, then reads', None),
           ('interview', 'asks what a device is', ['a join, or a frame from a', 'device not interviewed yet']),
           ('binding round', 'bindings and reports', ['its interview done, an', 'announcement, or due again']),
           ('item reads', 'items that fall due', ['the read tick, one device', 'at a time, network up']),
           ('OTA answer', 'no image available', ['a device asks for', 'a new image']),
           ('group', 'Groups and Scenes', ['a group or a scene', 'changed, a light heard']),
           ('zcl_server', 'answers, IAS Zone', ['a device\'s frame, a', 'zone to enrol']),
           ('Mgmt_Lqi round', 'neighbour tables', ['a minute after the last', 'table, network up'])]


def build():
    f = figure.Fig(W, 600, 'SENDERS',
                   'eight senders, all on the core thread; only the request comes from a user')
    y0 = f.top + 46
    n = len(SENDERS)
    col = n * BH + (n - 1) * RG

    f.band(TX0 - PAD, y0 - 34, BX + BW + PAD - (TX0 - PAD), col + 34 + 44, 'CORE THREAD')
    f.group(SX, y0 - 10, SW, 'senders', 'device, group, zcl_server, zdp_mgmt_lqi')

    mids = []
    for i, (name, sub, start) in enumerate(SENDERS):
        y = y0 + i * (BH + RG)
        ym = y + BH / 2.0
        mids.append(ym)
        f.block(SX, y, SW, BH, name, sub)
        if start:
            for k, ln in enumerate(start):
                f.text(TX1, ym - 3 + k * 14, ln, 'f-sub', 'end')
                f.fits(ln, 'f-sub', TX1 - TX0, 'the start of %r' % name)
            f.arrow([(TX1 + S2, ym), (SX - 2, ym)])
        f.arrow([(SX + SW + 1, ym), (BX - 2, ym)])

    # the request's start: a REST client, through rest, which calls the device layer directly
    ym = mids[0]
    f.block(XO, ym - 20, OW, 40, 'REST client', None, 'tag', center=True)
    rx = TX0 + 40
    f.block(rx, ym - 20, TX1 - rx, 40, 'rest', 'a POST of commands')
    f.arrow([(XO + OW + 1, ym), (rx - 2, ym)])
    f.arrow([(TX1 + 1, ym), (SX - 2, ym)])

    # apsde's one send, and on to the network thread
    f.block(BX, y0, BW, col, 'apsde', 'Apsde_DataRequest', 'amb', center=True)
    yc = y0 + col / 2.0
    f.block(NX, yc - 26, NW, 52, 'zigbee', 'network thread', 'tag', center=True)
    f.arrow([(BX + BW + 1, yc), (NX - 2, yc)])

    f.text(TX0, y0 + col + 30, 'between messages, the core actor\'s one timer wakes each sender at its '
           'next deadline', 'f-sub')

    ly = f.legend(y0 + col + 44 + 36, [('amb', 'where every sender joins the path'),
                                        ('blk', 'a sender, or a module'), ('tag', 'outside the core thread'),
                                        ('band', 'the thread it runs on')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zigbee-senders', build, paths=PATHS, symbols=SYMBOLS))
