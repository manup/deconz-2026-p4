#!/usr/bin/env python3
"""A script's value written as an attribute's octets: its type's width, low first, or refused.

    python3 diagrams/zcl-encode.py          # images/zcl-encode.png
Brief: zcl-encode.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
XV, XT, XO = MX, MX + 190, MX + 520
OW, H = 52, 36

PATHS = ['src/zcl/zcl_codec.c', 'src/zcl/zcl_codec.h']
SYMBOLS = ['ZclCodec_EncodeInteger', 'ZclCodec_EncodeString', 'ZCL_TYPE_INT16', 'ZCL_TYPE_UINT8', 'ZCL_TYPE_UINT16',
           'ZCL_TYPE_BOOLEAN', 'ZCL_TYPE_CHARACTER_STRING']

# (value, type, its id, octets or None, why)
ROWS = [('2500', 'int16', '0x29', ['c4', '09'], 'two octets, low first'),
        ('-1', 'int16', '0x29', ['ff', 'ff'], 'two\'s complement'),
        ('300', 'uint8', '0x20', None, 'one octet holds 0 to 255'),
        ('-1', 'uint16', '0x21', None, 'unsigned'),
        ('1', 'boolean', '0x10', ['01'], 'one octet'),
        ('2', 'boolean', '0x10', None, '0 or 1 only'),
        ('"Lamp"', 'char string', '0x42', ['04', '4c', '61', '6d', '70'], 'its length, then the text')]


def build():
    f = figure.Fig(W, 640, 'A VALUE WRITTEN',
                   'as wide as its type, low octet first; a value the type cannot hold is refused, never cut')
    y = f.top + 14
    for x, word in ((XV, 'the script\'s value'), (XT, 'the attribute\'s type'), (XO, 'the octets sent')):
        f.text(x, y, word, 'f-lab')
    y += 16
    for val, typ, tid, octs, why in ROWS:
        f.block(XV, y, 130, H, val, None, 'blk', center=True)
        f.arrow([(XV + 131, y + H / 2.0), (XT - 2, y + H / 2.0)])
        f.block(XT, y, 150, H, typ, None, 'tag')
        f.text(XT + 150 - 10, y + H / 2.0 + 4.5, tid, 'f-num', 'end')
        f.arrow([(XT + 151, y + H / 2.0), (XO - 2, y + H / 2.0)])
        if octs:
            x = XO
            for o in octs:
                f.block(x, y, OW, H, o, None, 'blk', center=True)
                x += OW
            f.text(x + S2 + 4, y + H / 2.0 + 4, why, 'f-sub')
        else:
            f.rect(XO, y, 2 * OW, H, 'f-fail')
            f.text(XO + OW, y + H / 2.0 + 4.5, 'refused', 'f-err', 'middle')
            f.text(XO + 2 * OW + S2 + 4, y + H / 2.0 + 4, why, 'f-sub')
        y += H + 12
    ly = f.legend(y + 24, [('blk', 'a value, an octet'), ('tag', 'the type the DDF names'),
                           ('fail', 'nothing is sent')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zcl-encode', build, paths=PATHS, symbols=SYMBOLS))
