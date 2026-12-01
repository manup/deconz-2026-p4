#!/usr/bin/env python3
"""A REST request routed by the REST actor: /api makes a key, an API key not known is refused, the
API key alone gives the full state, and every other path goes to its resource's call.

    python3 diagrams/rest-route.py          # images/rest-route.png
Brief: rest-route.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
XQ, QW = MX, 300           # the questions
XA, AW = 424, 420          # what each answers
RH, RG = 42, 22

PATHS = ['src/rest/rest_actor.c', 'src/rest/rest_route.h', 'src/rest/rest_keys.h']
SYMBOLS = ['s_resources', 'RestRoute_Parse', 'REST_ROUTE_NONE', 'REST_ROUTE_CREATE_USER', 'REST_ROUTE_RESOURCE', 'RestKeys_Has',
           'REST_ERR_UNAUTHORIZED', 'REST_ERR_LINK_BUTTON', 'REST_ERR_RESOURCE_NOT_AVAILABLE']

WORDS = ['none', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine', 'ten', 'eleven',
         'twelve', 'thirteen', 'fourteen', 'fifteen', 'sixteen']


def resources():
    """How many resources the REST actor's table routes, counted in its source."""
    with open(os.path.join(figure.ROOT, 'src/rest/rest_actor.c')) as f:
        m = re.search(r'static const RestRouteRow s_resources\[\] = \{(.*?)\n\};', f.read(), re.S)
    if not m:
        raise SystemExit('rest-route: s_resources is no longer a table in rest_actor.c')
    n = len(re.findall(r'^\s*\{ "[a-z]+",', m.group(1), re.M))
    return WORDS[n] if n < len(WORDS) else str(n)


# (question, the exit's word, the answer, its line, kind)
ROWS = [('a path under /api?', 'no', '404', 'resource not available', 'blk'),
        ('/api itself?', 'yes', 'POST: an API key made', 'from this host as localhost, or while unlocked; else 403',
         'blk'),
        ('its API key known?', 'no', '403, unauthorized user', 'but a GET of …/config: the basic config', 'blk'),
        ('the API key alone, a GET?', 'yes', 'the full state', 'every resource in one answer', 'blk'),
        ('a resource of its table?', 'yes', 'its call', 'lights, sensors, groups, devices … ' + resources(), 'amb')]


def build():
    f = figure.Fig(W, 640, 'A REQUEST ROUTED',
                   'asked in turn on the core thread: the first question that takes the request answers it')
    y0 = f.top + 8
    ys = [y0 + i * (RH + RG) for i in range(len(ROWS))]
    right, down = [], []
    for i, (q, word, a, sub, kind) in enumerate(ROWS):
        y = ys[i]
        f.block(XQ, y, QW, RH, q, None, 'tag')
        f.block(XA, y, AW, RH, a, sub, 'blk' if kind == 'amb' else kind)
        pts = [(XQ + QW + 2, y + RH / 2.0), (XA - 2, y + RH / 2.0)]
        f.arrow(pts)
        f.text(XQ + QW + S2, y + RH / 2.0 - 6, word, 'f-sub')
        right.append(pts)
        x = XQ + 40
        nxt = ys[i + 1] if i + 1 < len(ROWS) else y + RH + RG
        pts = [(x, y + RH + 2), (x, nxt - 2)]
        f.arrow(pts)
        f.text(x + S2, y + RH + RG / 2.0 + 4, 'yes' if word == 'no' else 'no', 'f-sub')
        down.append(pts)
    yl = ys[-1] + RH + RG
    f.block(XQ, yl, QW, RH, '404', 'resource not available, or method', 'blk')

    cy = yl + RH + 44
    f.group(MX, cy, W - 2 * MX, 'request')
    m = motion.Motion(f, 'rest-route', period=15)
    lit = (motion.rect(XA, ys[4], AW, RH, 'f-amb', rx=2) + motion.text(XA + 12, ys[4] + RH / 2.0 - 3, 'its call',
                                                                        'f-aid') +
           motion.text(XA + 12, ys[4] + RH / 2.0 + 13, ROWS[4][3], 'f-asub'))
    m.still(lit)
    m.still(motion.text(MX, cy + 30, 'nearly every request ends at its resource\'s call', 'f-msg'))
    m.still(motion.text(MX, cy + 48, 'a resource is a line of the table and its call function', 'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, cy + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, cy + 48, words, 'f-sub'), 0)

    def ask(i, t0, t1):
        m.at(t0, t1, motion.rect(XQ - 2, ys[i] - 2, QW + 4, RH + 4, 'f-now', rx=3) +
             motion.text(XQ + 12, ys[i] + RH / 2.0 + 4.5, ROWS[i][0], 'f-aid'))

    def answer(i, t0, t1):
        q, word, a, sub, kind = ROWS[i]
        m.at(t0, t1, motion.rect(XA - 2, ys[i] - 2, AW + 4, RH + 4, 'f-now', rx=3) +
             motion.text(XA + 12, ys[i] + RH / 2.0 - 3, a, 'f-aid') +
             motion.text(XA + 12, ys[i] + RH / 2.0 + 13, sub, 'f-asub'))

    def run(t, last, head, words, step=0.55):
        say(t, t + (last + 2) * step + 1.4, head, words)
        for i in range(last + 1):
            ask(i, t, t + step)
            if i < last:
                m.travel(down[i], t + step - 0.25, t + step)
            t += step
        m.travel(right[last], t - 0.3, t)
        answer(last, t, t + 1.6)
        return t + 1.9

    t = run(0.3, 1, 'POST /api', 'from this host, Host: localhost, {"devicetype": "my app"}: a new API key')
    t = run(t + 0.4, 2, 'GET /api/0A1B2C3D4E/lights', 'an API key the auth table does not hold')
    t = run(t + 0.4, 4, 'GET /api/<apikey>/lights/3', 'routed to the lights\' call, which reads light 3')

    keys = [('tag', 'a question'), ('blk', 'its answer')]
    ly = f.legend(cy + 84, keys)
    # amber is where most requests go in the still, the request's way in motion: one meaning at a time
    lx = MX + sum(18 + S2 + figure.textW(w, 'f-sub') + figure.S5 for _, w in keys)

    def key(cls, words):
        return motion.rect(lx, ly - 9, 18, 12, cls, rx=1) + m.text(lx + 18 + S2, ly, words, 'f-sub')

    m.still(key('f-amb', 'where most requests go'))
    m.at(0, m.period, key('f-now', 'the question asked, the answer it ends at'))
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('rest-route', build, paths=PATHS, symbols=SYMBOLS))
