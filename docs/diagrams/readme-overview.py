#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""What deconz p4 sits between, for the README's opening. The brief is readme-overview.brief.md.

Read top-down: the clients, the one process, the radio stick, the devices. The process is the
figure's subject, in amber; its two files stand beside it.
Everything that is not the process or the stick is drawn alike, as what is around it.

    python3 diagrams/readme-overview.py     # images/readme-overview.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import D, MX, S2, S3, S4, S5  # noqa: E402

W = 840
X0, X1 = MX, 560               # the main column: clients, process, stick, devices
RX = X1 + 72                   # the files beside the process
RW = W - MX - RX
BH, BG = 46, 8
LINK = 64                      # the air between two rows, an arrow and its label in it
PAD = S3                       # the band's inside margin

CLIENTS = [('browser', 'the web app'), ('REST client', 'an app %s a script %s curl' % (D, D))]
PROCESS = [
    ('web app %s REST API' % D, 'served on one HTTP port'),
    ('devices', 'interviewed, read and driven as their DDFs say'),
    ('Zigbee network', 'phoscon_zbstack: the whole Zigbee stack runs here'),
]
FILES = [('DDFs', 'indexed at the start', False),
         ('zll.db', 'devices %s keys %s the network' % (D, D), True)]

# What the figure claims is in the tree: each box that stands for code.
PATHS = ['src/webapp', 'webapp/index.html', 'src/rest', 'src/http', 'src/device', 'src/ddf/ddf_scan.c',
         'src/zigbee/zigbee.c', 'src/zigbee/zigbee_rcp.c', 'vendor/phoscon_zbstack', 'src/store/store.c']
SYMBOLS = ['zll.db', 'ARGS_HTTP_PORT', 'ZigbeeRcp_Find', 'DdfScan_Directory']


def link(f, xs, y0, y1, name, sub, lx):
    """Arrows both ways between two rows, at each x, with a name and a plain line at lx."""
    for x in xs:
        f.line([(x, y0 + 2), (x, y1 - 2)], 'f-out', 'ink', tail=True)
    mid = (y0 + y1) / 2.0
    f.text(lx, mid - 2, name, 'f-msg')
    f.text(lx, mid + 13, sub, 'f-sub')


def build():
    f = figure.Fig(W, 900)
    y = f.top
    cw = (X1 - X0 - S2) / 2.0
    for i, (name, sub) in enumerate(CLIENTS):
        f.block(X0 + i * (cw + S2), y, cw, BH, name, sub, 'tag')
    y += BH

    band = y + LINK
    centres = [X0 + cw / 2.0, X0 + cw + S2 + cw / 2.0]
    link(f, centres, y, band, 'HTTP', 'one port, 8080 by default', centres[0] + S3)

    bh = 26 + len(PROCESS) * (BH + BG) - BG + PAD
    f.band(X0, band, X1 - X0, bh, 'DECONZ %s ONE PROCESS ON THE HOST' % D)
    by = band + 26
    rows = []
    for name, sub in PROCESS:
        f.block(X0 + PAD, by, X1 - X0 - 2 * PAD, BH, name, sub, 'amb')
        rows.append(by)
        by += BH + BG
    y = band + bh

    # the files beside the process: the DDFs are only read, zll.db is read and written
    for (name, sub, both), ry in zip(FILES, rows[1:]):
        f.block(RX, ry, RW, BH, name, sub, 'tag')
        mid = ry + BH / 2.0
        if both:
            f.line([(RX - 2, mid), (X1 + 2, mid)], 'f-out', 'ink', tail=True)
        else:
            f.line([(RX - 2, mid), (X1 + 2, mid)], 'f-out', 'ink')

    stick = y + LINK
    net_x = X0 + (X1 - X0) / 2.0
    link(f, [net_x], y, stick, 'Spinel', 'over USB or a UART', net_x + S3)
    f.block(X0, stick, X1 - X0, 52, 'ConBee or RaspBee',
            'runs Phoscon RCP firmware: it is only the radio', 'brt')
    y = stick + 52

    devices = y + LINK
    link(f, [net_x], y, devices, '802.15.4', 'Zigbee over the air, 2.4 GHz', net_x + S3)
    f.block(X0, devices, X1 - X0, BH, 'Zigbee devices',
            'lights %s plugs %s sensors %s switches' % (D, D, D), 'tag')
    y = devices + BH

    ly = f.legend(y + 36, [('amb', 'the program'), ('brd', 'the radio stick'),
                           ('tag', 'around it')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('readme-overview', build, paths=PATHS, symbols=SYMBOLS))
