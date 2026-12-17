#!/usr/bin/env python3
"""Where an APS request waits on its way out, and what holds it back at each point. The
counts and the deadline are read from the code each time the figure is drawn.

    python3 diagrams/aps-limits.py --root <deconz-2026-p4>    # images/aps-limits.png
Brief: aps-limits.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = figure.PAGE
X0 = MX + 12                    # the blocks' left edge, inside the bands
LANE = W - MX - 96              # the confirm's way back up
X1 = LANE - 36                  # the blocks' right edge
G = 12
SW = (X1 - X0 - 5 * G) / 6.0    # a sender's width

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/device/device.h', 'src/device/device.c', 'src/device/device_read.c',
         'src/device/device_request.c', 'src/device/device_interview.c', 'src/device/device_bind.c',
         'src/device/device_match.c', 'src/mgmt_lqi/mgmt_lqi.c', 'src/group/group.c', 'src/zcl_server/zcl_server.c', 'src/core/core_actor.c', 'src/core/core.c', 'src/zigbee/zigbee_requests.h', 'src/zigbee/zigbee.c',
         'vendor/phoscon_zbstack/src/stack/zb_stack.h']
SYMBOLS = ['DEVICE_INTERVIEWS_AT_ONCE', 'DEVICE_BINDINGS_AT_ONCE', 'APSDE_REQUESTS_OUT_MAX',
           'ZIGBEE_REQUESTS_CAPACITY', 'ZIGBEE_REQUEST_TIMEOUT_MS']


def const(rel, name):
    """A #define's number, read from the tree."""
    with open(os.path.join(figure.ROOT, rel)) as f:
        m = re.search(r'#define\s+%s\s+(\d+)u?\b' % name, f.read())
    if not m:
        raise SystemExit('aps-limits: %s has no #define %s' % (rel, name))
    return int(m.group(1))


def build():
    interviews = const('src/device/device.h', 'DEVICE_INTERVIEWS_AT_ONCE')
    rounds = const('src/device/device.h', 'DEVICE_BINDINGS_AT_ONCE')
    out = const('src/apsde/apsde.h', 'APSDE_REQUESTS_OUT_MAX')
    capacity = const('src/zigbee/zigbee_requests.h', 'ZIGBEE_REQUESTS_CAPACITY')
    timeout = const('src/zigbee/zigbee_requests.h', 'ZIGBEE_REQUEST_TIMEOUT_MS') // 1000

    f = figure.Fig(W, 760, 'REQUESTS IN FLIGHT',
                   'each sender holds itself back; the network\'s table is the one limit every '
                   'request meets')
    BH = 56

    # the core thread: the senders and the one send
    yc = f.top + 8
    ys = yc + 48
    y1 = ys + BH + 44
    yce = y1 + BH + S3
    f.band(MX, yc, LANE - MX + 20, yce - yc, 'CORE THREAD')
    f.group(X0, ys - 14, X1 - X0, 'senders', 'the device layer\'s wait on one request for a device at a time; the answers never wait')
    senders = [('interview', '%d devices at once' % interviews, 'blk'),
               ('binding round', '%d devices at once' % rounds, 'blk'),
               ('item reads', 'no visit while %d are out' % out, 'blk'),
               ('REST request', 'none while %d are out' % out, 'blk'),
               ('Mgmt_Lqi round', 'none while %d are out' % out, 'blk'),
               ('answers', 'OTA, group, zcl_server', 'blk')]
    xs = [X0 + i * (SW + G) for i in range(6)]
    for x, (name, sub, kind) in zip(xs, senders):
        f.block(x, ys, SW, BH, name, sub, kind)

    f.block(X0, y1, X1 - X0, BH, 'apsde',
            'Apsde_DataRequest hands each request to the network thread and counts it until its confirm; '
            'Apsde_OnConfirm names the owner it goes back to')
    for x in xs:
        f.arrow([(x + SW / 2.0, ys + BH + 1), (x + SW / 2.0, y1 - 2)])

    # the network thread: zigbee's table
    yn = yce + 28
    yt = yn + 48
    TH = 112
    yne = yt + TH + S4
    f.band(MX, yn, LANE - MX + 20, yne - yn, 'NETWORK THREAD')
    f.group(X0, yt - 14, X1 - X0, 'zigbee', 'the network')
    f.arrow([((X0 + X1) / 2.0, y1 + BH + 1), ((X0 + X1) / 2.0, yt - 2)])
    f.rect(X0, yt, X1 - X0, TH, 'f-amb')
    f.text(X0 + S3, yt + 24, 'request table', 'f-aid')
    f.text(X0 + S3, yt + 42, '%d requests, every device\'s' % capacity, 'f-asub')
    f.text(X0 + S3, yt + 58, 'each confirmed within %d s' % timeout, 'f-asub')
    f.text(X0 + S3, yt + 74, 'of being taken', 'f-asub')
    f.text(X0 + S3, yt + 96, 'full: confirmed "no room" at once', 'f-asub')
    qx = X0 + 300
    qw = 250
    f.block(qx, yt + 28, qw, BH, 'queued', 'until up, and the stack has room')
    sx = qx + qw + 60
    f.block(sx, yt + 28, X1 - S3 - sx, BH, 'sent', 'until the stack\'s confirm')
    f.arrow([(qx + qw + 1, yt + 28 + BH / 2.0), (sx - 2, yt + 28 + BH / 2.0)])

    # below: the stack and the radio
    yz = yne + 28
    f.block(X0, yz, X1 - X0, BH, 'phoscon_zbstack',
            'takes a request when it has room, and reports its outcome under net\'s tag', 'tag')
    f.arrow([(sx + 60, yt + 28 + BH + 1), (sx + 60, yz - 2)])
    yr = yz + BH + 28
    f.block(X0, yr, X1 - X0, 40, 'RCP', 'the radio', 'brt', center=True)
    f.arrow([((X0 + X1) / 2.0, yz + BH + 1), ((X0 + X1) / 2.0, yr - 2)])

    # the confirm's way back up, on the right
    ya = yz + BH / 2.0
    yb = yt + 28 + BH / 2.0 + 10
    f.line([(X1 + 1, ya), (LANE, ya), (LANE, yb), (X1 - S3 + 2, yb)], 'f-back', 'line')
    f.text(LANE + S2, (ya + yb) / 2.0 - 6, 'confirm,', 'f-sub')
    f.text(LANE + S2, (ya + yb) / 2.0 + 8, 'net\'s tag', 'f-sub')
    yu = yt + 16
    yv = y1 + BH / 2.0
    f.line([(X1 + 1, yu), (LANE, yu), (LANE, yv), (X1 + 2, yv)], 'f-back', 'line')
    f.text(LANE + S2, (yu + yv) / 2.0 - 6, 'confirm,', 'f-sub')
    f.text(LANE + S2, (yu + yv) / 2.0 + 8, 'the sender\'s', 'f-sub')
    f.text(LANE + S2, (yu + yv) / 2.0 + 22, 'own tag', 'f-sub')

    ly = f.legend(yr + 40 + 36, [('amb', 'the one limit for every device'), ('blk', 'a part of p4'),
                                 ('tag', 'outside p4'), ('band', 'a thread'),
                                 ('out', 'the request'), ('back', 'its confirm')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-limits', build, paths=PATHS, symbols=SYMBOLS))
