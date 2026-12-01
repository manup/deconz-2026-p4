#!/usr/bin/env python3
"""One dispatch for every deCONZ v2 resource: the path's kind found, a GET answered from the object
found in the core, a write carried out by api_write, which a rule's action goes through too.

    python3 diagrams/rest-call.py          # images/rest-call.png
Brief: rest-call.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
XC, CW = MX, 190           # the callers
XR, RW = 274, 170          # ApiRoute_Of
XF, FW = 504, 200          # ApiState_Find, ApiWrite_Call
XJ, JW = 764, 284          # what answers
BH = 54

PATHS = ['src/rest/rest_api.c', 'src/api_path/api_path.c', 'src/api_state/api_state.c', 'src/api_write/api_write.c',
         'src/core/core_actor.c']
SYMBOLS = ['RestApi_Call', 'ApiRoute_Of', 'ApiState_Find', 'ApiWrite_Call', 'ApiWrite_Action',
           'RestApi_WriteAnswers', 'ApiWriteSink']


def build():
    f = figure.Fig(W, 600, 'A CALL OF A deCONZ v2 RESOURCE',
                   'one dispatch for them all; a write is api_write\'s, for a client and a rule alike')
    y1 = f.top + 20
    y2 = y1 + BH + 46
    y3 = y2 + BH + 46

    f.block(XC, y1, CW, BH, 'a REST call', '/lights, /groups, /rules …', 'tag')
    f.block(XC, y3, CW, BH, "a rule's action", "a schedule's: routed alike", 'tag')
    f.block(XR, y1, RW, y3 + BH - y1, 'ApiRoute_Of', "the path's kind, its id")
    f.block(XF, y1, FW, BH, 'ApiState_Find', 'the object in the core')
    f.block(XF, y2, FW, BH, 'ApiWrite_Call', "as deCONZ v2 makes it")
    f.block(XJ, y1, JW, BH, 'its JSON, 200', 'the resource writes the object')
    f.block(XJ, y2, JW, BH, 'the sink', "the core's calls: commands, a group, a rule", 'tag')
    f.block(XJ, y3, JW, BH, 'RestApi_WriteAnswers', '[{"success": {"/lights/3/state/on": true}}]')

    def mid(y):
        return y + BH / 2.0

    e = {}
    e['call'] = [(XC + CW + 2, mid(y1)), (XR - 2, mid(y1))]
    e['act'] = [(XC + CW + 2, mid(y3)), (XR - 2, mid(y3))]
    e['get'] = [(XR + RW + 2, mid(y1)), (XF - 2, mid(y1))]
    e['put'] = [(XR + RW + 2, mid(y2)), (XF - 2, mid(y2))]
    e['found'] = [(XF + FW + 2, mid(y1)), (XJ - 2, mid(y1))]
    e['sink'] = [(XF + FW + 2, mid(y2)), (XJ - 2, mid(y2))]
    xa = XF + FW / 2.0
    e['answers'] = [(xa, y2 + BH + 2), (xa, mid(y3)), (XJ - 2, mid(y3))]
    for k in ('call', 'act', 'get', 'put', 'found', 'sink', 'answers'):
        f.arrow(e[k])
    f.text(XR + RW + S2, mid(y1) - 6, 'a GET', 'f-sub')
    f.text(XR + RW + S2, mid(y2) - 6, 'a write', 'f-sub')
    f.text(XF + FW + S2, mid(y1) - 6, 'found', 'f-sub')
    f.text(XF + FW + S2, mid(y2) - 6, 'effects', 'f-sub')
    f.text(xa + S2, mid(y3) - 6, 'its answers', 'f-sub')
    f.text(XJ, y3 + BH + 16, 'an action takes only whether it is 200', 'f-sub')
    f.text(XF, y1 + BH + 16, 'not there: resource not available', 'f-sub')

    cy = y3 + BH + 44
    f.group(MX, cy, W - 2 * MX, 'call', 'played on the site: a PUT, a GET, a rule\'s action')
    m = motion.Motion(f, 'rest-call', period=14)
    m.still(motion.rect(XF, y2, FW, BH, 'f-amb') + motion.text(XF + 12, mid(y2) - 3, 'ApiWrite_Call', 'f-aid') +
            motion.text(XF + 12, mid(y2) + 13, 'as deCONZ v2 makes it', 'f-asub'))
    m.still(motion.text(MX, cy + 30, 'a rule sets a light through the same write as a client', 'f-msg'))
    m.still(motion.text(MX, cy + 48, 'so it is checked, carried out and answered alike; its answer tells the rule '
                        'to go on', 'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, cy + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, cy + 48, words, 'f-sub'), 0)

    def go(k, t0, t1):
        m.at(t0, t1 + 0.4, motion.hotEdge(e[k]))
        m.travel(e[k], t0, t1)

    say(0.2, 4.4, 'PUT /api/<apikey>/lights/3/state  {"on": true}', 'API_ROUTE_LIGHT_STATE, id 3: carried out, '
        'a light\'s command asked of the core, answered')
    go('call', 0.4, 0.9)
    go('put', 1.2, 1.7)
    go('sink', 2.0, 2.5)
    go('answers', 2.8, 3.6)
    say(4.6, 8.0, 'GET /api/<apikey>/lights/3', 'API_ROUTE_LIGHT: light 3 found, its JSON written by the lights\' '
        'module')
    go('call', 4.8, 5.3)
    go('get', 5.6, 6.1)
    go('found', 6.4, 6.9)
    say(8.2, 13.6, 'a rule fires: PUT /groups/5/action  {"on": false}', 'routed as a REST call, the same write; '
        '200, so the rule goes on')
    go('act', 8.4, 8.9)
    go('put', 9.3, 9.8)
    go('sink', 10.2, 10.7)

    ly = f.legend(cy + 84, [('tag', 'a caller, the core'), ('blk', 'a step'), ('amb', 'the one write path')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-call', build, paths=PATHS, symbols=SYMBOLS))
