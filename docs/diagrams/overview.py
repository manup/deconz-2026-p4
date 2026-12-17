#!/usr/bin/env python3
"""The whole program at run time: its threads, the actors on them, and what lies outside.

Content only: the style and the renderer are figure.py's. Brief: overview.brief.md.

    python3 diagrams/overview.py        # images/overview.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import D, MX, S2, S3, S4  # noqa: E402

W = 1040
BH = 46
LAB = 24                       # a band's caps label and the air under it
PAD = 12

PATHS = ['src/http/http_actor.c', 'src/discovery/discovery_actor.c', 'src/discovery/discovery_msg.h',
         'src/rest/rest_actor.c', 'src/webapp/stats_actor.c',
         'src/core/core_actor.c', 'src/core/core.c', 'src/app/supervisor.c', 'src/zigbee/zigbee_actor.c',
         'src/store/store.c', 'src/store/sql.c', 'src/runtime/timer.c',
         'src/platform/pl_posix.c', 'src/platform/pl_win32.c',
         'src/http/http_msg.h', 'src/zigbee/zigbee_msg.h', 'src/store/store.h',
         'vendor/phoscon_zbstack', 'vendor/sqlite3']
# the thread names Rt_StartThread is given, and the calls rest and stats make into the model
SYMBOLS = ['RT_QUEUE_CORE', 'RT_QUEUE_ZIGBEE0', 'RT_QUEUE_STORE', 'RT_QUEUE_IO', 'RT_QUEUE_TIMER', 'RT_QUEUE_DISCOVERY',
           'DISCOVERY_M_ASK',
           'CoreActor_State', 'Device_ChangeByCommands', 'HTTP_M_REQUEST', 'ZIGBEE_M_APS_DATA_REQUEST',
           'STORE_M_JOB', 'LIFECYCLE_M_START', 'TIMER_M_EXPIRED']


def two_way(f, x0, y0, x1, y1):
    f.line([(x0, y0), (x1, y1)], 'f-out', 'ink', tail=True)


def build():
    f = figure.Fig(W, 1000, 'OVERVIEW: THE ACTORS ON THEIR THREADS',
                   'each thread owns what it talks to; threads meet only in messages')
    y0 = f.top + S2

    # ---- outside, above
    f.block(MX, y0, 660 - MX, BH, 'clients on the LAN', 'the web app\'s page %s REST clients %s '
            'those that find the gateway' % (D, D), 'tag')
    f.block(680, y0, W - MX - 680, BH, 'DDF directories', 'what each device is, as JSON and JavaScript', 'tag')

    # ---- io
    y1 = y0 + BH + 40
    f.band(MX, y1, 400, LAB + BH + PAD, 'IO THREAD')
    f.block(MX + PAD, y1 + LAB, 400 - 2 * PAD, BH, 'http', 'every socket: HTTP/1.1 and WebSockets')
    two_way(f, MX + 200, y0 + BH + 2, MX + 200, y1 - 2)
    f.text(MX + 200 + S2, y0 + BH + 24, 'HTTP %s WebSocket' % D, 'f-sub')

    # ---- discovery, beside io: SSDP's socket, and the handler of /description.xml's site
    gx, gw = MX + 400 + 48, 660 - MX - 400 - 48
    f.band(gx, y1, gw, LAB + BH + PAD, 'DISCOVERY THREAD')
    f.block(gx + PAD, y1 + LAB, gw - 2 * PAD, BH, 'discovery', 'SSDP, description.xml')
    two_way(f, gx + gw / 2.0, y0 + BH + 2, gx + gw / 2.0, y1 - 2)
    f.text(gx + gw / 2.0 + S2, y0 + BH + 24, 'SSDP', 'f-sub')
    two_way(f, MX + 400 - PAD + 2, y1 + LAB + BH / 2.0, gx + PAD - 2, y1 + LAB + BH / 2.0)

    # ---- core
    y2 = y1 + LAB + BH + PAD + 52
    core_h = LAB + BH + 40 + BH + PAD
    f.band(MX, y2, W - 2 * MX, core_h, 'CORE THREAD')
    rx, sx, bw = MX + PAD, 260, 200
    top_row, low_row = y2 + LAB, y2 + LAB + BH + 40
    f.block(sx, top_row, bw, BH, 'rest', 'the REST API')
    f.block(rx, top_row, bw, BH, 'stats', 'the web app\'s overview')
    # discovery asks rest for the gateway's identity
    ix = gx + gw / 2.0
    f.line([(ix, y1 + LAB + BH + PAD + 2), (ix, top_row + BH / 2.0), (sx + bw + 2, top_row + BH / 2.0)],
           'f-out', 'ink', tail=True)
    f.chip(ix + S3, y1 + LAB + BH + PAD + 14, 'discovery_msg.h')
    f.block(rx, low_row, 760 - rx, BH, 'core', 'the model and the device layer: '
            'everything known about the devices', 'amb')
    f.block(776, low_row, W - MX - PAD - 776, BH, 'supervisor', 'starts and stops each actor')
    # rest and stats read the model where it lives, in the core actor: a call, no message
    for cx in (rx + bw / 2.0, sx + bw / 2.0):
        f.line([(cx, top_row + BH + 2), (cx, low_row - 2)], 'f-back', 'line')
    f.text(sx + bw / 2.0 + S2, top_row + BH + 25, 'function calls', 'f-sub')
    # the http actor's handlers
    for cx in (rx + bw / 2.0, sx + bw / 2.0):
        two_way(f, cx, y1 + LAB + BH + 2, cx, top_row - 2)
    f.chip(rx + bw / 2.0 + S3, y1 + LAB + BH + PAD + 14, 'http_msg.h')
    # the DDFs, indexed before any actor runs, each compiled when a device asks
    dx = 740
    f.arrow([(dx, y0 + BH + 2), (dx, low_row - 2)])
    f.text(dx + S2, y1 + 30, 'indexed at start, each', 'f-sub')
    f.text(dx + S2, y1 + 44, 'compiled when asked for', 'f-sub')

    # ---- zigbee0, store, timer
    y3 = y2 + core_h + 56
    bh3 = LAB + BH + PAD
    nx, nw = MX, 296
    stx, stw = 368, 296
    tx = 712
    f.band(nx, y3, nw, bh3, 'NET0 THREAD')
    f.block(nx + PAD, y3 + LAB, 116, BH, 'zigbee', 'network 0')
    f.block(nx + PAD + 116 + S2, y3 + LAB, nw - 2 * PAD - 116 - S2, BH, 'phoscon_zbstack',
            'the Zigbee stack', 'keep')
    f.band(stx, y3, stw, bh3, 'STORE THREAD')
    f.block(stx + PAD, y3 + LAB, 116, BH, 'store', 'one connection')
    f.block(stx + PAD + 116 + S2, y3 + LAB, stw - 2 * PAD - 116 - S2, BH, 'SQLite', None, 'keep')
    f.band(tx, y3, W - MX - tx, bh3, 'TIMER THREAD')
    f.block(tx + PAD, y3 + LAB, W - MX - tx - 2 * PAD, BH, 'timer', 'timeouts, as messages to any actor')

    ax = nx + 150
    two_way(f, ax, y2 + core_h + 2, ax, y3 - 2)
    f.chip(ax + S3, y2 + core_h + 16, 'zigbee_msg.h')
    bx = stx + 150
    two_way(f, bx, y2 + core_h + 2, bx, y3 - 2)
    f.chip(bx + S3, y2 + core_h + 16, 'store.h')
    my = y3 + bh3 / 2.0
    two_way(f, nx + nw + 2, my, stx - 2, my)

    # ---- outside, below
    y4 = y3 + bh3 + 40
    f.block(nx, y4, nw, BH, 'ConBee %s RaspBee' % D, 'the radio (RCP), on USB or a UART', 'brt')
    f.block(stx, y4, stw, BH, 'zll.db', 'the data directory\'s database', 'tag')
    two_way(f, ax, y3 + bh3 + 2, ax, y4 - 2)
    two_way(f, bx, y3 + bh3 + 2, bx, y4 - 2)

    # ---- the platform layer under every thread
    y5 = y4 + BH + 36
    f.group(MX, y5, W - 2 * MX, 'platform/', 'under every thread: the only code of src/ that calls the system')
    f.block(MX, y5 + 18, 640, 40, 'pl_posix', 'Linux %s macOS %s the BSDs' % (D, D))
    f.block(MX + 640 + S2, y5 + 18, W - 2 * MX - 640 - S2, 40, 'pl_win32', 'Windows: a stub', 'owe')

    ly = f.legend(y5 + 18 + 40 + 34, [('amb', 'the devices\' state'), ('band', 'a thread'),
                                     ('blk', 'a module'), ('keep', 'vendored'),
                                     ('tag', 'outside the process'), ('brd', 'hardware'),
                                     ('owe', 'a stub'), ('out', 'a message, or I/O'),
                                     ('back', 'a call on the same thread')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('overview', build, paths=PATHS, symbols=SYMBOLS))
