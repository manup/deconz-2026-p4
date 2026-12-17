#!/usr/bin/env python3
"""A Simple_Desc request and its response, octet by octet, as zdp_codec writes and reads them.

    python3 diagrams/zdp-frames.py          # images/zdp-frames.png
Brief: zdp-frames.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S1, S4  # noqa: E402

W = 1072
U = 56                               # px per unit
H = 44

PATHS = ['src/zdp/zdp_codec.c', 'src/zdp/zdp_codec.h', 'src/zdp/zdp_spec.h', 'src/device/device_interview.c']
SYMBOLS = ['ZdpCodec_SimpleDescReq', 'ZdpCodec_ParseHeader', 'ZdpCodec_ParseSimpleDescRsp', 'ZdpCodec_ParseSimpleBody',
           'ZdpCodec_PutSimpleBody', 'ZDP_SIMPLE_DESC_REQ', 'ZDP_SIMPLE_DESC_RSP', 'ZDP_CODEC_HEADER_LEN']

# (octets shown, field, units, kind, what motion reads out)
REQ = [('2a', 'seq', 1, 'blk', 'its sequence number, which the response repeats'),
       ('34 12', 'address', 2, 'blk', 'the device asked about, 0x1234, low octet first'),
       ('01', 'endpoint', 1, 'blk', 'the endpoint asked about')]
RSP = [('2a', 'seq', 1, 'blk', 'sequence 0x2a: the request\'s, so the interview takes it as its answer'),
       ('00', 'status', 1, 'blk', 'status 0x00: success; anything else carries no descriptor'),
       ('34 12', 'address', 2, 'blk', 'the address it is about: 0x1234'),
       ('14', 'length', 1, 'blk', 'length 20: the descriptor must be exactly 20 octets'),
       ('01', 'endpoint', 1, 'blk', 'endpoint 1'),
       ('04 01', 'profile', 2, 'blk', 'profile 0x0104, Home Automation'),
       ('00 01', 'device', 2, 'blk', 'device 0x0100'),
       ('01', 'version', 1, 'blk', 'version 1: only its low four bits'),
       ('05', 'inputs', 1, 'blk', '5 input clusters follow, 2 octets each'),
       ('00 00 03 00 …', '5 clusters', 3, 'gap', 'Basic, Identify, Groups, Scenes, On/Off'),
       ('01', 'outputs', 1, 'blk', '1 output cluster follows'),
       ('19 00', '1 cluster', 2, 'blk', 'OTA: and here the 20 octets end, exactly')]


OCTETS = {'00 00 03 00 …': 10}      # a field drawn shorter than it is


def svgOf(draw):
    """What draw puts on a figure, as SVG text, for motion to show or the still to keep."""
    g = figure.Fig(W, 10)
    draw(g)
    return ''.join(g.parts)


def row(f, x, y, fields):
    """The fields left to right; returns each one's (x, w)."""
    at, out, off = x, [], 0
    for name, sub, units, kind, _ in fields:
        f.block(at, y, units * U, H, name, sub, kind, center=True)
        f.text(at + 2, y - S1, str(off), 'f-bit')
        out.append((at, units * U))
        at += units * U
        off += OCTETS.get(name, len(name.split()))
    return out


def build():
    f = figure.Fig(W, 600, 'A SIMPLE DESCRIPTOR, ASKED AND ANSWERED',
                   'every response opens with sequence, status and address; a descriptor ends where its length says')
    y = f.top + 24
    f.group(MX, y, W - 2 * MX, 'Simple_Desc_req', 'cluster 0x0004, to the device\'s endpoint 0')
    yq = y + 34
    req = row(f, MX, yq, REQ)

    y = yq + H + 40
    f.group(MX, y, W - 2 * MX, 'Simple_Desc_rsp', 'cluster 0x8004, from the device')
    yr = y + 64
    rsp = row(f, MX, yr, RSP)
    hx0, hx1 = rsp[0][0], rsp[2][0] + rsp[2][1]
    f.hbracket(hx0, hx1, yr - 18, 'every response')
    bx0, bx1 = rsp[4][0], rsp[-1][0] + rsp[-1][1]
    f.hbracket(bx0, bx1, yr - 18, 'the descriptor: exactly length octets')
    f.hbracket(bx0, bx1, yr + H + 8, 'what zll.db keeps, as deCONZ v2 keeps it', below=True)

    ys = yr + H + 58
    m = motion.Motion(f, 'zdp-frames', period=17)
    m.still(motion.text(MX, ys, 'read in order: the header first, then the descriptor, which must end exactly where '
                        'its length says', 'f-sub'))
    ly = f.legend(ys + 40, [('blk', 'a field, its octets as sent'), ('gap', 'elided'),
                            ('br', 'read together')])

    # played: the request written, then the response read field by field
    t = 0.4
    for (name, sub, units, _kind, says), (x, w) in zip(REQ, req):
        m.at(t, t + 1.0, svgOf(lambda g, x=x, w=w, name=name, sub=sub: g.block(x, yq, w, H, name, sub, 'amb',
                                                                              center=True)))
        m.at(t, t + 1.0, m.text(MX, ys, 'written: ' + says, 'f-sub'), 0)
        t += 1.0
    t += 0.4
    for (name, sub, units, _kind, says), (x, w) in zip(RSP, rsp):
        m.at(t, t + 1.0, svgOf(lambda g, x=x, w=w, name=name, sub=sub: g.block(x, yr, w, H, name, sub, 'amb',
                                                                              center=True)))
        m.at(t, t + 1.0, m.text(MX, ys, 'read: ' + says, 'f-sub'), 0)
        t += 1.0
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zdp-frames', build, paths=PATHS, symbols=SYMBOLS))
