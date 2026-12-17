#!/usr/bin/env python3
"""A frame from a device, its ZCL header read once by apsde, through the core's three ZCL
behaviours, each told what the one before made of it; the Default Response is the last one's to send.

    python3 diagrams/core-frame.py          # images/core-frame.png
Brief: core-frame.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/core/core_events.c', 'src/core/core_actor.c', 'src/core/core.c', 'src/device/device.h', 'src/group/group.h', 'src/zcl_server/zcl_server.h',
         'src/zcl/zcl_codec.h']
SYMBOLS = ['ZIGBEE_M_APS_DATA_INDICATION', 'Apsde_OnIndication', 'Apsde_AddReceiver', 'Device_OnIndication', 'Group_OnIndication', 'ZclServer_OnIndication',
           'ZCL_CODEC_NOT_PROCESSED', 'ZCL_CODEC_PROCESSED', 'ZCL_CODEC_RESPONDED', 'ZclCodec_DefaultStatus']

BW, BH, G = 160, 62, 58


def build():
    f = figure.Fig(W, 560, 'ONE FRAME, THREE BEHAVIOURS',
                   'apsde reads the frame once and hands it on; each behaviour is told what the one before made of it')
    top = f.top + 50
    xs = [MX + 116 + i * (BW + G) for i in range(3)]
    steps = [('device layer', 'Device_OnIndication', 'its items parse it'),
             ('group', 'Group_OnIndication', 'takes a Groups answer'),
             ('zcl_server', 'ZclServer_OnIndication', 'answers what it serves')]
    f.block(MX, top + 6, 90, BH - 12, 'apsde', 'header once', 'tag', center=True)
    f.text(MX, top + BH + 14, 'Apsde_OnIndication', 'f-axl')
    f.arrow([(MX + 91, top + BH / 2.0), (xs[0] - 2, top + BH / 2.0)])
    for (name, fn, sub), x in zip(steps, xs):
        f.block(x, top, BW, BH, name, sub)
        f.text(x, top - 8, fn, 'f-axl')
    f.fits('ZclServer_OnIndication', 'f-axl', BW + G - 8, 'the function over a block')
    links = []
    for i in range(2):
        a = [(xs[i] + BW + 1, top + BH / 2.0), (xs[i + 1] - 2, top + BH / 2.0)]
        f.arrow(a)
        links.append(a)
        f.text(xs[i] + BW + G / 2.0, top + BH / 2.0 + 18, 'handling', 'f-sub', 'middle')

    # what zcl_server sends: three outcomes
    ox = xs[2] + BW + 40
    ow = W - MX - ox
    outs = [('RESPONDED', 'another reply sent: no Default Response'),
            ('PROCESSED', 'SUCCESS, unless the frame disabled it'),
            ('NOT_PROCESSED', 'an error status, even if disabled')]
    oy0 = top - 50
    oys = [oy0 + i * (BH - 10 + 14) for i in range(3)]
    jx = ox - 18
    f.line([(xs[2] + BW + 1, top + BH / 2.0), (jx, top + BH / 2.0)], 'f-out')
    f.line([(jx, oys[0] + (BH - 10) / 2.0), (jx, oys[2] + (BH - 10) / 2.0)], 'f-out')
    for (name, sub), y in zip(outs, oys):
        f.block(ox, y, ow, BH - 10, name, sub, 'blk')
        f.arrow([(jx, y + (BH - 10) / 2.0), (ox - 2, y + (BH - 10) / 2.0)])
    f.text(ox, oys[2] + BH - 10 + 18, 'ZclCodec_DefaultStatus', 'f-axl')

    # the two cases the site plays
    cy = oys[2] + BH + 40
    f.group(MX, cy, W - 2 * MX, 'two frames', 'one processed, one responded to')
    cases = [('a report of On/Off', 'the device layer parses state/on: PROCESSED; group passes it on; '
              'zcl_server sends SUCCESS'),
             ('a Read Attributes of Time', 'no item parses it: NOT_PROCESSED; group passes it on; '
              'zcl_server answers the time: RESPONDED')]
    for k, (name, words) in enumerate(cases):
        f.text(MX, cy + 30 + k * 22, name, 'f-msg')
        f.text(MX + 230, cy + 30 + k * 22, words, 'f-sub')

    m = motion.Motion(f, 'core-frame', period=12)

    def lit(i):
        name, fn, sub = steps[i]
        return (motion.rect(xs[i], top, BW, BH, 'f-now') + motion.text(xs[i] + S3, top + BH / 2.0 - 3, name, 'f-aid') +
                motion.text(xs[i] + S3, top + BH / 2.0 + 13, sub, 'f-asub'))

    def out(k):
        name, sub = outs[k]
        y = oys[k]
        return (motion.rect(ox, y, ow, BH - 10, 'f-now') + motion.text(ox + S3, y + (BH - 10) / 2.0 - 3, name, 'f-aid') +
                motion.text(ox + S3, y + (BH - 10) / 2.0 + 13, sub, 'f-asub'))

    def tag(i, word, t0, t1):
        x = xs[i] + BW + G / 2.0
        m.at(t0, t1, motion.rect(x - 26, top + BH / 2.0 + 7, 52, 15, 'f-blk', rx=3), 0)
        m.at(t0, t1, m.text(x, top + BH / 2.0 + 18, word, 'f-bit', 'middle'), 0)

    m.still(lit(2))
    for c, (taken, final) in enumerate([(('DONE', 'DONE'), 1), (('NOT', 'NOT'), 0)]):
        t = 0.4 + c * 5.8
        m.at(t, t + 5.4, motion.rect(MX - 6, cy + 16 + c * 22, W - 2 * MX + 12, 20, 'f-alt'))
        m.travel([(MX + 91, top + BH / 2.0), (xs[0] - 2, top + BH / 2.0)], t, t + 0.4)
        for i in range(3):
            m.at(t + 0.4 + i * 1.2, t + 1.6 + i * 1.2, lit(i))
            if i < 2:
                tag(i, taken[i], t + 1.4 + i * 1.2, t + 5.4)
                m.travel(links[i], t + 1.2 + i * 1.2, t + 1.6 + i * 1.2)
        m.at(t + 4.0, t + 5.4, out(final))

    ly = f.legend(cy + 30 + 2 * 22 + 22, [('amb', 'zcl_server: the answer is its'), ('blk', 'a behaviour, an outcome'),
                                        ('tag', 'apsde, from the network'),
                                        ('out', 'the frame, and what was made of it')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('core-frame', build, paths=PATHS, symbols=SYMBOLS))
