#!/usr/bin/env python3
"""The rest module's parts and its neighbours, by the thread each runs on.

    python3 diagrams/rest-overview.py --root <deconz-2026-p4>    # images/rest-overview.png
Brief: rest-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import D, MX, S2, S3, S4  # noqa: E402

W = figure.PAGE
BH = 52
PAD = 12
HX, HW = MX, 180                      # the http thread's band
CX, CW = HX + HW + 80, 552            # the core thread's
SX = CX + CW + 80                     # the store thread's
SW = W - MX - SX

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_route.c', 'src/rest/rest_keys.c', 'src/rest/rest_api.c',
         'src/rest/rest_config_api.c', 'src/rest/rest_devices_api.c', 'src/rest/rest_devices.c',
         'src/core/core_actor.c', 'src/core/core.c', 'src/http/http_actor.c', 'src/store/store.c', 'src/app/supervisor.c']
SYMBOLS = []


def build():
    f = figure.Fig(W, 900, 'REST MODULE',
                   'the REST API on the core thread beside the model; '
                   'HTTP, the database and the supervisor only by messages')
    top = f.top
    bx = CX + PAD                     # blocks inside the core band
    bw = CW - 2 * PAD
    hx, hw = HX + PAD, HW - 2 * PAD
    sx, sw = SX + PAD, SW - 2 * PAD

    band = top
    ysup = band + 32
    yact = ysup + BH + 64
    yr1 = yact + BH + 52
    yr2 = yr1 + BH + 40
    ycore = yr2 + BH + 80
    bend = ycore + BH + PAD

    f.band(CX, band, CW, bend - band, 'CORE THREAD')
    f.band(HX, yact - 40, HW, BH + 40 + PAD, 'HTTP THREAD')
    f.band(SX, yact - 40, SW, BH + 40 + PAD, 'STORE THREAD')

    # the core thread
    f.block(bx, ysup, 240, BH, 'supervisor', 'starts and stops it', 'tag')
    f.block(bx, yact, bw, BH + 4, 'rest_actor', 'takes each request, sends its answer; '
            'keeps the API keys; queues the events', 'amb')
    cw = (bw - 2 * S3) / 3.0
    row1 = [('rest_route', 'what a path names'), ('rest_keys', 'the API keys'),
            ('rest_api', 'a call and its answer')]
    row2 = [('rest_config_api', '/config: joining'), ('rest_devices_api', '/devices: the calls'),
            ('rest_devices', '/devices: the JSON')]
    for i, (name, sub) in enumerate(row1):
        f.block(bx + i * (cw + S3), yr1, cw, BH, name, sub)
    f.group(bx, yr2 - 14, bw, 'RESOURCES', 'one per name after /api/<apikey>/')
    for i, (name, sub) in enumerate(row2):
        f.block(bx + i * (cw + S3), yr2, cw, BH, name, sub)
    f.block(bx, ycore, bw, BH, 'core_actor', 'runs the model and the devices',
            'tag')

    # supervisor -> rest_actor
    ax = bx + 120
    f.line([(ax, ysup + BH + 2), (ax, yact - 2)], 'f-out', 'ink', tail=True)
    f.text(ax + S4, ysup + BH + 28, 'start ' + D + ' stop', 'f-msg')
    f.text(ax + S4, ysup + BH + 44, 'started ' + D + ' stopped', 'f-sub')

    # the resources <-> core_actor: plain calls on the same thread
    ax = bx + bw / 2.0
    f.line([(ax, yr2 + BH + 2), (ax, ycore - 2)], 'f-out', 'ink', tail=True)
    f.text(ax + S4, yr2 + BH + 30, 'plain calls', 'f-msg')
    f.text(ax + S4, yr2 + BH + 46, 'read the model ' + D + ' ask for commands', 'f-sub')

    # REST client <-> http actor
    f.block(hx, top, hw, BH, 'REST client', 'an app, a script', 'tag')
    f.block(hx, yact, hw, BH + 4, 'http actor', 'sockets and files', 'tag')
    ax = hx + hw / 2.0 + 30
    f.line([(ax, top + BH + 2), (ax, yact - 2)], 'f-out', 'ink', tail=True)
    f.text(ax + S2, top + BH + 26, 'HTTP', 'f-msg')
    f.text(ax + S2, top + BH + 42, 'WebSocket', 'f-sub')

    # http actor <-> rest_actor: messages
    ym = yact + (BH + 4) / 2.0
    f.line([(hx + hw + 2, ym), (bx - 2, ym)], 'f-out', 'ink', tail=True)
    mid = (hx + hw + bx) / 2.0
    f.text(mid, ym - 8, 'messages', 'f-msg', 'middle')
    f.text(mid, ym + 18, 'requests in', 'f-sub', 'middle')
    f.text(mid, ym + 32, 'answers out', 'f-sub', 'middle')
    f.text(mid, ym + 46, 'events out', 'f-sub', 'middle')

    # rest_actor <-> store: jobs; store <-> zll.db
    f.block(sx, yact, sw, BH + 4, 'store', 'runs jobs on zll.db', 'tag')
    f.line([(bx + bw + 2, ym), (sx - 2, ym)], 'f-out', 'ink', tail=True)
    mid = (bx + bw + sx) / 2.0
    f.text(mid, ym - 8, 'jobs', 'f-msg', 'middle')
    f.text(mid, ym + 18, 'read the API keys', 'f-sub', 'middle')
    f.text(mid, ym + 32, 'write an API key', 'f-sub', 'middle')
    ydb = yr1 + 30
    f.block(sx, ydb, sw, BH, 'zll.db', 'its auth table', 'keep')
    ax = sx + sw / 2.0
    f.line([(ax, yact + BH + 4 + PAD + 2), (ax, ydb - 2)], 'f-out', 'ink', tail=True)
    f.text(ax + S2, yact + BH + 4 + PAD + 26, 'SQL', 'f-sub')

    ly = f.legend(bend + 44, [('amb', 'the only part that sends or takes messages'), ('blk', 'a part'),
                              ('tag', 'another module, or a client'), ('band', 'the thread it runs on'),
                              ('keep', 'shared with deCONZ v2')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-overview', build, paths=PATHS, symbols=SYMBOLS))
