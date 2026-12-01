#!/usr/bin/env python3
"""The tag a request carries and its confirm brings back: the device, the machine, the step.

    python3 diagrams/device-tag.py          # images/device-tag.png
Brief: device-tag.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/device/device_tag.h', 'src/device/device_tag.c', 'src/device/device.c']
SYMBOLS = ['DeviceTag_Make', 'DeviceTag_Answer', 'DeviceTag_Read', 'DeviceTag_IsStep', 'DEVICE_TAG_ANSWER',
           'DEVICE_TAG_INTERVIEW', 'DEVICE_TAG_BIND', 'DEVICE_TAG_READ', 'DEVICE_TAG_CHANGE',
           'DEVICE_TAG_NEIGHBORS', 'DeviceRead_Confirm', 'Device_OnConfirm']

U = 60                      # px per bit
X0 = MX + 60


def bits(f, y):
    for b in range(16):
        f.text(X0 + (15 - b) * U + U / 2.0, y, str(b), 'f-bit', 'middle')


def build():
    f = figure.Fig(W, 640, 'THE TAG OF A REQUEST',
                   '16 bits its confirm brings back: the device, the machine that asked, and the step it asked at')
    y1 = f.top + 40
    f.text(MX, y1 - 22, 'A MACHINE\'S REQUEST, DeviceTag_Make', 'f-cap')
    bits(f, y1 - 6)
    fields = [('slot', 'the device\'s index + 1', 7, 'blk'), ('kind', 'the machine', 3, 'blk'),
              ('step', 'its low 6 bits', 6, 'blk')]
    xs = []
    cx = X0
    for name, sub, n, kind in fields:
        f.block(cx, y1, n * U, 48, name, sub, kind, center=True)
        xs.append((cx, n * U))
        cx += n * U
    vy = y1 + 72
    vals = ['0000101', '010', '100101']
    for (x, w), v in zip(xs, vals):
        for i, c in enumerate(v):
            f.text(x + i * U + U / 2.0, vy, c, 'f-num', 'middle')
    f.text(MX, vy, 'e.g.', 'f-sub')
    ey = vy + 20
    f.text(xs[0][0] + xs[0][1] / 2.0, ey, '5: device 4', 'f-sub', 'middle')
    f.text(xs[1][0] + xs[1][1] / 2.0, ey, '2: a read', 'f-sub', 'middle')
    f.text(xs[2][0] + xs[2][1] / 2.0, ey, '37', 'f-sub', 'middle')

    y2 = ey + 64
    f.text(MX, y2 - 22, 'AN ANSWER TO A DEVICE, DeviceTag_Answer: NO MACHINE WAITS', 'f-cap')
    bits(f, y2 - 6)
    f.block(X0, y2, 7 * U, 48, '0x7f', 'DEVICE_TAG_ANSWER', 'tag', center=True)
    f.block(X0 + 7 * U, y2, 9 * U, 48, 'index', 'the device\'s index', center=True)
    f.text(X0, y2 + 48 + 20, 'on zcl_server\'s answers, a group command, a device asked to leave', 'f-sub')

    # the kinds
    ky = y2 + 48 + 60
    f.group(MX, ky, W - 2 * MX, 'kind', 'which machine the confirm goes to')
    kinds = [('0', 'DEVICE_TAG_INTERVIEW'), ('1', 'DEVICE_TAG_BIND'), ('2', 'DEVICE_TAG_READ'),
             ('3', 'DEVICE_TAG_CHANGE'), ('4', 'DEVICE_TAG_NEIGHBORS'), ('5 6 7', 'free')]
    kw = (W - 2 * MX) / 3.0
    kpos = []
    for i, (v, name) in enumerate(kinds):
        x = MX + (i % 3) * kw
        y = ky + 28 + (i // 3) * 22
        f.text(x, y, v, 'f-num')
        f.text(x + 44, y, name, 'f-lab' if name != 'free' else 'f-sub')
        kpos.append((x, y))

    # how a confirm is read: two confirms of the read come back while it waits at step 37
    ry = ky + 28 + 2 * 22 + 34
    f.group(MX, ry, W - 2 * MX, 'a confirm', 'Device_OnConfirm reads its tag, DeviceTag_Read; the read waits at step 37')
    cw, ch = 200, 46
    cy1 = ry + 24
    cy2 = cy1 + ch + 14
    f.block(MX, cy1, cw, ch, '0x0aa5', 'slot 5, kind 2, step 37', center=True)
    f.block(MX, cy2, cw, ch, '0x0aa4', 'slot 5, kind 2, step 36', 'gap', center=True)
    nx = MX + cw + 24
    for y, line in ((cy1, 'the step it waits for: taken'),
                    (cy2, 'a step behind, too late: counted, dropped, nothing moves')):
        f.fits(line, 'f-sub', W - MX - nx, 'the confirm\'s note')
        f.text(nx, y + ch / 2.0 + 4, line, 'f-sub')

    jx, jy = MX, cy2 + ch + 40
    m = motion.Motion(f, 'device-tag', period=13)
    still1 = 'a step told apart from the 63 before it; eight kinds, five taken'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))

    def lit(i, t0, t1, name, sub):
        x, w = xs[i]
        m.at(t0, t1, motion.rect(x, y1, w, 48, 'f-now'))
        m.at(t0, t1, motion.text(x + w / 2.0, y1 + 21, name, 'f-aid', 'middle'))
        m.at(t0, t1, motion.text(x + w / 2.0, y1 + 37, sub, 'f-asub', 'middle'))

    def say(t0, t1, mono, words):
        m.at(t0, t1, m.text(jx, jy, mono, 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    def confirm(y, name, sub, t0, t1):
        m.at(t0, t1, motion.rect(MX, y, cw, ch, 'f-now'))
        m.at(t0, t1, motion.text(MX + cw / 2.0, y + ch / 2.0 - 3, name, 'f-aid', 'middle'))
        m.at(t0, t1, motion.text(MX + cw / 2.0, y + ch / 2.0 + 13, sub, 'f-asub', 'middle'))

    # in motion the taken confirm is lit only while it is read
    m.still(motion.rect(MX, cy1, cw, ch, 'f-amb') +
            motion.text(MX + cw / 2.0, cy1 + ch / 2.0 - 3, '0x0aa5', 'f-aid', 'middle') +
            motion.text(MX + cw / 2.0, cy1 + ch / 2.0 + 13, 'slot 5, kind 2, step 37', 'f-asub', 'middle'))

    say(0.0, 1.6, 'confirm · tag 0x0aa5 · SUCCESS', 'a read\'s confirm comes back from the network')
    confirm(cy1, '0x0aa5', 'slot 5, kind 2, step 37', 0.0, 9.4)
    lit(0, 1.6, 4.0, 'slot', 'the device\'s index + 1')
    say(1.6, 4.0, 'slot 5 · not 0x7f', 'a machine\'s: the device in slot 5, index 4, its frames counted')
    lit(1, 4.0, 6.4, 'kind', 'the machine')
    m.at(4.0, 6.4, motion.rect(kpos[2][0] - 4, kpos[2][1] - 14, kw - 8, 20, 'f-now'), 0.2)
    m.at(4.0, 6.4, motion.text(kpos[2][0], kpos[2][1], '2', 'f-aid'))
    m.at(4.0, 6.4, motion.text(kpos[2][0] + 44, kpos[2][1], 'DEVICE_TAG_READ', 'f-aid'))
    say(4.0, 6.4, 'kind 2 · DeviceRead_Confirm', 'handed to the device\'s item read')
    lit(2, 6.4, 9.4, 'step', 'its low 6 bits')
    say(6.4, 9.4, 'step 37 · the read\'s step is 37', 'DeviceTag_IsStep: the read it waits for is confirmed')
    confirm(cy2, '0x0aa4', 'slot 5, kind 2, step 36', 9.4, 13.0)
    lit(2, 9.4, 13.0, 'step', 'its low 6 bits')
    say(9.4, 13.0, 'step 36 · the read\'s step is 37', 'a confirm that came too late: counted, dropped, '
        'nothing moves')

    m.end()
    f.h = jy + 20 + S4 + 8
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-tag', build, paths=PATHS, symbols=SYMBOLS))
