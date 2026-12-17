#!/usr/bin/env python3
"""Finding the RCP when none is named: which USB serial device is which ConBee.

    python3 diagrams/net-rcp.py          # images/net-rcp.png
Brief: net-rcp.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
BW, GAP, BH = 160, 56, 52
COL = [MX + i * (BW + GAP) for i in range(5)]

PATHS = ['src/zigbee/zigbee_rcp.c', 'src/zigbee/zigbee_rcp.h', 'src/app/app_setup.c']
SYMBOLS = ['ZigbeeRcp_Find', 'ZigbeeRcp_Classify', 'ZigbeeRcp_Baud', 'ZIGBEE_RCP_CONBEE_I', 'ZIGBEE_RCP_CONBEE_II',
           'ZIGBEE_RCP_CONBEE_III', 'ZIGBEE_RCP_NONE', 'ZIGBEE_RCP_BAUD', 'ZIGBEE_RCP_BAUD_CONBEE_I']


def build():
    f = figure.Fig(W, 520, 'FINDING THE RCP',
                   'each USB serial device the stack\'s locator lists, asked in turn, by deCONZ v2\'s rule')
    y1 = f.top + 16
    y2 = y1 + BH + 70
    y3 = y2 + BH + 56

    qs = [('1cf1:0030 ?', 'its vendor and product'), ('"ConBee III" ?', 'its product name'),
          ('0403:6015 ?', 'an FTDI bridge'), ('serial "DE…" ?', 'its serial number')]
    for i, (q, sub) in enumerate(qs):
        f.block(COL[i], y1, BW, BH, q, sub)
    mid = y1 + BH / 2.0
    for i in range(3):
        f.arrow([(COL[i] + BW + 1, mid), (COL[i + 1] - 2, mid)])
        f.text(COL[i] + BW + GAP / 2.0, mid - 7, 'yes' if i == 2 else 'no', 'f-sub', 'middle')
    # serial "DE": no, to ConBee I
    f.arrow([(COL[3] + BW + 1, mid), (COL[4] + BW / 2.0, mid), (COL[4] + BW / 2.0, y2 - 2)])
    f.text(COL[3] + BW + GAP / 2.0, mid - 7, 'no', 'f-sub', 'middle')

    res = [('ConBee II', '115200 baud', 'blk', 'yes'), ('ConBee III', '115200 baud', 'blk', 'yes'),
           ('not an RCP', 'passed over', 'gap', 'no'), ('ConBee III', '115200 baud', 'blk', 'yes'),
           ('ConBee I', '57600 baud', 'blk', None)]
    for i, (name, sub, kind, word) in enumerate(res):
        f.block(COL[i], y2, BW, BH, name, sub, kind)
        if word:
            x = COL[i] + BW / 2.0
            f.arrow([(x, y1 + BH + 1), (x, y2 - 2)])
            f.text(x + S2, y1 + BH + 38, word, 'f-sub')

    # every ConBee is named by its serial number
    f.block(COL[0], y3, COL[4] + BW - COL[0], BH, 'usb-serial:<serial>',
            'the first one found is taken; the stack finds it again wherever the system puts it', 'amb')
    for i in (0, 1, 3, 4):
        x = COL[i] + BW / 2.0
        f.arrow([(x, y2 + BH + 1), (x, y3 - 2)])

    yr = y3 + BH + 30
    f.block(COL[0], yr, 2 * BW + GAP, 44, 'RaspBee', 'a UART: never listed, named with --dev', 'brd')

    ly = f.legend(yr + 44 + 36, [('blk', 'a question, or what it found'), ('amb', 'how the RCP is named'),
                                 ('gap', 'not an RCP'), ('brd', 'hardware no question finds')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-rcp', build, paths=PATHS, symbols=SYMBOLS))
