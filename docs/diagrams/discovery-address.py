#!/usr/bin/env python3
"""Which of the host's addresses the discovery actor tells: the config's, the one reached, the one
on the asker's subnet, the one routed to the group, the first.

    python3 diagrams/discovery-address.py          # images/discovery-address.png
Brief: discovery-address.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
XQ, QW = MX, 300          # the question
XA, AW = 404, 280         # the address told
XE = 716                  # the example
RH, RG = 46, 24           # a row's height, the gap between rows

PATHS = ['src/discovery/discovery_actor.c', 'src/discovery/discovery_ssdp.c']
SYMBOLS = ['DiscoverySsdp_Choose', 'Pl_UdpSource', 'Pl_NetInterfaces']


def build():
    f = figure.Fig(W, 640, 'THE ADDRESS TOLD',
                   'the first question that holds picks it; a request\'s Host field is never one of them')
    y = f.top + 8
    f.group(MX, y, W - 2 * MX, 'the host', 'eth0 192.0.2.10/24 · wlan0 198.51.100.7/24 · lo 127.0.0.1/8; '
            'the group routed from 192.0.2.10')
    f.text(XQ, y + 40, 'asked in turn', 'f-cap')
    f.text(XA, y + 40, 'the address told', 'f-cap')
    f.text(XE, y + 40, 'on this host', 'f-cap')

    rows = [
        ('--http-listen names one', 'IPv4 address', 'that address', 'to every asker',
         'blk', ['--http-listen 192.0.2.10:', 'every answer says 192.0.2.10']),
        ('/description.xml asked', None, 'the address it reached', 'the client connected to it',
         'blk', ['a GET to 198.51.100.7:', 'its URLBase is 198.51.100.7']),
        ('the asker on a subnet', "of the host's", "the host's on that subnet", 'an M-SEARCH\'s answer',
         'amb', ['an M-SEARCH from 198.51.100.40:', 'answered with 198.51.100.7']),
        ('the group routed', None, 'the address sent from', 'a NOTIFY, or any other asker',
         'blk', ['a NOTIFY, or a search from', '203.0.113.5: 192.0.2.10']),
        ('else', None, 'the first IPv4 address', 'neither loopback nor link-local',
         'blk', ['no route to the group:', '192.0.2.10, eth0 the first']),
    ]
    y0 = y + 56
    for i, (q, qsub, a, asub, kind, ex) in enumerate(rows):
        ry = y0 + i * (RH + RG)
        f.block(XQ, ry, QW, RH, q, qsub, 'tag')
        f.block(XA, ry, AW, RH, a, asub, kind)
        f.arrow([(XQ + QW + 2, ry + RH / 2.0), (XA - 2, ry + RH / 2.0)])
        if i < len(rows) - 1:
            f.text(XQ + QW + S2, ry + RH / 2.0 - 6, 'yes', 'f-sub')
        for k, line in enumerate(ex):
            f.fits(line, 'f-sub', W - MX - XE, 'the example')
            f.text(XE, ry + RH / 2.0 - 3 + k * 16, line, 'f-sub')
        if i < len(rows) - 1:
            x = XQ + 40
            f.arrow([(x, ry + RH + 2), (x, ry + RH + RG - 2)])
            f.text(x + S2, ry + RH + RG / 2.0 + 4, 'no', 'f-sub')
    yb = y0 + len(rows) * (RH + RG) - RG

    ly = f.legend(yb + 40, [('tag', 'a question'), ('blk', 'the address told'),
                            ('amb', 'the usual answer to a search')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('discovery-address', build, paths=PATHS, symbols=SYMBOLS))
