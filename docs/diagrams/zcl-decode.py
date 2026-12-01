#!/usr/bin/env python3
"""A temperature report read octet by octet, its frame control's bits opened.

    python3 diagrams/zcl-decode.py          # images/zcl-decode.png
Brief: zcl-decode.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S1, S2, S4  # noqa: E402

W = 1072
U, H = 112, 48

PATHS = ['src/zcl/zcl_codec.c', 'src/zcl/zcl_codec.h', 'src/zcl/zcl_spec.h']
SYMBOLS = ['ZclCodec_ParseHeader', 'ZclCodec_NextAttribute', 'ZCL_FC_CLUSTER_SPECIFIC', 'ZCL_FC_MANUFACTURER_SPECIFIC',
           'ZCL_FC_SERVER_TO_CLIENT', 'ZCL_FC_DISABLE_DEFAULT_RESPONSE', 'ZCL_CMD_REPORT_ATTRIBUTES', 'ZCL_TYPE_INT16']

# (octets, field, units, what motion says)
OCTETS = [('08', 'frame control', 1, 'frame control 0x08: a general command, from the server side, no manufacturer '
                                       'code, a Default Response wanted'),
          ('2a', 'sequence', 1, 'sequence 0x2a: the device\'s own, repeated in the Default Response'),
          ('0a', 'command', 1, 'command 0x0a: Report Attributes; the payload follows'),
          ('00 00', 'attribute', 2, 'attribute 0x0000: MeasuredValue of Temperature Measurement'),
          ('29', 'type', 1, 'type 0x29: a signed 16-bit integer, so two octets follow'),
          ('c4 09', 'value', 2, 'value 0x09c4, low octet first: 2500, hundredths of a degree'),
          ('…', 'next', 1, 'the frame ends: no next attribute')]

# the frame control's bits, high to low: (bits, name, this frame's value, what it means here)
BITS = [('7-5', 'reserved', '000', ''), ('4', 'disable default response', '0', 'one is wanted'),
        ('3', 'direction', '1', 'server to client'), ('2', 'manufacturer specific', '0', 'no code follows'),
        ('1-0', 'frame type', '00', 'a general command')]


def svgOf(draw):
    g = figure.Fig(W, 10)
    draw(g)
    return ''.join(g.parts)


def build():
    f = figure.Fig(W, 640, 'A REPORT, OCTET BY OCTET',
                   'the frame control says what follows; the type says how long the value is')
    y = f.top + 20
    f.group(MX, y, W - 2 * MX, 'Report Attributes', 'Temperature Measurement, from a sensor; invented values')
    ys = y + 60
    pos, x, off = [], MX, 0
    for octs, name, units, _ in OCTETS:
        kind = 'gap' if octs == '…' else 'blk'
        f.block(x, ys, units * U, H, octs, name, kind, center=True)
        if kind != 'gap':
            f.text(x + 2, ys - S1, str(off), 'f-bit')
            off += len(octs.split())
        pos.append((x, units * U))
        x += units * U
    hx0, hx1 = MX, MX + 3 * U
    f.hbracket(hx0, hx1, ys - 18, 'the header')
    f.hbracket(MX + 3 * U, MX + 8 * U, ys - 18, 'the payload: one attribute')

    # the frame control opened
    yb = ys + H + 56
    f.line([(MX, ys + H), (MX, yb - 20)], 'f-rule')
    f.line([(MX + U, ys + H), (MX + W - 2 * MX, yb - 20)], 'f-rule')
    BW = (W - 2 * MX) / float(len(BITS))
    for i, (bits, name, val, means) in enumerate(BITS):
        bx = MX + i * BW
        f.block(bx, yb, BW, H, val, name, 'gap' if name == 'reserved' else 'blk', center=True)
        f.text(bx + 2, yb - S1, 'bit ' + bits, 'f-bit')
        if means:
            f.fits(means, 'f-sub', BW - 8, 'the bit %r' % name)
            f.text(bx + BW / 2.0, yb + H + 16, means, 'f-sub', 'middle')

    yr = yb + H + 52
    m = motion.Motion(f, 'zcl-decode', period=13)
    m.still(motion.text(MX, yr, 'ZclCodec_ParseHeader reads the header; ZclCodec_NextAttribute reads one attribute '
                        'and finds where the next begins', 'f-sub'))
    t = 0.4
    for (octs, name, units, says), (x, w) in zip(OCTETS, pos):
        kind = 'gap' if octs == '…' else 'blk'
        dwell = 2.6 if name == 'frame control' else 1.5
        m.at(t, t + dwell, svgOf(lambda g, x=x, w=w, o=octs, n=name, k=kind: g.block(x, ys, w, H, o, n, 'amb',
                                                                                    center=True)))
        m.at(t, t + dwell, m.text(MX, yr, says, 'f-sub'), 0)
        if name == 'frame control':
            for i, (bits, bn, val, _means) in enumerate(BITS[1:], 1):
                bx = MX + i * BW
                m.at(t + 0.4 * i, t + dwell, svgOf(lambda g, bx=bx, v=val, bn=bn: g.block(bx, yb, BW, H, v, bn, 'amb',
                                                                                         center=True)))
        t += dwell
    ly = f.legend(yr + 36, [('blk', 'a field, its octets as sent'), ('gap', 'reserved, or not there')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zcl-decode', build, paths=PATHS, symbols=SYMBOLS))
