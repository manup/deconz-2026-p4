#!/usr/bin/env python3
"""The joining window: opened by PUT /config for its seconds, counted down by GET /config.

    python3 diagrams/api-config-permitjoin.py          # images/api-config-permitjoin.png
Brief: api-config-permitjoin.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/api_write/api_write_config.c', 'src/core/core_actor.c', 'src/core/core.c', 'src/rest/rest_config_api.c']
SYMBOLS = ['coreActorPermitJoin', 'CoreActor_JoiningSecondsLeft', 'API_WRITE_PERMIT_MAX', 'permitjoin']

T_END = 16                     # seconds drawn
X0 = MX + 150                  # the axis' 0 s
X1 = W - MX - 8
PX = (X1 - X0) / float(T_END)  # one second

# (at s, the seconds sent, what it does)
PUTS = [(1, 4, 'opens for 4 s'), (7, 4, 'opens for 4 s'), (9, 5, 'replaces the 2 s left'), (12, 0, 'closes now')]


def windows():
    """The open windows as (from, to), each PUT replacing what was left."""
    out, open_at, until = [], None, None
    for at, secs, _ in PUTS:
        if open_at is not None and until > at:
            until = at                       # replaced, or closed
            out.append((open_at, until))
            open_at = None
        elif open_at is not None:
            out.append((open_at, until))
            open_at = None
        if secs:
            open_at, until = at, at + secs
    if open_at is not None:
        out.append((open_at, min(until, T_END)))
    return out


def left(t):
    """GET /config's permitjoin at second t, as CoreActor_JoiningSecondsLeft rounds it: up."""
    value = 0
    for at, secs, _ in PUTS:
        if at <= t:
            value = max(0, secs - (t - at))
    return value


def x(t):
    return X0 + t * PX


def build():
    f = figure.Fig(W, 400, 'THE JOINING WINDOW',
                   'PUT /config opens it for its seconds from now; GET /config tells the seconds left')
    y_put = f.top + 24
    y_win = y_put + 50
    y_axis = y_win + 46
    y_get = y_axis + 44

    f.text(MX, y_put + 4, 'PUT permitjoin', 'f-lab')
    f.text(MX, y_win + 15, 'joining', 'f-lab')
    f.text(MX, y_get + 4, 'GET permitjoin', 'f-lab')

    # the windows, open, on a track
    f.rect(X0, y_win, X1 - X0, 22, 'f-band', rx=2)
    for a, b in windows():
        f.rect(x(a), y_win, (b - a) * PX, 22, 'f-blk', rx=2)
        f.text(x(a) + S2, y_win + 15, 'open', 'f-sub')

    # each PUT: its value above the track, what it does beside it
    chips = []
    for at, secs, what in PUTS:
        cx = x(at)
        f.line([(cx, y_put + 12), (cx, y_win - 2)], 'f-out', 'ink')
        w = figure.textW(str(secs), 'f-id') + 2 * S2
        f.rect(cx - w / 2.0, y_put - 12, w, 24, 'f-tag', rx=1)
        f.text(cx, y_put + 4.5, str(secs), 'f-id', 'middle')
        f.text(cx + w / 2.0 + 6, y_put + 4, what, 'f-sub')
        chips.append((cx, w, secs))
        nxt = [p[0] for p in PUTS if p[0] > at]
        room = (x(nxt[0]) - 20 if nxt else X1) - (cx + w / 2.0 + 6)
        f.fits(what, 'f-sub', room, 'the PUT at %d s' % at)

    # the axis
    f.line([(X0, y_axis), (X1, y_axis)], 'f-rule')
    for t in range(T_END + 1):
        f.line([(x(t), y_axis), (x(t), y_axis + (6 if t % 2 == 0 else 3))], 'f-tick')
        if t % 2 == 0:
            f.text(x(t), y_axis + 18, '%d s' % t, 'f-axl', 'middle')

    # what GET /config answers in each second
    for t in range(T_END):
        f.text(x(t) + PX / 2.0, y_get + 4, str(left(t)), 'f-num', 'middle')
    f.line([(X0, y_get + 12), (X1, y_get + 12)], 'f-rule')

    # motion: a playhead in real time, the PUT and the second it is in lit
    m = motion.Motion(f, 'api-config-permitjoin', period=T_END + 1)
    top, bot = y_put - 16, y_get + 12
    head = '<rect class="f-now" x="-1.5" y="0" width="3" height="%g" rx="1"/>' % (bot - top)
    m.travel([(x(0), top), (x(T_END), top)], 0, T_END, head)
    for t in range(T_END):
        cell = motion.rect(x(t) + PX / 2.0 - 12, y_get - 10, 24, 19, 'f-now', rx=2) + \
            motion.text(x(t) + PX / 2.0, y_get + 4, str(left(t)), 'f-aid', 'middle')
        m.at(t, t + 1, cell, 0)
    for cx, w, secs in chips:
        at = (cx - X0) / PX
        lit = motion.rect(cx - w / 2.0, y_put - 12, w, 24, 'f-now', rx=1) + \
            motion.text(cx, y_put + 4.5, str(secs), 'f-aid', 'middle')
        m.at(at, at + 1.2, lit)

    ly = f.legend(y_get + 48, [('tag', 'the seconds a PUT sends'), ('blk', 'joining open'),
                               ('band', 'closed')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-config-permitjoin', build, paths=PATHS, symbols=SYMBOLS))
