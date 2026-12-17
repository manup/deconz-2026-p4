#!/usr/bin/env python3
"""The core actor and its neighbours: who reaches it by message, who calls it directly.

    python3 diagrams/core-overview.py          # images/core-overview.png
Brief: core-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4, D  # noqa: E402

W = 1072
BX0, BX1 = MX, W - MX               # the core queue's band
SX0, SX1 = BX0 + 16, BX0 + 136      # the supervisor
CX0, CX1 = SX1 + 96, 0              # the core actor
RX1 = BX1 - 16                      # REST and stats
RX0 = RX1 - 148
CX1 = RX0 - 112

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/core/core_actor.c', 'src/core/core.c', 'src/core/core_actor.h', 'src/model/model.h', 'src/device/device.h',
         'src/zcl_server/zcl_server.h', 'src/group/group.h', 'src/schedule/schedule.h', 'src/rule/rule.h', 'src/alarm/alarm.h', 'src/api_write/api_write.h',
         'src/zigbee/zigbee_msg.h',
         'src/zigbee/zigbee_msg.h', 'src/store/store.h', 'src/runtime/timer.h', 'src/runtime/lifecycle.h',
         'src/rest/rest_actor.c', 'src/webapp/stats_actor.c']
SYMBOLS = ['RT_QUEUE_CORE', 'RT_ACTOR_CORE', 'RT_ACTOR_ZIGBEE0', 'RT_ACTOR_STORE', 'RT_ACTOR_TIMER',
           'RT_ACTOR_REST', 'RT_ACTOR_STATS', 'CoreActor_Watch', 'Device_ChangeByCommands',
           'ZclServer_OnIndication', 'Group_OnIndication', 'Schedules_Turn', 'Rules_OnItem', 'Alarm_Turn', 'ApiWrite_Action', 'Apsde_DataRequest', 'ZIGBEE_M_FORGET_LINK_KEY']


def vpair(f, x, y0, y1, down, up):
    """A message down into the core actor and its answer up, each labelled beside its arrow."""
    f.arrow([(x - 10, y0 + 2), (x - 10, y1 - 2)])
    f.arrow([(x + 10, y1 - 2), (x + 10, y0 + 2)], back=True)
    mid = (y0 + y1) / 2.0
    for i, s in enumerate(down):
        f.text(x - 10 - S2, mid - (len(down) - 1) * 6.5 + 4 + i * 13, s, 'f-sub', 'end')
    for i, s in enumerate(up):
        f.text(x + 10 + S2, mid - (len(up) - 1) * 6.5 + 4 + i * 13, s, 'f-sub')


def build():
    f = figure.Fig(W, 700, 'THE CORE ACTOR',
                   'the seam between the threads and the pure layers: device, zcl_server, group, schedule, rule, alarm, api_write, model')

    # ---- outside, above: the actors on threads of their own
    ty = f.top + 4
    TH = 50
    n = 3
    tw = (CX1 - CX0 - (n - 1) * S4) / float(n)
    tops = [('network 0', 'zigbee actor, own thread', ['its events'], ['data requests,', 'joining, forget']),
            ('timer', 'its own thread', ['expired'], ['arm,', 'stop']),
            ('store', 'zll.db, its own thread', ['job done'], ['load and', 'save jobs'])]

    by = ty + TH + 84                 # the band's top
    cy0 = by + 34                     # the core actor's top
    iy = cy0 + 56                     # the layers inside it: device, zcl_server, group and schedule stacked, the model beside
    ih = 56
    ivg = 14
    cy1 = iy + 7 * ih + 6 * ivg + 48
    BH = cy1 - by + 16
    # the band goes under everything drawn into it
    f.band(BX0, by, BX1 - BX0, BH, 'CORE QUEUE ' + D + ' ONE THREAD')
    for i, (name, sub, down, up) in enumerate(tops):
        x = CX0 + i * (tw + S4)
        f.block(x, ty, tw, TH, name, sub, 'tag')
        vpair(f, x + tw / 2.0, ty + TH, cy0, down, up)

    # the supervisor
    ym = iy + 3.5 * ih + 3 * ivg
    f.block(SX0, ym - 28, SX1 - SX0, 56, 'supervisor', 'starts, stops')
    f.arrow([(SX1 + 2, ym - 10), (CX0 - 2, ym - 10)])
    f.arrow([(CX0 - 2, ym + 10), (SX1 + 2, ym + 10)], back=True)
    f.text((SX1 + CX0) / 2.0, ym - 18, 'start, stop', 'f-sub', 'middle')
    f.text((SX1 + CX0) / 2.0, ym + 26, 'started,', 'f-sub', 'middle')
    f.text((SX1 + CX0) / 2.0, ym + 39, 'stopped', 'f-sub', 'middle')

    # the core actor, with its Core's pure layers inside it
    f.rect(CX0, cy0, CX1 - CX0, cy1 - cy0, 'f-amb')
    f.text(CX0 + S3, cy0 + 22, 'core actor, around one Core (core.c)', 'f-aid')
    f.text(CX0 + S3, cy0 + 38, 'the clocks in ' + D + ' one timer ' + D + ' messages out ' + D + ' logs',
           'f-asub')
    ix0, ix1 = CX0 + S4, CX1 - S4
    gap = 48
    iw = (ix1 - ix0 - gap) / 2.0
    zy = iy + ih + ivg
    gy = zy + ih + ivg
    sy = gy + ih + ivg
    f.block(ix0, iy, iw, ih, 'device layer', 'behaviour: interview, bind, read')
    f.block(ix0, zy, iw, ih, 'zcl_server', 'behaviour: answers devices')
    f.block(ix0, gy, iw, ih, 'group', "behaviour: lights' groups, scenes")
    ry = sy + ih + ivg
    f.block(ix0, sy, iw, ih, 'schedule', 'behaviour: commands at their time')
    f.block(ix0, ry, iw, ih, 'rule', "behaviour: actions on items' events")
    ly0 = ry + ih + ivg
    f.block(ix0, ly0, iw, ih, 'alarm', 'behaviour: the alarm system')
    ay = ly0 + ih + ivg
    f.block(ix0, ay, iw, ih, 'api_write', "deCONZ v2's writes, one sink")
    f.block(ix0 + iw + gap, iy, iw, 7 * ih + 6 * ivg, 'model', 'data: devices, resources, items')
    for y in (iy + ih / 2.0, zy + ih / 2.0, gy + ih / 2.0):
        f.arrow([(ix0 + iw + 2, y), (ix0 + iw + gap - 2, y)])
    f.text(ix0 + iw + gap / 2.0, iy + ih / 2.0 - 8, 'acts on', 'f-sub', 'middle')
    f.text(ix0 + iw + gap / 2.0, zy + ih / 2.0 - 8, 'reads', 'f-sub', 'middle')
    f.text(ix0 + iw + gap / 2.0, gy + ih / 2.0 - 8, 'acts on', 'f-sub', 'middle')
    f.arrow([(ix0 + iw + 2, ry + ih / 2.0), (ix0 + iw + gap - 2, ry + ih / 2.0)])
    f.text(ix0 + iw + gap / 2.0, ry + ih / 2.0 - 8, 'reads', 'f-sub', 'middle')
    f.text(ix0, ay + ih + 26, 'pure: no thread, no clock; called with the time, they answer through sinks',
           'f-asub')

    # REST and stats, on the same thread: plain calls
    rh = 56
    ry0 = cy0 + 8
    ry1 = cy1 - rh - 8
    f.block(RX0, ry0, RX1 - RX0, rh, 'REST actor', 'the REST API')
    f.block(RX0, ry1, RX1 - RX0, rh, 'stats actor', "the web app's page")
    xm = (CX1 + RX0) / 2.0
    ya = ry0 + rh / 2.0
    f.arrow([(RX0 - 2, ya - 10), (CX1 + 2, ya - 10)])
    f.arrow([(CX1 + 2, ya + 10), (RX0 - 2, ya + 10)], back=True)
    f.text(xm, ya - 18, 'plain calls', 'f-sub', 'middle')
    f.text(xm, ya + 26, 'its watch:', 'f-sub', 'middle')
    f.text(xm, ya + 39, 'device events', 'f-sub', 'middle')
    yb = ry1 + rh / 2.0
    f.arrow([(RX0 - 2, yb), (CX1 + 2, yb)])
    f.text(xm, yb - 8, 'reads', 'f-sub', 'middle')

    ly = f.legend(by + BH + 40, [('amb', 'the subject: the core actor'),
                                 ('blk', 'on the core thread'),
                                 ('tag', 'on a thread of its own'),
                                 ('out', 'into the core actor'), ('back', 'out of it')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('core-overview', build, paths=PATHS, symbols=SYMBOLS))
