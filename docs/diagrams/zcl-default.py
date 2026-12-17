#!/usr/bin/env python3
"""The Default Response a unicast ZCL frame received is due, as zcl_codec decides it.

    python3 diagrams/zcl-default.py          # images/zcl-default.png
Brief: zcl-default.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
BW, BH = 200, 56
X = [MX, MX + 270, MX + 540, MX + 810]

PATHS = ['src/zcl/zcl_codec.c', 'src/zcl/zcl_codec.h', 'src/zcl_server/zcl_server.c']
SYMBOLS = ['ZclCodec_DefaultStatus', 'ZclCodec_DefaultResponse', 'ZCL_CODEC_PROCESSED', 'ZCL_CODEC_RESPONDED',
           'ZCL_CODEC_MALFORMED', 'ZCL_FC_DISABLE_DEFAULT_RESPONSE', 'ZCL_STATUS_SUCCESS',
           'ZCL_STATUS_MALFORMED_COMMAND', 'ZCL_STATUS_UNSUPPORTED_CLUSTER', 'ZCL_STATUS_UNSUP_COMMAND']


def svgOf(draw):
    """What draw puts on a figure, as SVG text, for motion to show."""
    g = figure.Fig(W, 10)
    draw(g)
    return ''.join(g.parts)


def build():
    f = figure.Fig(W, 640, 'THE DEFAULT RESPONSE DUE',
                   'SUCCESS only when the frame asks for one; an error even when it does not')
    y1 = f.top + 34
    y2 = y1 + BH + 76
    B = {}
    m = motion.Motion(f, 'zcl-default', period=18)

    def box(key, x, y, name, sub, kind='blk', w=BW, h=BH):
        B[key] = (x, y, w, h, name, sub, kind)
        if kind == 'amb':
            # amber in the still; in motion only the error a frame reaches is lit
            f.block(x, y, w, h, name, sub, 'blk')
            m.still(svgOf(lambda g: g.block(x, y, w, h, name, sub, 'amb')))
        else:
            f.block(x, y, w, h, name, sub, kind)

    f.text(X[0], y1 - 14, 'a unicast frame, after the device layer and zcl_server had it', 'f-sub')
    box('q0', X[0], y1, 'an answer itself?', 'a Default Response, or answered')
    box('q1', X[1], y1, 'taken?', 'or a report or a response')
    box('q3', X[2], y1, 'to endpoint 0xFF?', 'the broadcast endpoint')
    box('mal', X[3], y1 - 20, 'MALFORMED_COMMAND', 'its fields wrong', 'amb', w=W - MX - X[3], h=44)
    box('cl', X[3], y1 + 30, 'UNSUPPORTED_CLUSTER', 'a server side not served', 'amb', w=W - MX - X[3], h=44)
    box('cmd', X[3], y1 + 80, 'UNSUP_COMMAND', 'any other', 'amb', w=W - MX - X[3], h=44)
    box('q2', X[1], y2, 'asks for one?', 'default response not disabled')
    box('ok', X[2], y2, 'SUCCESS', None, w=140)
    yN = y2 + BH + 56
    box('none', X[0], yN, 'no Default Response', None, 'gap', w=X[2] + BW - X[0], h=44)

    E = {}
    mid = y1 + BH / 2.0

    def edge(key, pts, word, at, anchor='start'):
        E[key] = pts
        f.arrow(pts)
        f.text(at[0], at[1], word, 'f-sub', anchor)

    edge('q0q1', [(X[0] + BW + 1, mid), (X[1] - 2, mid)], 'no', ((X[0] + BW + X[1]) / 2.0, mid - 7), 'middle')
    edge('q1q3', [(X[1] + BW + 1, mid), (X[2] - 2, mid)], 'no', ((X[1] + BW + X[2]) / 2.0, mid - 7), 'middle')
    edge('q3err', [(X[2] + BW + 1, mid), (X[3] - 2, mid)], 'no', ((X[2] + BW + X[3]) / 2.0, mid - 7), 'middle')
    x = X[1] + BW / 2.0
    edge('q1q2', [(x, y1 + BH + 1), (x, y2 - 2)], 'yes', (x + S2, y1 + BH + 42))
    edge('q2ok', [(X[1] + BW + 1, y2 + BH / 2.0), (X[2] - 2, y2 + BH / 2.0)], 'yes',
         ((X[1] + BW + X[2]) / 2.0, y2 + BH / 2.0 - 7), 'middle')
    edge('q2no', [(x, y2 + BH + 1), (x, yN - 2)], 'no', (x + S2, y2 + BH + 32))
    x = X[0] + BW / 2.0
    edge('q0no', [(x, y1 + BH + 1), (x, yN - 2)], 'yes', (x + S2, y1 + BH + 42))
    x = X[2] + BW - 24
    edge('q3no', [(x, y1 + BH + 1), (x, yN - 2)], 'yes', (x + S2, y1 + BH + 42))
    f.text(X[3], y1 + 142, 'the first that holds; sent even', 'f-sub')
    f.text(X[3], y1 + 157, 'when the frame disabled it', 'f-sub')

    # played: three frames through it
    ys = yN + 44 + 34
    m.still(motion.text(MX, ys, 'the codec decides; zcl_server sends it, its direction turned and its own '
                        'default response disabled', 'f-sub'))

    def lit(key):
        x, y, w, h, name, sub, _ = B[key]
        return svgOf(lambda g: g.block(x, y, w, h, name, sub, 'amb'))

    cases = [
        ('a temperature report that asks for a Default Response', ['q0', 'q0q1', 'q1', 'q1q2', 'q2', 'q2ok', 'ok']),
        ('a cluster command to a server the coordinator\'s endpoint has not', ['q0', 'q0q1', 'q1', 'q1q3', 'q3', 'q3err',
                                                                          'cl']),
        ('a Default Response from the device', ['q0', 'q0no', 'none']),
    ]
    t = 0.4
    for words, path in cases:
        t0 = t
        for step in path:
            if step in E:
                m.at(t, t + 0.4, motion.hotEdge(E[step]))
                m.travel(E[step], t, t + 0.4)
                t += 0.4
            else:
                m.at(t, t + (2.0 if step in ('ok', 'cl', 'none') else 0.8), lit(step))
                t += 2.0 if step in ('ok', 'cl', 'none') else 0.8
        m.at(t0, t, m.text(MX, ys, words, 'f-sub'), 0)
        t += 0.3
    ly = f.legend(ys + 36, [('blk', 'a question'), ('amb', 'an error: always sent'), ('gap', 'no Default Response')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zcl-default', build, paths=PATHS, symbols=SYMBOLS))
