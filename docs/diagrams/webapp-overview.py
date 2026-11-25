#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""The web app's parts and its neighbours: the page reads from the stats actor and writes
through the REST API. The brief is webapp-overview.brief.md.

    python3 diagrams/webapp-overview.py          # images/webapp-overview.png
    python3 diagrams/webapp-overview.py --check
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4, D  # noqa: E402

W = 1060
X0, X1 = 180, W - MX            # the content column, right of the band names
BH = 52
PAD = 14                        # a band's room around its blocks
COLS = 4
G = 24
CW = (X1 - X0 - 2 * PAD - (COLS - 1) * G) / float(COLS)


def col(i):
    return X0 + PAD + i * (CW + G)


def mid(i):
    return col(i) + CW / 2.0


PATHS = ['webapp/index.html', 'webapp/js/live.js', 'webapp/js/state.js', 'webapp/js/views',
         'webapp/js/api.js', 'src/webapp/stats_actor.c', 'src/webapp/stats_json.c',
         'src/webapp/webapp_files.h', 'src/http/http_actor.h', 'src/rest/rest_actor.h',
         'src/app/app_setup.c']
SYMBOLS = ['STATS_M_ASK', 'STATS_M_REPORT', 'RT_ACTOR_STATS', 'RT_ACTOR_REST']


def band(f, y, h, name, sub):
    f.band(X0, y, X1 - X0, h)
    f.text(MX, y + 22, name, 'f-lab')
    f.text(MX, y + 38, sub, 'f-sub')


def build():
    f = figure.Fig(W, 900, 'THE WEB APP',
                   'the page reads snapshots from the stats actor and writes through the REST API; '
                   'the two meet only in core\'s state')

    # ---- the browser
    yb = f.top + 4
    hb = BH + 2 * PAD + 18
    band(f, yb, hb, 'browser', 'the page')
    y = yb + PAD + 18
    f.text(col(0), y - 8, 'webapp/', 'f-lab')
    f.block(col(0), y, CW, BH, 'live', 'WebSocket, or polls', 'amb')
    f.block(col(1), y, CW, BH, 'state', 'snapshots folded in', 'amb')
    f.block(col(2), y, CW, BH, 'views', 'overview ' + D + ' devices', 'amb')
    f.block(col(3), y, CW, BH, 'api', 'the REST API, a pasted key', 'amb')
    ym = y + BH / 2.0
    for i in range(3):
        f.arrow([(col(i) + CW + 1, ym), (col(i + 1) - 2, ym)])
    yb1 = yb + hb

    # ---- the io thread: one port, two sites
    yi = yb1 + 78
    hi = BH + 2 * PAD + 18
    band(f, yi, hi, 'io thread', 'the http actor, one port')
    y = yi + PAD + 18
    f.block(col(0), y, 2 * CW + G, BH, 'web app site', 'the page\'s files ' + D + ' /stats', 'blk')
    f.block(col(2), y, CW, BH, 'webapp_files', 'the page, built in', 'amb')
    f.block(col(3), y, CW, BH, 'REST API site', 'every other path', 'blk')
    f.arrow([(col(2) - 1, y + BH / 2.0), (col(1) + CW + 2, y + BH / 2.0)])
    yi0, yi1 = y, y + BH

    # browser <-> io: read on the left, write on the right
    yl = yb1 - PAD
    x = mid(0)
    f.arrow([(x, yi0 - 2), (x, yl + 2)], back=True)
    f.text(x + S2, yb1 + 32, 'a snapshot', 'f-msg')
    f.text(x + S2, yb1 + 47, 'no key asked', 'f-sub')
    x = mid(3)
    f.arrow([(x, yl + 2), (x, yi0 - 2)])
    f.text(x + S2, yb1 + 32, '/api/<key>/…', 'f-msg')
    f.text(x + S2, yb1 + 47, 'commands, joining', 'f-sub')

    # ---- the core thread
    yc = yi + hi + 78
    hc = BH + 2 * PAD + 18
    band(f, yc, hc, 'core thread', 'one queue')
    y = yc + PAD + 18
    f.block(col(0), y, CW, BH, 'stats actor', 'gathers a snapshot', 'amb')
    f.block(col(1), y, CW, BH, 'stats_json', 'the snapshot as JSON', 'amb')
    f.block(col(2), y, CW, BH, 'core\'s state', 'model ' + D + ' joining', 'blk')
    f.block(col(3), y, CW, BH, 'REST actor', 'requests, joining', 'blk')
    ym = y + BH / 2.0
    f.arrow([(col(0) + CW + 1, ym), (col(1) - 2, ym)])
    f.line([(col(2) - 2, ym), (col(1) + CW + 2, ym)], 'f-back', 'line')
    f.arrow([(col(3) - 1, ym), (col(2) + CW + 2, ym)])
    yc0, yc1 = y, y + BH

    # io <-> core
    x = mid(0)
    f.arrow([(x - 30, yi1 + 2), (x - 30, yc0 - 2)])
    f.arrow([(x + 30, yc0 - 2), (x + 30, yi1 + 2)], back=True)
    f.text(x + 30 + S2, yi1 + 28, 'the snapshot', 'f-msg')
    f.text(x + 30 + S2, yi1 + 43, 'kept in the http store', 'f-sub')
    f.text(x - 30 - S2, yi1 + 28, '/stats', 'f-msg', 'end')
    x = mid(3)
    f.arrow([(x, yi1 + 2), (x, yc0 - 2)])
    f.text(x + S2, yi1 + 28, 'every API call', 'f-sub')

    # ---- the other threads, asked for their reports
    yo = yc + hc + 78
    ho = BH + 2 * PAD
    band(f, yo, ho, 'their own threads', 'asked, never read')
    y = yo + PAD
    f.block(col(0), y, CW, BH, 'store', 'zll.db', 'blk')
    f.block(col(1), y, CW, BH, 'network 0', 'the RCP', 'blk')
    f.block(col(2), y, CW, BH, 'http actor', 'its own report', 'blk')
    x = mid(0)
    f.arrow([(x - 30, yc1 + 2), (x - 30, yo - 2)])
    f.arrow([(x + 30, yo - 2), (x + 30, yc1 + 2)], back=True)
    f.text(x - 30 - S2, yc1 + 28, 'STATS_M_ASK', 'f-msg', 'end')
    f.text(x + 30 + S2, yc1 + 28, 'STATS_M_REPORT', 'f-msg')
    f.text(x + 30 + S2, yc1 + 43, 'a copy, made on the owner\'s thread', 'f-sub')
    yend = yo + ho

    ly = f.legend(yend + 34, [('amb', 'this module'), ('blk', 'a neighbour'),
                              ('band', 'the thread it runs on'), ('out', 'a request'),
                              ('back', 'what comes back')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('webapp-overview', build, paths=PATHS, symbols=SYMBOLS))
