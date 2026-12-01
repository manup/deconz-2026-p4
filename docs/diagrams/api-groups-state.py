#!/usr/bin/env python3
"""A group's any_on and all_on, of its reachable lights, in four cases side by side.

    python3 diagrams/api-groups-state.py          # images/api-groups-state.png
Brief: api-groups-state.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S3, S4  # noqa: E402

W = 1072
GAP = 16
PW = (W - 2 * MX - 3 * GAP) / 4.0      # a panel's width

PATHS = ['src/group/group.c', 'src/group/group.h', 'src/rest/rest_groups.c']
SYMBOLS = ['Group_State', 'any_on', 'all_on', 'state/reachable']

# a case: its name, its three lights ('on', 'off', 'gone')
CASES = [
    ('one on', ['on', 'off', 'off']),
    ('all on', ['on', 'on', 'on']),
    ('one not reachable', ['on', 'on', 'gone']),
    ('none reachable', ['gone', 'gone', 'gone']),
]
WORDS = {'on': 'on', 'off': 'off', 'gone': 'not reachable'}


def state(lights):
    seen = [l for l in lights if l != 'gone']
    any_on = any(l == 'on' for l in seen)
    all_on = bool(seen) and all(l == 'on' for l in seen)
    return any_on, all_on


def build():
    f = figure.Fig(W, 360, 'A GROUP\'S STATE',
                   'any_on and all_on count only the lights that are reachable')
    y = f.top + 20
    for i, (name, lights) in enumerate(CASES):
        x = MX + i * (PW + GAP)
        f.band(x, y, PW, 170, name.upper())
        for k, light in enumerate(lights):
            cx = x + PW / 2.0 + (k - 1) * 72
            cy = y + 66
            if light == 'on':
                f.raw('<circle class="k-ink" cx="%g" cy="%g" r="15"/>' % (cx, cy))
            elif light == 'off':
                f.raw('<circle class="f-tag" cx="%g" cy="%g" r="15"/>' % (cx, cy))
            else:
                f.raw('<circle class="f-gap" cx="%g" cy="%g" r="15"/>' % (cx, cy))
            word = WORDS[light] if light != 'gone' else 'gone'
            f.text(cx, cy + 32, word, 'f-sub', 'middle')
        any_on, all_on = state(lights)
        f.text(x + S3, y + 126, '"any_on": %s' % ('true' if any_on else 'false'), 'f-msg')
        f.text(x + S3, y + 148, '"all_on": %s' % ('true' if all_on else 'false'), 'f-msg')
        f.fits('"all_on": false', 'f-msg', PW - 2 * S3, 'the panel %r' % name)

    # the key: the lights' circles as drawn, then the group's band
    ly = y + 170 + 30
    lx = MX
    for cls, words in (('k-ink', 'a light on'), ('f-tag', 'off'), ('f-gap', 'gone: not reachable, not counted')):
        f.raw('<circle class="%s" cx="%g" cy="%g" r="6"/>' % (cls, lx + 9, ly - 3))
        f.text(lx + 18 + 8, ly, words, 'f-sub')
        lx += 18 + 8 + figure.textW(words, 'f-sub') + 24
    f.legend(ly, [('band', 'one group of three lights')], x=lx)
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-groups-state', build, paths=PATHS, symbols=SYMBOLS))
