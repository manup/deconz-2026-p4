#!/usr/bin/env python3
"""Who gets an API key: the gateway's own host always, any other only while unlock holds.

    python3 diagrams/api-config-unlock.py          # images/api-config-unlock.png
Brief: api-config-unlock.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/rest/rest_actor.c', 'src/core/core_gateway.c', 'src/http/http_view.c',
         'src/api_write/api_write_config.c']
SYMBOLS = ['restCreateUser', 'restIsLocalHost', 'HttpView_IsLocal', 'CoreActor_IsUnlocked', 'CoreGateway_Unlock',
           'REST_ERR_LINK_BUTTON', 'API_WRITE_UNLOCK_MAX', 'linkbutton']

BW, BH = 280, 50
QX = 220                       # the questions' column
KX = W - MX - 250              # the key's column


def build():
    f = figure.Fig(W, 520, 'WHO GETS AN API KEY',
                   'POST /api makes one for the gateway\'s own host; for any other only while unlocked')
    ya = f.top + 12
    yb = ya + BH + 56
    yc = yb + BH + 56

    # the request and the two questions
    f.block(MX, ya, 140, BH, 'POST /api', 'a devicetype', 'tag')
    f.block(QX + 40, ya, BW, BH, 'this host?', 'loopback, Host localhost or 127.0.0.1', 'blk')
    f.block(QX + 40, yb, BW, BH, 'unlocked?', 'linkbutton true', 'blk')
    f.block(KX, ya, 250, BH, 'a key', '200, its username', 'blk')
    f.block(QX + 40, yc, BW, BH, '403, error 101', 'link button not pressed', 'gap')

    e = {}
    e['in'] = [(MX + 142, ya + BH / 2.0), (QX + 38, ya + BH / 2.0)]
    e['yes1'] = [(QX + 40 + BW + 2, ya + BH / 2.0), (KX - 2, ya + BH / 2.0)]
    e['no1'] = [(QX + 40 + BW / 2.0, ya + BH + 2), (QX + 40 + BW / 2.0, yb - 2)]
    e['yes2'] = [(QX + 40 + BW + 2, yb + BH / 2.0), (KX + 125, yb + BH / 2.0), (KX + 125, ya + BH + 2)]
    e['no2'] = [(QX + 40 + BW / 2.0, yb + BH + 2), (QX + 40 + BW / 2.0, yc - 2)]
    for pts in e.values():
        f.line(pts, 'f-out', 'ink')
    f.text(QX + 40 + BW + 14, ya + BH / 2.0 - 7, 'yes', 'f-sub')
    f.text(QX + 40 + BW / 2.0 + S2, ya + BH + 32, 'no', 'f-sub')
    f.text(QX + 40 + BW + 14, yb + BH / 2.0 - 7, 'yes', 'f-sub')
    f.text(QX + 40 + BW / 2.0 + S2, yb + BH + 32, 'no', 'f-sub')

    # the unlock: a window of PUT /config's seconds, linkbutton true while it holds
    tx0, tx1 = KX - 150, W - MX
    ty = yc + 4
    f.text(tx0, ty - 8, 'PUT /config {"unlock": 60}', 'f-msg')
    f.rect(tx0, ty + 4, tx1 - tx0, 22, 'f-band', rx=2)
    wx1 = tx0 + (tx1 - tx0) * 0.62
    f.rect(tx0, ty + 4, wx1 - tx0, 22, 'f-blk', rx=2)
    f.text(tx0 + S2, ty + 19, 'linkbutton true, 60 s', 'f-sub')
    f.text(wx1 + S2, ty + 19, 'false', 'f-sub')
    f.text(tx0, ty + 44, 'not to scale; 600 s at most, 0 locks at once', 'f-sub')
    f.line([(tx0 - 6, ty + 15), (QX + 40 + BW + 24, ty + 15), (QX + 40 + BW + 24, yb + BH - 4),
            (QX + 40 + BW + 2, yb + BH - 4)], 'f-back', 'line')

    # motion: three requests in turn, each a token along its path
    m = motion.Motion(f, 'api-config-unlock', period=13)
    cy = yc + BH + 44
    m.still(motion.text(MX, cy, 'a client on the gateway itself gets a key at any time; one on another host only '
                        'within the seconds of the unlock', 'f-sub'))

    def say(t0, t1, words):
        m.at(t0, t1, m.text(MX, cy, words, 'f-sub'), 0)

    def run(t0, names, dt=0.7):
        t = t0
        for n in names:
            m.at(t, t + dt, motion.hotEdge(e[n]))
            m.travel(e[n], t, t + dt * 0.8)
            t += dt
        return t

    def lit(x, y, w, name, sub, t0, t1):
        m.at(t0, t1, motion.rect(x, y, w, BH, 'f-now') + motion.text(x + 12, y + BH / 2.0 - 3, name, 'f-aid') +
             motion.text(x + 12, y + BH / 2.0 + 13, sub, 'f-asub'))

    def now(frac, t0, t1):
        nx = tx0 + (tx1 - tx0) * frac
        m.at(t0, t1, motion.rect(nx - 1.5, ty, 3, 30, 'f-now', rx=1))

    say(0.3, 4.0, 'curl on the gateway itself, to localhost:8080: a key, unlocked or not')
    t = run(0.5, ['in', 'yes1'])
    lit(KX, ya, 250, 'a key', '200, its username', t, 4.0)

    say(4.2, 8.4, 'a phone on the network, 40 s after the unlock: a key')
    now(0.42, 4.2, 8.4)
    t = run(4.4, ['in', 'no1', 'yes2'])
    lit(QX + 40, yb, BW, 'unlocked?', 'linkbutton true', 5.8, 8.4)
    lit(KX, ya, 250, 'a key', '200, its username', t, 8.4)

    say(8.6, 12.8, 'the same phone once the 60 s passed: refused')
    now(0.85, 8.6, 12.8)
    t = run(8.8, ['in', 'no1', 'no2'])
    lit(QX + 40, yc, BW, '403, error 101', 'link button not pressed', t, 12.8)

    ly = f.legend(cy + 34, [('tag', 'the request'), ('blk', 'what decides'), ('gap', 'refused'),
                            ('back', 'what unlocked reads')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-config-unlock', build, paths=PATHS, symbols=SYMBOLS))
