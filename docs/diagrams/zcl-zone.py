#!/usr/bin/env python3
"""An IAS zone enrolled by zcl_server: its states, played through a new motion sensor.

    python3 diagrams/zcl-zone.py          # images/zcl-zone.png
Brief: zcl-zone.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/zcl_server/zcl_server.c', 'src/zcl_server/zcl_server.h', 'src/core/core_actor.c', 'src/core/core.c']
SYMBOLS = ['ZCL_SERVER_ZONE_INIT', 'ZCL_SERVER_ZONE_READ', 'ZCL_SERVER_ZONE_WAIT_READ', 'ZCL_SERVER_ZONE_WRITE_CIE',
           'ZCL_SERVER_ZONE_WAIT_WRITE', 'ZCL_SERVER_ZONE_DELAY_ENROLL', 'ZCL_SERVER_ZONE_ENROLL',
           'ZCL_SERVER_ZONE_WAIT_ENROLL', 'ZCL_SERVER_ZONE_ENROLLED', 'ZCL_SERVER_ZONE_WAIT_MS',
           'ZCL_SERVER_ZONE_DELAY_MS', 'ZCL_SERVER_ZONE_AGAIN_MS', 'ZclServer_Enroll']

C = {1: 120, 2: 350, 3: 590, 4: 840}


def build():
    f = figure.Fig(W, 760, 'AN IAS ZONE ENROLLED',
                   'zcl_server makes the coordinator a zone\'s CIE: its address written, then an Enroll Response')
    y0 = f.top + 40
    y1, y2, y3 = y0 + 110, y0 + 220, y0 + 330
    sm = motion.States(f)
    sm.state('init', C[1], y1, 'INIT', 'nothing known', w=150)
    sm.state('read', C[2], y1, 'READ', 'state, type, CIE asked', w=176)
    sm.state('wread', C[3], y1, 'WAIT_READ', 'for the answer', w=170)
    sm.state('cie', C[4], y1, 'WRITE_CIE', 'its address written', w=176)
    sm.state('wwrite', C[3], y0, 'WAIT_WRITE', 'for the response', w=170)
    sm.state('ok', C[3], y2, 'ENROLLED', 'nothing more due', w=170)
    m = motion.Motion(f, 'zcl-zone', period=24)
    m.still(sm.hot('ok'))
    sm.state('delay', C[4], y2, 'DELAY_ENROLL', 'waits 5 s', w=176)
    sm.state('enroll', C[4], y3, 'ENROLL', 'Enroll Response sent', w=176)
    sm.state('wenroll', C[2], y3, 'WAIT_ENROLL', 'waits 2 s', w=176)
    sm.start('init', 'n', 36)

    e = {}
    e['heard'] = sm.edge('init', 'read', 'e', 'w', label='heard', at=((C[1] + 75 + C[2] - 88) / 2.0, y1 - 8),
                         anchor='middle', room=70)
    e['asked'] = sm.edge('read', 'wread', 'e', 'w', label='sent', at=((C[2] + 88 + C[3] - 85) / 2.0, y1 - 8),
                         anchor='middle', room=60)
    e['unset'] = sm.edge('wread', 'cie', 'e', 'w', label='CIE unset', at=((C[3] + 85 + C[4] - 88) / 2.0, y1 - 8),
                         anchor='middle', room=80)
    e['written'] = sm.edge('cie', 'wwrite', 'n', 'e', via=[(C[4], y0)], label='sent', at=(C[4] + S2, y0 + 50),
                           room=60)
    e['wrsp'] = sm.edge('wwrite', 'read', 'w', 'n', via=[(C[2], y0)], label='its response',
                        at=(C[2] + S2, y0 + 50), room=110)
    e['enrolled'] = sm.edge('wread', 'ok', 's', 'n', label='enrolled, CIE set', at=(C[3] - S2, y1 + 60), anchor='end', room=160)
    xm = (C[3] + 85 + C[4] - 88) / 2.0
    e['notyet'] = sm.edge('wread', 'delay', 'e', 'w', off=(14, 0), via=[(xm, y1 + 14), (xm, y2)],
                          label='not enrolled', at=(xm + S2, y1 + 66), room=100)
    e['passed'] = sm.edge('delay', 'enroll', 's', 'n', label='5 s passed', at=(C[4] + S2, y2 + 60), room=100)
    e['sent'] = sm.edge('enroll', 'wenroll', 'w', 'e', label='sent', at=((C[2] + 88 + C[4] - 88) / 2.0, y3 - 8),
                        anchor='middle', room=60)
    e['again'] = sm.edge('wenroll', 'read', 'n', 's', label='2 s passed: read again', at=(C[2] - S2, y2 + 4),
                         anchor='end', room=200)

    yn = y3 + 50
    f.band(MX, yn, W - 2 * MX, 52)
    f.text(MX + S2 + 4, yn + 20, 'no timer of its own: a wait ends when the zone is next heard of', 'f-sub')
    f.text(MX + S2 + 4, yn + 38, 'a read or write unanswered for 8 s goes back to INIT; an Enroll Request is '
           'answered at once, and its Enroll Response no longer due', 'f-sub')

    # played: a new motion sensor joins and is enrolled
    ys = yn + 80
    m.still(motion.text(MX, ys, 'a new sensor: its CIE address written, then, after a read, the Enroll Response',
                        'f-sub'))

    def say(t0, t1, words):
        m.at(t0, t1, m.text(MX, ys, words, 'f-sub'), 0)

    plan = [  # (edge into it, state, from, to, words)
        (None, 'init', 0.0, 1.4, 'a motion sensor joins and is interviewed: its endpoint serves IAS Zone'),
        ('heard', 'read', 1.4, 2.2, 'ZoneState, ZoneType and the CIE address asked'),
        ('asked', 'wread', 2.2, 3.6, 'the answer: CIE address 0, not enrolled'),
        ('unset', 'cie', 3.6, 4.4, 'the coordinator\'s IEEE address written as its CIE address'),
        ('written', 'wwrite', 4.4, 5.8, 'its Write Attributes Response comes'),
        ('wrsp', 'read', 5.8, 6.6, 'asked again'),
        ('asked', 'wread', 6.6, 8.0, 'the CIE address is the coordinator\'s now; still not enrolled'),
        ('notyet', 'delay', 8.0, 13.0, 'five seconds, ended by the next frame heard from the zone'),
        ('passed', 'enroll', 13.0, 13.8, 'Enroll Response: success, zone id 100'),
        ('sent', 'wenroll', 13.8, 15.8, 'two seconds, ended by the next frame heard'),
        ('again', 'read', 15.8, 16.6, 'asked a third time'),
        ('asked', 'wread', 16.6, 18.0, 'ZoneState 1: enrolled'),
        ('enrolled', 'ok', 18.0, 23.9, 'enrolled: its alarms reach the coordinator'),
    ]
    tr = 0.4
    for edge, state, t0, t1, words in plan:
        if edge:
            m.at(t0 - tr, t0, motion.hotEdge(e[edge]))
            m.travel(e[edge], t0 - tr, t0)
        m.at(t0, t1, sm.hot(state))
        say(t0, t1, words)

    ly = f.legend(ys + 36, [('blk', 'a state of the zone\'s enrolment'), ('amb', 'where it ends'),
                            ('out', 'a change'), ('band', 'what every state shares')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zcl-zone', build, paths=PATHS, symbols=SYMBOLS))
