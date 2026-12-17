#!/usr/bin/env python3
"""deCONZ v2 beside p4: where the Zigbee network runs, and what both share.

    python3 diagrams/readme-compare.py          # images/readme-compare.png
Brief: readme-compare.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/zigbee', 'src/rest', 'src/model/model_db.c', 'src/ddf/ddf_scan.c']
SYMBOLS = ['ZigbeeRcp_Find', 'DdfScan_Directory']

CW = 400
BH = 54


def column(f, x, title, sub, host, hsub, host2, h2sub, link, stick, ssub, kind_net):
    f.group(x, f.top + 20, CW, title, sub)
    y = f.top + 44
    f.band(x, y, CW, 2 * BH + 50, 'HOST')
    f.block(x + S3, y + 26, CW - 2 * S3, BH, host, hsub, 'blk')
    f.block(x + S3, y + 26 + BH + 8, CW - 2 * S3, BH - 10, host2, h2sub, kind_net[0])
    sy = y + 2 * BH + 50 + 50
    f.line([(x + CW / 2.0, y + 2 * BH + 51), (x + CW / 2.0, sy - 1)], 'f-out', 'ink', tail=True)
    f.text(x + CW / 2.0 + S2, y + 2 * BH + 80, link, 'f-sub')
    f.block(x, sy, CW, BH + 10, stick, ssub, kind_net[1])
    dy = sy + BH + 10 + 40
    f.line([(x + CW / 2.0, sy + BH + 11), (x + CW / 2.0, dy - 1)], 'f-out', 'ink', tail=True)
    f.text(x + CW / 2.0 + S2, sy + BH + 34, '802.15.4', 'f-sub')
    f.block(x, dy, CW, 40, 'Zigbee devices', None, 'tag', center=True)
    return y, dy + 40


def build():
    f = figure.Fig(W, 600, 'DECONZ V2 AND P4',
                   'p4 runs the Zigbee network on the host; the stick is only its radio')
    x1, x2 = MX, W - MX - CW
    y, b = column(f, x1, 'deCONZ v2', 'today', 'deCONZ', 'the REST API, devices, the GUI',
                  'the stick\'s driver', 'talks to the network in the firmware', 'its serial protocol',
                  'ConBee or RaspBee', 'its firmware runs the Zigbee network', ('blk', 'amb'))
    column(f, x2, 'deCONZ p4', 'this prototype', 'deconz', 'the REST API, the web app, devices',
           'the Zigbee network', 'its own stack, in the process', 'Spinel, on USB or a UART',
           'ConBee or RaspBee', 'Phoscon RCP: only the radio', ('amb', 'blk'))
    # what both share, between the two
    mx0, mx1 = x1 + CW, x2
    cx = (mx0 + mx1) / 2.0
    sw = mx1 - mx0 - 2 * S3
    f.block(mx0 + S3, y + 26, sw, BH, 'zll.db', 'the same file', 'keep', center=True)
    f.block(mx0 + S3, y + 26 + BH + 8, sw, BH - 10, 'DDFs', 'the same files', 'tag', center=True)
    ly = f.legend(b + 34, [('amb', 'where the Zigbee network runs'), ('blk', 'a part'), ('band', 'the host'),
                           ('keep', "deCONZ v2's file, shared")])
    f.text(MX, ly + 22, 'A network deCONZ v2 formed is not taken over: devices are paired again with p4.', 'f-sub')
    f.h = ly + 22 + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('readme-compare', build, paths=PATHS, symbols=SYMBOLS))
