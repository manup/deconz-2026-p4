#!/usr/bin/env python3
"""Responses the zdp codec refuses: cut short, more than it holds, a length that lies.

    python3 diagrams/zdp-refused.py          # images/zdp-refused.png
Brief: zdp-refused.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
U, H = 46, 40

PATHS = ['src/zdp/zdp_codec.c', 'src/zdp/zdp_codec.h']
SYMBOLS = ['ZdpCodec_ParseActiveEpRsp', 'ZdpCodec_ParseSimpleBody', 'ZDP_CODEC_ENDPOINT_MAX', 'DC_ERR_INVALID',
           'DC_ERR_NO_SPACE']

# (title, what, fields, verdict, status); a field is (octets, field, units, bad)
CASES = [
    ('Active_EP_rsp', 'cut short', [('2a', 'seq', 1, 0), ('00', 'status', 1, 0), ('34 12', 'address', 2, 0),
                                    ('04', 'count', 1, 0), ('01 02', 'two of four', 2, 1)],
     'four endpoints said, two there: refused', 'DC_ERR_INVALID'),
    ('Active_EP_rsp', 'more than the codec holds', [('2a', 'seq', 1, 0), ('00', 'status', 1, 0),
                                                    ('34 12', 'address', 2, 0), ('09', 'count', 1, 1),
                                                    ('01 02 03 …', 'nine endpoints', 4, 0)],
     'nine endpoints, the codec holds eight: refused', 'DC_ERR_NO_SPACE'),
    ('Simple_Desc_rsp', 'a length that lies', [('2a', 'seq', 1, 0), ('00', 'status', 1, 0),
                                               ('34 12', 'address', 2, 0), ('16', 'length', 1, 1),
                                               ('01 04 01 …', '20 octets of fields', 5, 0),
                                               ('00 00', '2 more', 2, 1)],
     'length 22, the fields end at 20: refused', 'DC_ERR_INVALID'),
]


def bad(f, x, y, w, name, sub):
    f.fits(name, 'f-id', w - 8, 'the field %r' % name)
    f.fits(sub, 'f-sub', w - 8, 'the field %r' % name)
    f.rect(x, y, w, H, 'f-fail')
    f.text(x + w / 2.0, y + H / 2.0 - 3, name, 'f-id', 'middle')
    f.text(x + w / 2.0, y + H / 2.0 + 13, sub, 'f-sub', 'middle')


def build():
    f = figure.Fig(W, 600, 'RESPONSES REFUSED',
                   'every response is untrusted; one refused leaves the caller\'s output as it was')
    y = f.top + 12
    for title, what, fields, verdict, status in CASES:
        f.group(MX, y, W - 2 * MX, title, what)
        ys = y + 22
        x = MX
        for name, sub, units, isBad in fields:
            if isBad:
                bad(f, x, ys, units * U, name, sub)
            else:
                f.block(x, ys, units * U, H, name, sub, 'gap' if '…' in name else 'blk', center=True)
            x += units * U
        f.arrow([(x + S2, ys + H / 2.0), (x + 40, ys + H / 2.0)])
        f.text(x + 48, ys + H / 2.0 - 3, status, 'f-err')
        f.text(x + 48, ys + H / 2.0 + 13, verdict, 'f-sub')
        y = ys + H + 34
    ly = f.legend(y + 4, [('blk', 'a field'), ('fail', 'what refuses it'), ('gap', 'elided')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zdp-refused', build, paths=PATHS, symbols=SYMBOLS))
