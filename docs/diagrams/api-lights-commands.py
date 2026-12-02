#!/usr/bin/env python3
"""A light state's body: its keys, in any order, sent as commands in deCONZ v2's.

    python3 diagrams/api-lights-commands.py          # images/api-lights-commands.png
Brief: api-lights-commands.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/api_write/api_write_light.c']
SYMBOLS = ['ApiWriteLight_State', 'apiWriteLightCommands', 'apiWriteLightColor', 'apiWriteLightSwitch',
           'API_WRITE_COMMANDS_MAX']

# the commands in the order they go to the light: (name, when)
SLOTS = [('on', 'when true'), ('bri', 'or bri_inc'), ('effect', 'none'), ('colour', 'xy, ct, ct_inc or hs'),
         ('effect', 'colorloop'), ('alert', 'select, lselect, …'), ('off', 'a loop stopped first')]

# the example body's keys, as a client wrote them: (key, value, slot or None)
BODY = [('alert', '"select"', 5), ('ct', '300', None), ('on', 'true', 0), ('xy', '[0.6, 0.35]', 3),
        ('bri', '200', 1)]

# each answer, in the order of the commands
ANSWER = [(0, '/state/on', 'true'), (1, '/state/bri', '200'), (3, '/state/xy', '[0.6, 0.35]'),
          (5, '/state/alert', '"select"')]

SW, SG = 140, 7                 # a slot's width, the gap between slots
SH = 50


def sx(i):
    return MX + i * (SW + SG)


def build():
    f = figure.Fig(W, 560, 'A LIGHT\'S STATE, AS COMMANDS',
                   'the body\'s keys in any order; the commands always in this one, each key answered in it')
    yb = f.top + 26
    f.group(MX, yb - 8, W - 2 * MX, 'PUT /lights/<id>/state', 'a colour light\'s body, keys as the client wrote them')
    body = '{' + ', '.join('"%s": %s' % (k, v) for k, v, _ in BODY) + '}'
    f.text(MX, yb + 18, body, 'f-msg')
    per = figure.textW('x', 'f-msg')
    at, src = 1, {}
    for key, value, slot in BODY:
        n = len('"%s": %s' % (key, value))
        src[key] = (MX + (at + n / 2.0) * per, yb + 24)
        at += n + 2

    yk = yb + 76                    # the keys, each over its command
    ys = yk + 62
    f.group(MX, yk - 22, W - 2 * MX, 'THE COMMANDS', 'one PUT, its commands sent in this order; each key over its command')
    chips = {}
    for key, value, slot in BODY:
        text = '"%s": %s' % (key, value)
        if slot is None:
            x, y, kind = sx(3), yk, 'f-gap'
        else:
            x, y, kind = sx(slot), yk + 30, 'f-tag'
        f.rect(x, y, SW, 24, kind, rx=1)
        f.text(x + S2, y + 16.5, text, 'f-msg')
        f.fits(text, 'f-msg', SW - 2 * S2, 'the key %r' % key)
        chips[key] = (x, y, text, slot)
    f.text(sx(3) + SW + S2, yk + 16, 'not sent: xy wins', 'f-sub')
    for i, (name, when) in enumerate(SLOTS):
        f.block(sx(i), ys, SW, SH, name, when, 'blk')
        if i:
            f.line([(sx(i) - SG + 1, ys + SH / 2.0), (sx(i) - 1, ys + SH / 2.0)], 'f-rule')

    ya = ys + SH + 46
    f.group(MX, ya - 16, W - 2 * MX, 'THE ANSWER', 'a success per command, in the same order')
    for slot, path, value in ANSWER:
        f.text(sx(slot), ya + 8, path, 'f-msg')
        f.text(sx(slot), ya + 24, value, 'f-sub')
        f.fits(path, 'f-msg', SW, 'the answer %r' % path)

    # motion: each key drops to its command, in the body's order; then the commands in theirs
    m = motion.Motion(f, 'api-lights-commands', period=12)
    t = 0.5
    for key, value, slot in BODY:
        x, y, text, _ = chips[key]
        m.travel([src[key], (src[key][0], yk - 44), (x + SW / 2.0, yk - 44), (x + SW / 2.0, y + 12)], t, t + 0.6)
        t += 0.7
    t = 4.6
    for slot, path, value in ANSWER:
        name, when = SLOTS[slot]
        key = [k for k, _, s in BODY if s == slot][0]
        x, y, text, _ = chips[key]
        m.at(t, t + 1.7, motion.rect(x, y, SW, 24, 'f-now', rx=1) + motion.text(x + S2, y + 16.5, text, 'f-aid'))
        m.at(t + 0.2, t + 1.7, motion.rect(sx(slot), ys, SW, SH, 'f-now') +
             motion.text(sx(slot) + 12, ys + SH / 2.0 - 3, name, 'f-aid') +
             motion.text(sx(slot) + 12, ys + SH / 2.0 + 13, when, 'f-asub'))
        m.at(t + 0.5, t + 1.7, motion.rect(sx(slot) - 4, ya - 6, SW, 38, 'f-now', rx=2) +
             motion.text(sx(slot), ya + 8, path, 'f-aid') + motion.text(sx(slot), ya + 24, value, 'f-asub'))
        t += 1.75

    ly = f.legend(ya + 64, [('tag', 'a key, over its command'), ('gap', 'a key not sent'), ('blk', 'a command')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-lights-commands', build, paths=PATHS, symbols=SYMBOLS))
