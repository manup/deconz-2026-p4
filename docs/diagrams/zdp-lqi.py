#!/usr/bin/env python3
"""A router's neighbour table, read a page at a time with Mgmt_Lqi.

    python3 diagrams/zdp-lqi.py          # images/zdp-lqi.png
Brief: zdp-lqi.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S2, S4  # noqa: E402

W = 1072
TX, TW, RH = 690, 358, 26            # the table gathered: x, width, a row's height

PATHS = ['src/zdp/zdp_codec.c', 'src/zdp/zdp_codec.h', 'src/device/device_neighbors.c', 'src/device/device.h']
SYMBOLS = ['ZdpCodec_MgmtLqiReq', 'ZdpCodec_ParseLqiTable', 'ZDP_CODEC_LQI_RECORD_MAX', 'ZDP_MGMT_LQI_REQ',
           'ZDP_MGMT_LQI_RSP', 'DEVICE_NEIGHBORS_RECORD_MAX', 'DEVICE_NEIGHBORS_PAGES_MAX', 'DEVICE_NEIGHBORS_EVERY_MS']

PAGES = [(0, 3), (3, 3), (6, 1)]     # (start index, records) of a table of 7
ENTRIES = 7


def build():
    f = figure.Fig(W, 700, 'A NEIGHBOUR TABLE, PAGE BY PAGE',
                   'each answer holds at most three records; the next request starts where it ended')
    seq = figure.Seq(f, {'dev': (130, 'device layer', 'core thread'),
                         'rt': (520, 'a router', 'its endpoint 0')}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)
    rows = []
    for i, (start, n) in enumerate(PAGES):
        seq.msg('dev', 'rt', 'Mgmt_Lqi_req  start %d' % start, 'its step as sequence number' if i == 0 else None)
        y = seq.msg('rt', 'dev', 'Mgmt_Lqi_rsp  %d of %d from %d' % (n, ENTRIES, start),
                    'entries, start index, the page\'s records' if i == 0 else None, back=True)
        rows.append(y)
    seq.self_msg('dev', 'start 7: all 7 read', 'the round ends; the next table in a minute')
    end = seq.end()

    # the table gathered, filled page by page
    ty = f.top + 8
    f.group(TX, ty + 12, TW, 'gathered', 'the router\'s neighbours')
    y0 = ty + 34
    k = 0
    fills = []
    for p, (start, n) in enumerate(PAGES):
        top = y0 + start * RH
        body = []
        for r in range(n):
            g = figure.Fig(W, 10)
            g.block(TX + 40, top + r * RH, TW - 40, RH - 2, 'neighbour %d' % (start + r), None, 'blk')
            body.append(''.join(g.parts))
            f.block(TX + 40, top + r * RH, TW - 40, RH - 2, 'neighbour %d' % (start + r), None, 'blk')
            k += 1
        f.bracket(TX + 32, top + 1, top + n * RH - 3, 'page %d' % (p + 1))
        fills.append((top, n, ''.join(body)))
    yl = y0 + ENTRIES * RH + 18
    f.text(TX, yl, 'it stops at the table\'s end, at an empty page,', 'f-sub')
    f.text(TX, yl + 15, 'at 64 records or at 24 pages', 'f-sub')

    ly = f.legend(max(end, yl + 15) + 34, [('out', 'a request'), ('back', 'an answer'),
                                           ('blk', 'a neighbour record'), ('br', 'one answer\'s records')])
    m = motion.Motion(f, 'zdp-lqi', period=12)
    seq.play(m, t0=0.6, step=1.4)
    for p, (top, n, body) in enumerate(fills):
        t = 0.6 + (2 * p + 1) * 1.4 + 0.45
        g = figure.Fig(W, 10)
        for r in range(n):
            g.block(TX + 40, top + r * RH, TW - 40, RH - 2, 'neighbour %d' % (PAGES[p][0] + r), None, 'amb')
        m.at(t, t + 1.0, ''.join(g.parts))
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zdp-lqi', build, paths=PATHS, symbols=SYMBOLS))
