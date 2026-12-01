#!/usr/bin/env python3
"""A request's way from its URL to its answer: the questions the rest actor asks, in order.

    python3 diagrams/rest-api-route.py          # images/rest-api-route.png
Brief: rest-api-route.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_route.c', 'src/rest/rest_api.c']
SYMBOLS = ['restHandle', 'RestRoute_Parse', 'restIsBasicConfig', 'restCreateUser', 'RestApi_NotAvailable',
           'REST_CALL_NO_PATH', 'REST_CALL_NO_METHOD', 'RestConfigApi_FullState', 'RestConfigApi_Basic']

QX, QW, QH = MX + 40, 270, 46     # the questions' column
OX = 560                          # the outcomes' column
OW = W - MX - OX
STEP = 78

# (question, its no: outcome name, outcome line, kind)
ROWS = [
    ('a path under /api?', '404, error 3', 'resource not available, when no file of the web app either', 'gap'),
    ('an API key in it?', 'POST /api: a key', 'from this host or while unlocked; other methods: 404, error 4', 'blk'),
    ('the key known?', 'GET /api/<any>/config', 'the short configuration; else 403, error 1', 'blk'),
    ('a resource named?', 'GET /api/<apikey>', 'everything at once; any other method: 404, error 4', 'blk'),
    ('one p4 serves?', '404', 'error 3 for a GET, error 4 for any other', 'gap'),
]


def build():
    f = figure.Fig(W, 760, 'FROM A URL TO AN ANSWER',
                   'each request meets these questions in order; the first no answers it')
    y0 = f.top + 14
    f.block(QX, y0, QW, 44, 'a request', 'method and path', 'tag')
    ys = [y0 + 74 + i * STEP for i in range(len(ROWS))]
    cx = QX + QW / 2.0
    down, right = [], []
    f.line([(cx, y0 + 46), (cx, ys[0] - 2)], 'f-out', 'ink')
    down.append([(cx, y0 + 46), (cx, ys[0] - 2)])
    for i, (q, name, line, kind) in enumerate(ROWS):
        y = ys[i]
        f.block(QX, y, QW, QH, q, None, 'blk')
        r = [(QX + QW + 2, y + QH / 2.0), (OX - 2, y + QH / 2.0)]
        f.line(r, 'f-out', 'ink')
        f.text(QX + QW + 12, y + QH / 2.0 - 7, 'no', 'f-sub')
        f.block(OX, y, OW, QH, name, line, kind)
        right.append(r)
        nxt = ys[i + 1] if i + 1 < len(ys) else ys[-1] + STEP
        d = [(cx, y + QH + 2), (cx, nxt - 2)]
        f.line(d, 'f-out', 'ink')
        f.text(cx + S2, y + QH + 20, 'yes', 'f-sub')
        down.append(d)
    yc = ys[-1] + STEP
    f.block(QX, yc, QW, QH, 'its call', 'the resource answers', 'amb')
    back = [(QX + QW + 2, yc + QH / 2.0), (OX + OW / 2.0, yc + QH / 2.0), (OX + OW / 2.0, ys[-1] + QH + 2)]
    f.line(back, 'f-out', 'ink')
    f.text(QX + QW + 12, yc + QH / 2.0 - 7, 'no such path, or not this method', 'f-sub')

    # motion: four requests in turn, a token down the questions and out at the first no
    m = motion.Motion(f, 'rest-api-route', period=18)
    cap = yc + QH + 34
    m.still(motion.text(MX, cap, 'a request with an API key the gateway does not know reaches no resource: '
                        'only GET .../config answers it', 'f-sub'))

    def say(t0, t1, words):
        m.at(t0, t1, m.text(MX, cap, words, 'f-sub'), 0)

    def run(t, legs, dt=0.45):
        for pts in legs:
            m.at(t, t + dt, motion.hotEdge(pts))
            m.travel(pts, t, t + dt * 0.9)
            t += dt
        return t

    def lit(x, y, w, name, line, t0, t1):
        m.at(t0, t1, motion.rect(x, y, w, QH, 'f-now') + motion.text(x + 12, y + QH / 2.0 - 3, name, 'f-aid') +
             motion.text(x + 12, y + QH / 2.0 + 13, line, 'f-asub'))

    say(0.2, 4.4, 'GET /api/<apikey>/lights/5: a known key, a resource p4 serves; its call answers 200')
    t = run(0.4, down[:6])
    lit(QX, yc, QW, 'its call', 'the resource answers', t, 4.4)

    say(4.6, 8.8, 'GET /api/config: config sits where a key goes, no key is named so: the short configuration')
    t = run(4.8, down[:3] + [right[2]])
    lit(OX, ys[2], OW, ROWS[2][1], ROWS[2][2], t, 8.8)

    say(9.0, 13.2, 'GET /api/0a1b2c3d4e/lights, a key the gateway does not know: 403, error 1')
    t = run(9.2, down[:3] + [right[2]])
    lit(OX, ys[2], OW, ROWS[2][1], ROWS[2][2], t, 13.2)

    say(13.4, 17.8, 'PUT /api/<apikey>/scenes, a resource p4 does not serve: 404, error 4')
    t = run(13.6, down[:5] + [right[4]])
    lit(OX, ys[4], OW, ROWS[4][1], ROWS[4][2], t, 17.8)

    ly = f.legend(cap + 34, [('blk', 'a question, or an answer'), ('gap', 'an error'),
                             ('amb', 'where a served call is answered')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-api-route', build, paths=PATHS, symbols=SYMBOLS))
