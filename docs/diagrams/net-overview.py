#!/usr/bin/env python3
"""The network module's parts, the threads they run on, and the neighbours they talk to.

    python3 diagrams/overview.py --root <deconz-2026-p4>     # images/overview.png
Brief: overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 940
BH = 50
L0, L1 = 40, 380            # zigbee's column
K0, K1 = 400, 584           # the db sync's column
R0, R1 = 640, 900           # the store's column

PATHS = ['src/zigbee/zigbee_actor.c', 'src/zigbee/zigbee.c', 'src/zigbee/zigbee_requests.c', 'src/zigbee/zigbee_channel.c', 'src/zigbee/zigbee_permit.c',
         'src/zigbee/zigbee_db_sync.c', 'src/zigbee/zigbee_save.c', 'src/zigbee/zigbee_state_db.c', 'src/zigbee/zigbee_rcp.c',
         'src/zigbee/zigbee_msg.h', 'src/store/store.h', 'src/runtime/lifecycle.h', 'src/core/core_actor.c', 'src/core/core.c',
         'src/app/app_setup.c', 'vendor/phoscon_zbstack/src/stack/zb_stack.h']
SYMBOLS = ['ZigbeeActor_Init', 'Zigbee_Turn', 'ZigbeeDbSync_Tick', 'ZigbeeSave_IsDue', 'ZigbeeRcp_Find',
           'Store_Submit', 'Lifecycle_Report', 'ZIGBEE_M_APS_DATA_REQUEST']


def vlink(f, x, y0, y1, name, sub=None, both=True):
    f.line([(x, y0 + 2), (x, y1 - 2)], 'f-out', 'ink', tail=both)
    mid = (y0 + y1) / 2.0
    if sub:
        f.text(x + S3, mid - 2, name, 'f-msg')
        f.text(x + S3, mid + 13, sub, 'f-sub')
    else:
        f.text(x + S3, mid + 4, name, 'f-sub')


def build():
    f = figure.Fig(W, 1000, 'NETWORK MODULE',
                   'one Zigbee network on a thread of its own; the model talks to it in messages, '
                   'the store keeps it')

    # ---- outside, above
    y0 = f.top + 4
    f.block(L0, y0, 240, BH, 'supervisor', 'starts and stops it', 'tag')
    f.block(300, y0, K1 - 300, BH, 'model', 'the client: core_actor', 'tag')

    # ---- the zigbee0 thread
    bt = y0 + BH + 72
    yA = bt + 30
    yB = yA + BH + 56
    NH = 188
    yD = yB + NH + 64
    bb = yD + BH + S4
    f.band(MX, bt, K1 + S4 - MX, bb - bt, 'NET0 THREAD')

    # the arrows run on into the band; their labels sit above it
    for x, name, sub in ((160, 'start · stop', 'started · failed · stopped'),
                         (420, 'ZIGBEE_M_* messages', 'requests in, events out')):
        f.line([(x, y0 + BH + 2), (x, yA - 2)], 'f-out', 'ink', tail=True)
        f.text(x + S3, y0 + BH + 32, name, 'f-msg')
        f.text(x + S3, y0 + BH + 47, sub, 'f-sub')

    f.block(L0, yA, K1 - L0, BH, 'zigbee_actor',
            'messages in, calls on net; net\'s events out as messages')

    # net: the container of zigbee_requests, zigbee_channel and zigbee_permit
    f.rect(L0, yB, L1 - L0, NH, 'f-amb')
    f.fits('zigbee', 'f-aid', L1 - L0 - 2 * S3, 'its block')
    f.text(L0 + S3, yB + 24, 'zigbee', 'f-aid')
    sub = 'the stack\'s lifecycle, its requests and joining'
    f.fits(sub, 'f-asub', L1 - L0 - 2 * S3, 'zigbee')
    f.text(L0 + S3, yB + 41, sub, 'f-asub')
    iw = (L1 - L0 - 3 * S3) / 2.0
    iy = yB + NH - 2 * (S3 + 48)
    f.block(L0 + S3, iy, iw, 48, 'zigbee_requests', 'requests till confirmed')
    f.block(L0 + 2 * S3 + iw, iy, iw, 48, 'zigbee_channel', 'picks a new channel')
    f.block(L0 + S3, iy + 48 + S3, L1 - L0 - 2 * S3, 48, 'zigbee_permit', 'when the routers are told to permit joining')

    f.block(K0, yB, K1 - K0, BH, 'zigbee_db_sync', 'loads it, saves it when due')

    vlink(f, 200, yA + BH, yB, 'calls · events')
    vlink(f, 430, yA + BH, yB, 'load · tick · last save')

    f.block(L0, yD, L1 - L0, BH, 'Zb_Stack', 'phoscon_zbstack: the stack, the RCP\'s port', 'tag')
    vlink(f, 200, yB + NH, yD, 'APS requests', 'confirms · frames · state')

    # ---- the store's thread
    st = yB - 30
    sb = yB + 80 + BH + S4
    f.band(R0 - S4, st, R1 + S4 - (R0 - S4), sb - st, 'STORE THREAD')
    f.block(R0, yB, R1 - R0, BH, 'store', 'runs jobs; owns the connection', 'tag')
    f.block(R0, yB + 80, R1 - R0, BH, 'zigbee_state_db', 'the network\'s rows')
    ky = yB + 25
    f.line([(K1 + 2, ky), (R0 - 2, ky)], 'f-out', 'ink', tail=True)
    f.text((K1 + R0) / 2.0, ky - 8, 'jobs', 'f-sub', 'middle')
    f.line([(770, yB + BH + 2), (770, yB + 78)], 'f-out', 'ink')
    f.text(770 + S2, yB + BH + 20, 'runs', 'f-sub')

    f.block(R0, yD, R1 - R0, BH, 'zll.db', 'shared with deCONZ v2', 'keep')
    vlink(f, 770, yB + 80 + BH, yD, 'read · write', both=True)

    # ---- outside, below
    yE = bb + 56
    RW = 290
    f.block(L0, yE, RW, BH, 'RCP', 'a ConBee or a RaspBee', 'brt')
    vlink(f, 200, yD + BH, yE, 'serial port')
    f.block(400, yE, K1 - 400, BH, 'zigbee_rcp', 'which ConBee is attached')
    f.block(R0, yE, R1 - R0, BH, 'app setup', 'names the RCP, configures', 'tag')
    ey = yE + BH / 2.0
    f.arrow([(R0 - 2, ey), (K1 + 2, ey)])
    f.text((K1 + R0) / 2.0, ey - 8, 'asks', 'f-sub', 'middle')
    f.arrow([(400 - 2, ey), (L0 + RW + 2, ey)])
    f.text((L0 + RW + 400) / 2.0, ey - 8, 'finds', 'f-sub', 'middle')

    ly = f.legend(yE + BH + 40, [('amb', 'knows no thread, clock or actor'), ('blk', 'a part'),
                                  ('tag', 'another module'), ('band', 'the thread it runs on'),
                                  ('keep', 'not only ours'), ('brd', 'hardware')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-overview', build, paths=PATHS, symbols=SYMBOLS))
