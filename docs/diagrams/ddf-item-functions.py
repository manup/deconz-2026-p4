#!/usr/bin/env python3
"""An item's three functions: a frame in through parse, a read and a write out.

    python3 diagrams/ddf-item-functions.py          # images/ddf-item-functions.png
Brief: ddf-item-functions.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/ddf/ddf_compile.h', 'src/device/device_parse.c', 'devices/generic/items/config_heatsetpoint_item.json']
SYMBOLS = ['DdfFunction', 'DDF_FN_ZCL_ATTR', 'DDF_FN_ZCL_CMD', 'DDF_FN_IAS_ZONESTATUS', 'DDF_FN_NUMTOSTR',
           'DDF_FN_TIME', 'DDF_FN_SCRIPTED', 'DeviceParse_Indication', 'DeviceParse_WriteValue']

BW = [270, 330, 300]
G = (W - 2 * MX - sum(BW)) / 2.0
BH = 56
LANES = [
    ('parse', 'a frame in', [('Report Attributes', '0x0201 0x0012 = 2150', 'tag'),
                             ('parse: zcl:attr', 'eval: Item.val = Attr.val;', 'blk'),
                             ('config/heatsetpoint', 'set to 2150', 'blk')]),
    ('read', 'a value asked for', [('the item due', 'not heard within its interval', 'blk'),
                                   ('read: zcl:attr', '0x0201 0x0012', 'blk'),
                                   ('Read Attributes', 'its answer comes in through parse', 'tag')]),
    ('write', 'a value sent', [('a REST request', '{"heatsetpoint": 2200}', 'tag'),
                               ('write: zcl:attr, dt 0x29', 'eval: Item.val;', 'blk'),
                               ('Write Attributes', '0x0201 0x0012, int16 2200', 'tag')]),
]
WORDS = [('a report of 2150: Attr.val is 2150, the eval sets Item.val', 'DeviceParse_Indication runs it'),
         ('no report within its interval: the read function frames the request', 'the answer, like a report, '
          'goes through parse'),
         ('the eval\'s result, 2200, written as the dt says, an int16', 'DeviceParse_WriteValue runs it')]


def build():
    f = figure.Fig(W, 640, 'ONE ITEM, THREE FUNCTIONS',
                   'config/heatsetpoint of a thermostat, as its generic item has them: parse, read and write')
    xs = [MX, MX + BW[0] + G, MX + BW[0] + BW[1] + 2 * G]
    y = f.top + 30
    ways = []
    for k, (name, sub, blocks) in enumerate(LANES):
        f.group(MX, y, W - 2 * MX, name, sub)
        by = y + 20
        for (bname, bsub, kind), x, w in zip(blocks, xs, BW):
            f.block(x, by, w, BH, bname, bsub, kind)
        lane = []
        for i in range(2):
            pts = [(xs[i] + BW[i] + 2, by + BH / 2.0), (xs[i + 1] - 2, by + BH / 2.0)]
            f.arrow(pts)
            lane.append(pts)
        ways.append((by, lane))
        y = by + BH + 40

    fy = y - 4
    f.group(MX, fy, W - 2 * MX, 'fn', 'what a function is')
    kinds = 'zcl:attr · zcl:cmd · ias:zonestatus · numtostr · time · none · a function file\'s name, run as its script'
    f.fits(kinds, 'f-msg', W - 2 * MX, 'the kinds')
    f.text(MX, fy + 30, kinds, 'f-msg')
    f.text(MX, fy + 50, 'a function the item leaves out comes from its generic item', 'f-sub')

    jx, jy = MX, fy + 92
    m = motion.Motion(f, 'ddf-item-functions', period=13.5)
    still1 = 'parse takes a value in; read and write make the frame that goes out'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, 'eval and script run in js, with the item and the frame as host objects',
                        'f-sub'))

    t = 0.4
    for k, (by, lane) in enumerate(ways):
        blocks = LANES[k][2]
        for i in range(3):
            x, w = xs[i], BW[i]
            name, sub, kind = blocks[i]
            m.at(t, t + 1.1, motion.rect(x, by, w, BH, 'f-now'))
            m.at(t, t + 1.1, motion.text(x + 12, by + BH / 2.0 - 3, name, 'f-aid'))
            m.at(t, t + 1.1, motion.text(x + 12, by + BH / 2.0 + 13, sub, 'f-asub'))
            if i < 2:
                m.travel(lane[i], t + 1.1 - 0.35, t + 1.1)
            t += 1.1
        m.at(t - 3.3, t, m.text(jx, jy, WORDS[k][0], 'f-msg'), 0)
        m.at(t - 3.3, t, m.text(jx, jy + 20, WORDS[k][1], 'f-sub'), 0)
        t += 0.9

    ly = f.legend(jy + 56, [('tag', 'a frame, a request'), ('blk', 'the item and its functions'),
                            ('out', 'which way a value goes')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-item-functions', build, paths=PATHS, symbols=SYMBOLS))
