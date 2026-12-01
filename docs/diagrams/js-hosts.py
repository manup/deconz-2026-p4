#!/usr/bin/env python3
"""Which host objects a run has, by what it runs for, and what its result is taken as.

    python3 diagrams/js-hosts.py          # images/js-hosts.png
Brief: js-hosts.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/js/js_run.h', 'src/js/js_native.c', 'src/device/device_parse.c']
SYMBOLS = ['JsHost', 'JsNative_Global', 'DeviceParse_MatchExpr', 'DeviceParse_Indication', 'DeviceParse_WriteValue',
           'DeviceParse_CommandTarget', 'DeviceParse_ScriptedRead']

COLS = ['R', 'Item', 'Attr', 'ZclFrame', 'Param']
# what the run is for, its entry, the globals it has (or a word on one), what its result is taken as
ROWS = [
    ('a matchexpr', 'DeviceParse_MatchExpr', {'R': 'yes'}, 'true or false: the DDF fits'),
    ('an item\'s parse', 'DeviceParse_Indication', {'R': 'yes', 'Item': 'yes', 'Attr': 'of an attribute',
                                                    'ZclFrame': 'yes'}, 'not used: it sets Item.val'),
    ('an item\'s write', 'DeviceParse_WriteValue', {'R': 'yes', 'Item': 'its copy'}, 'the value written'),
    ('a command\'s values', 'DeviceParse_CommandTarget', {'R': 'yes', 'Item': 'yes', 'Param': 'yes'},
     'a target\'s value, a payload'),
    ('a function file\'s parse', 'DeviceParse_Indication', {'R': 'yes', 'Attr': 'it sets it', 'ZclFrame':
                                                            '+ length, value', 'Param': 'yes'},
     'not used: it sets Attr'),
    ('its read or write frame', 'DeviceParse_ScriptedRead', {'R': 'yes', 'Param': 'yes'}, 'the payload, as text'),
]

LW = 220
CW = 104
RW = W - 2 * MX - LW - len(COLS) * CW
RH = 46


def build():
    f = figure.Fig(W, 600, 'WHAT A RUN HAS',
                   'the device layer gives each run the host objects of what it runs for; a name it lacks is a '
                   'ReferenceError')
    hy = f.top + 18
    for i, c in enumerate(COLS):
        f.text(MX + LW + i * CW + CW / 2.0, hy, c, 'f-lab', 'middle')
    f.text(MX + LW + len(COLS) * CW + S2, hy, 'its result', 'f-lab')
    f.line([(MX, hy + 10), (W - MX, hy + 10)], 'f-rule')
    y = hy + 20
    for name, entry, has, result in ROWS:
        f.text(MX, y + RH / 2.0 - 3, name, 'f-id')
        f.text(MX, y + RH / 2.0 + 13, entry, 'f-sub')
        for i, c in enumerate(COLS):
            x = MX + LW + i * CW + 4
            v = has.get(c)
            if v:
                f.rect(x, y + 6, CW - 8, RH - 12, 'f-blk')
                if v != 'yes':
                    f.fits(v, 'f-sub', CW - 16, 'a cell')
                    f.text(x + (CW - 8) / 2.0, y + RH / 2.0 + 4, v, 'f-sub', 'middle')
                else:
                    f.raw('<circle class="k-ink" cx="%g" cy="%g" r="4"/>' % (x + (CW - 8) / 2.0, y + RH / 2.0))
            else:
                f.rect(x + 0.75, y + 6.75, CW - 9.5, RH - 13.5, 'f-gap')
        f.fits(result, 'f-sub', RW - S2, 'a result')
        f.text(MX + LW + len(COLS) * CW + S2, y + RH / 2.0 + 4, result, 'f-sub')
        y += RH + 4
    f.line([(MX, y + 2), (W - MX, y + 2)], 'f-rule')
    f.text(MX, y + 24, 'R is every run\'s: R.item() of the resource, R.endpoints, R.hasCluster(); the built-ins '
           'too, Math and the string methods among them', 'f-sub')
    ly = f.legend(y + 60, [('blk', 'the run has it'), ('gap', 'not there')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('js-hosts', build, paths=PATHS, symbols=SYMBOLS))
