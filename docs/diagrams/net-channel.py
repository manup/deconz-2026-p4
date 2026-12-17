#!/usr/bin/env python3
"""A new network's channel, chosen from the energy scan: two examples side by side.

    python3 diagrams/net-channel.py          # images/net-channel.png
Brief: net-channel.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
PW = (W - 2 * MX - 48) / 2.0          # one example's width
FLOOR, TOP, PX = -100, -77, 5.0      # the scale: dBm at the bottom and top, px per dB

PATHS = ['src/zigbee/zigbee_channel.c', 'src/zigbee/zigbee_channel.h', 'src/zigbee/zigbee.c']
SYMBOLS = ['ZigbeeChannel_Choose', 'ZIGBEE_CHANNEL_TIE_DB', 'ZIGBEE_CHANNEL_PREFERRED', 'ZIGBEE_CHANNEL_DEFAULT',
           'ZIGBEE_STATE_SCANNING']

PREFERRED = [15, 20, 25, 11]
TIE = 3

# invented levels, in dBm; None: the scan did not measure the channel
EXAMPLES = [
    ('A', 'two quiet channels', {11: -92, 15: -90, 20: -78, 25: -86}),
    ('B', 'one clearly quieter', {11: -95, 15: -84, 20: None, 25: -88}),
]


def choose(levels):
    measured = [v for v in levels.values() if v is not None]
    if not measured:
        return 15
    q = min(measured)
    for c in PREFERRED:
        if levels[c] is not None and levels[c] - q <= TIE:
            return c
    return 15


def panel(f, x0, y0, key, name, levels):
    f.group(x0, y0, PW, 'example %s' % key, name)
    yb = y0 + 24 + (TOP - FLOOR) * PX          # the bars' floor
    q = min(v for v in levels.values() if v is not None)
    won = choose(levels)
    xa = x0 + 34
    # the tie band: within ZIGBEE_CHANNEL_TIE_DB of the quietest
    yq, yt = yb - (q - FLOOR) * PX, yb - (q + TIE - FLOOR) * PX
    f.rect(xa, yt, PW - 40, yq - yt, 'f-alt', rx=1)
    for i, c in enumerate([11, 15, 20, 25]):
        cx = xa + 20 + i * 110
        v = levels[c]
        if v is None:
            f.block(cx, yb - 44, 84, 44, '?', 'not measured', 'gap', center=True)
        else:
            h = (v - FLOOR) * PX
            f.rect(cx, yb - h, 84, h, 'f-amb' if c == won else 'f-blk')
            f.text(cx + 42, yb + 36, '%d dBm' % v, 'f-num', 'middle')
        f.text(cx + 42, yb + 18, str(c), 'f-id', 'middle')
    f.line([(xa, yb), (x0 + PW - 6, yb)], 'f-rule')
    f.text(x0, yb + 18, 'ch', 'f-lab')

    # the preferred order, walked until one is in the band
    yo = yb + 60
    f.text(x0, yo + 16, 'order', 'f-lab')
    cx = x0 + 60
    for i, c in enumerate(PREFERRED):
        v = levels[c]
        inBand = v is not None and v - q <= TIE
        kind = 'amb' if c == won else ('gap' if PREFERRED.index(c) > PREFERRED.index(won) else 'blk')
        sub = 'taken' if c == won else ('not measured' if v is None else
                                         ('not reached' if kind == 'gap' else ('in the band' if inBand else 'too loud')))
        f.block(cx, yo, 92, 44, str(c), sub, kind, center=True)
        if i < len(PREFERRED) - 1:
            f.arrow([(cx + 93, yo + 22), (cx + 108, yo + 22)])
        cx += 110
    return yo + 44


def build():
    f = figure.Fig(W, 600, 'A NEW NETWORK\'S CHANNEL',
                   'the quietest of 11, 15, 20 and 25 wins; within 3 dB of it, 15, 20 and 25 go before 11 '
                   '(invented levels)')
    y0 = f.top + 12
    end = 0
    for i, (key, name, levels) in enumerate(EXAMPLES):
        end = max(end, panel(f, MX + i * (PW + 48), y0, key, name, levels))
    ly = f.legend(end + 36, [('blk', 'a channel\'s level, louder is taller'), ('amb', 'the channel taken'),
                              ('alt', 'as quiet as the quietest'), ('gap', 'not measured, or not reached')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('net-channel', build, paths=PATHS, symbols=SYMBOLS))
