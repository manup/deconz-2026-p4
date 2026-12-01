#!/usr/bin/env python3
"""The discovery module and its neighbours: the clients on the LAN, SSDP's group, the http actor
and the REST actor.

    python3 diagrams/discovery-overview.py          # images/discovery-overview.png
Brief: discovery-overview.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072
XC, CW = 24, 150          # the clients
XG, GW = 244, 210         # the group, the http actor
XD, DW = 554, 210         # the discovery actor, discovery_ssdp
XR, RW = 862, 174         # the REST actor, its band inside the right margin
PAD = 12

PATHS = ['src/discovery/discovery_actor.c', 'src/discovery/discovery_ssdp.c', 'src/discovery/discovery_msg.h',
         'src/http/http_actor.c', 'src/rest/rest_actor.c']
SYMBOLS = ['DISCOVERY_M_ASK', 'DISCOVERY_M_IDENTITY', 'DISCOVERY_SSDP_GROUP', 'DISCOVERY_SSDP_PORT',
           'HTTP_M_REQUEST', 'HTTP_M_ANSWER']


def build():
    f = figure.Fig(W, 560, 'THE DISCOVERY MODULE',
                   'its own thread answers SSDP and /description.xml; the gateway\'s identity is the REST actor\'s')
    r1 = f.top + 40
    ah = 190                    # the actor's height: the group's two rows, the answer, the http actor's rows
    r3 = r1 + ah + 36           # discovery_ssdp
    bot = r3 + 52

    f.band(XD - PAD, r1 - 30, DW + 2 * PAD, bot + PAD - (r1 - 30), 'DISCOVERY THREAD')
    f.band(XR - PAD, r1 - 30, RW + 2 * PAD, 70 + 30 + PAD, 'CORE THREAD')
    hy = r1 + 136
    f.band(XG - PAD, hy - 30, GW + 2 * PAD, 54 + 30 + PAD, 'IO THREAD')

    f.block(XC, r1, CW, ah, 'clients', 'on the LAN', 'tag', center=True)
    f.text(XC + CW / 2.0, r1 + ah / 2.0 + 27, 'homebridge-deconz,', 'f-sub', 'middle')
    f.text(XC + CW / 2.0, r1 + ah / 2.0 + 41, 'the Phoscon app', 'f-sub', 'middle')
    f.block(XG, r1, GW, 54, '239.255.255.250', "SSDP's group, port 1900", 'tag')
    f.block(XD, r1, DW, ah, 'discovery_actor', 'answers, tells, asks')
    f.block(XD, r3, DW, 52, 'discovery_ssdp', 'writes SSDP and the description')
    f.block(XR, r1, RW, 70, 'REST actor', "the gateway's identity:", 'tag')
    f.text(XR + S3, r1 + 35 + 27, 'bridge id, uuid, name, port', 'f-sub')
    f.block(XG, hy, GW, 54, 'http actor', '/description.xml, passed on', 'tag')

    # SSDP: a search in through the group, NOTIFYs out through it
    y1, y2 = r1 + 18, r1 + 40
    f.arrow([(XC + CW + 2, y1), (XG - 2, y1)])
    f.arrow([(XG + GW + 2, y1), (XD - 2, y1)])
    f.text(XG + GW + S2, y1 - 6, 'M-SEARCH', 'f-msg')
    f.arrow([(XD - 2, y2), (XG + GW + 2, y2)])
    f.arrow([(XG - 2, y2), (XC + CW + 2, y2)])
    f.text(XG + GW + S2, y2 + 15, 'NOTIFY', 'f-msg')

    # the answer: to the searcher alone, under the group
    y3 = r1 + 78
    f.arrow([(XD - 2, y3), (XC + CW + 2, y3)])
    f.text(XD - S3, y3 - 6, 'an answer, to the searcher alone', 'f-msg', 'end')
    f.text(XD - S3, y3 + 15, 'its LOCATION: http://<address>:<port>/description.xml', 'f-sub', 'end')
    f.rect(XC + CW + 40 - 4, y3 - 7, 8, 14, 'f-now', rx=1)

    # /description.xml: through the http actor
    y4, y5 = hy + 18, hy + 40
    f.arrow([(XC + CW + 2, y4), (XG - 2, y4)])
    f.text(XC + CW + S2, y4 - 6, 'GET', 'f-msg')
    f.arrow([(XG + GW + 2, y4), (XD - 2, y4)])
    f.text(XG + GW + S2, y4 - 6, 'request', 'f-sub')
    f.arrow([(XD - 2, y5), (XG + GW + 2, y5)], back=True)
    f.text(XG + GW + S2, y5 + 15, 'description', 'f-sub')
    f.arrow([(XG - 2, y5), (XC + CW + 2, y5)], back=True)

    # the identity
    f.arrow([(XD + DW + 2, y1), (XR - 2, y1)])
    f.text(XD + DW + S2, y1 - 6, 'ask', 'f-sub')
    f.arrow([(XR - 2, y2), (XD + DW + 2, y2)], back=True)
    f.text(XD + DW + S2, y2 + 15, 'identity', 'f-sub')

    # the actor calls its writer
    x = XD + DW / 2.0
    f.line([(x, r1 + ah + 2), (x, r3 - 2)], 'f-out', 'ink')
    f.text(x + S2, (r1 + ah + r3) / 2.0 + 4, 'plain calls', 'f-sub')

    # in motion: told once the identity is known, then searched, answered, read
    m = motion.Motion(f, 'discovery-overview', period=14)
    cx, cy, room = MX, r3 + 22, XD - PAD - MX - S4
    m.still(motion.text(cx, cy, 'in order', 'f-msg'))
    m.still(motion.text(cx, cy + 18, 'the identity known, NOTIFYs; a search answered; the description read',
                        'f-sub'))
    steps = [
        (0.4, 2.6, 'the identity', 'asked each second until the bridge id is known; nothing is told before',
         [([(XD + DW + 2, y1), (XR - 2, y1)], 0.4, 1.2), ([(XR - 2, y2), (XD + DW + 2, y2)], 1.6, 2.4)]),
        (2.6, 4.4, 'NOTIFY', 'three to the group, one a target; again every 20 s',
         [([(XD - 2, y2), (XC + CW + 2, y2)], 2.8, 3.8)]),
        (4.4, 7.4, 'M-SEARCH, answered', 'each target it names answered apart, to the searcher alone',
         [([(XC + CW + 2, y1), (XD - 2, y1)], 4.6, 5.6), ([(XD - 2, y3), (XC + CW + 2, y3)], 6.0, 7.0)]),
        (7.4, 12.6, 'GET /description.xml', 'through the http actor: its name, a serial of its bridge id, its uuid',
         [([(XC + CW + 2, y4), (XD - 2, y4)], 7.6, 8.8), ([(XD - 2, y5), (XC + CW + 2, y5)], 9.6, 10.8)]),
    ]
    for t0, t1, head, words, runs in steps:
        m.at(t0, t1, m.text(cx, cy, head, 'f-msg', room=room), 0)
        m.at(t0, t1, m.text(cx, cy + 18, words, 'f-sub', room=room), 0)
        for pts, a, b in runs:
            m.at(a, b + 0.4, motion.hotEdge(pts))
            m.travel(pts, a, b)

    ly = f.legend(bot + PAD + 36, [('blk', 'a part of the module'),
                                    ('tag', 'outside the module'), ('band', 'the thread it runs on'),
                                    ('out', 'a datagram or a message'), ('back', 'an answer'),
                                    ('now', 'what tells the client where the gateway is')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('discovery-overview', build, paths=PATHS, symbols=SYMBOLS))
