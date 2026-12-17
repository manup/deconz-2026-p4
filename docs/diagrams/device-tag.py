#!/usr/bin/env python3
"""The tag a request carries and its confirm brings back: the owner, then the device, the machine, the step.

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

PATHS = ['src/apsde/apsde.h', 'src/apsde/apsde.c', 'src/device/device_tag.h', 'src/device/device_tag.c',
         'src/device/device.c', 'src/core/core.c']
SYMBOLS = ['Apsde_DataRequest', 'Apsde_OnConfirm', 'APSDE_OWNER_NONE', 'APSDE_OWNER_DEVICE_MACHINE',
           'APSDE_OWNER_DEVICE', 'APSDE_OWNER_MGMT_LQI', 'DeviceTag_Make', 'DeviceTag_Split', 'DeviceTag_IsStep',
           'DEVICE_TAG_INTERVIEW', 'DEVICE_TAG_BIND', 'DEVICE_TAG_READ', 'DEVICE_TAG_CHANGE', 'DeviceRead_Confirm',
           'Device_OnConfirm']

U = 30                      # px per bit
X0 = MX + 60


def bits(f, y):
    for b in range(32):
        if b % 4 == 0 or b in (6, 9, 25, 28, 31):
            f.text(X0 + (31 - b) * U + U / 2.0, y, str(b), 'f-bit', 'middle')


def strip(f, y, fields, vals, x0=X0):
    xs = []
    cx = x0
    for name, sub, n, kind in fields:
        f.block(cx, y, n * U, 48, name, sub, kind, center=True)
        xs.append((cx, n * U))
        cx += n * U
    vy = y + 72
    for (x, w), v in zip(xs, vals):
        for i, c in enumerate(v):
            f.text(x + i * U + U / 2.0, vy, c, 'f-num', 'middle')
    f.text(MX, vy, 'e.g.', 'f-sub')
    return xs, vy


def build():
    f = figure.Fig(W, 760, 'THE TAG OF A REQUEST',
                   '32 bits its confirm brings back: who waits for it, and, for a machine, the device, the '
                   'machine and the step')
    y0 = f.top + 40
    f.text(MX, y0 - 22, 'EVERY REQUEST, Apsde_DataRequest', 'f-cap')
    bits(f, y0 - 6)
    owner, vy0 = strip(f, y0, [('owner', 'who waits', 4, 'tag'), ('the owner\'s tag', 'its own 28 bits', 28, 'blk')],
                       ['0001', ''])
    f.text(owner[0][0] + owner[0][1] / 2.0, vy0 + 20, '1: a machine', 'f-sub', 'middle')

    y1 = vy0 + 64
    f.text(MX, y1 - 22, 'A MACHINE\'S OWNER TAG, DeviceTag_Make', 'f-cap')
    bits(f, y1 - 6)
    xs, vy = strip(f, y1, [('', '', 3, 'gap'), ('slot', 'the device\'s index + 1', 16, 'blk'),
                           ('kind', 'the machine', 3, 'blk'), ('step', 'low 6 bits', 6, 'blk')],
                   ['', '0000000000000101', '010', '100101'], X0 + 4 * U)
    xs = xs[1:]
    ey = vy + 20
    f.text(xs[0][0] + xs[0][1] / 2.0, ey, '5: device 4', 'f-sub', 'middle')
    f.text(xs[1][0] + xs[1][1] / 2.0, ey, '2: a read', 'f-sub', 'middle')
    f.text(xs[2][0] + xs[2][1] / 2.0, ey, '37', 'f-sub', 'middle')

    # the owners
    oy = ey + 44
    f.group(MX, oy, W - 2 * MX, 'owner', 'whom Apsde_OnConfirm hands the confirm to, in the core')
    owners = [('0', 'APSDE_OWNER_NONE', 'a groupcast, a Mgmt_Leave_req: counted alone'),
              ('1', 'APSDE_OWNER_DEVICE_MACHINE', 'the machine its tag names, below'),
              ('2', 'APSDE_OWNER_DEVICE', 'zcl_server\'s and group\'s frames: the device\'s counts'),
              ('3', 'APSDE_OWNER_MGMT_LQI', 'the round of neighbour tables')]
    for i, (v, name, sub) in enumerate(owners):
        y = oy + 28 + i * 22
        f.text(MX, y, v, 'f-num')
        f.text(MX + 44, y, name, 'f-lab')
        f.text(MX + 340, y, sub, 'f-sub')

    # the kinds
    ky = oy + 28 + 4 * 22 + 20
    f.group(MX, ky, W - 2 * MX, 'kind', 'which machine of the device layer the confirm goes to')
    kinds = [('0', 'DEVICE_TAG_INTERVIEW'), ('1', 'DEVICE_TAG_BIND'), ('2', 'DEVICE_TAG_READ'),
             ('3', 'DEVICE_TAG_CHANGE'), ('4-7', 'free')]
    kw = (W - 2 * MX) / 3.0
    kpos = []
    for i, (v, name) in enumerate(kinds):
        x = MX + (i % 3) * kw
        y = ky + 28 + (i // 3) * 22
        f.text(x, y, v, 'f-num')
        f.text(x + 44, y, name, 'f-lab' if name != 'free' else 'f-sub')
        kpos.append((x, y))

    # how a confirm is read: two confirms of the read come back while it waits at step 37
    ry = ky + 28 + 2 * 22 + 30
    f.group(MX, ry, W - 2 * MX, 'a confirm', 'Device_OnConfirm reads its tag, DeviceTag_Split; the read waits at step 37')
    cw, ch = 200, 46
    cy1 = ry + 24
    cy2 = cy1 + ch + 14
    f.block(MX, cy1, cw, ch, '0x10000aa5', 'slot 5, kind 2, step 37', center=True)
    f.block(MX, cy2, cw, ch, '0x10000aa4', 'slot 5, kind 2, step 36', 'gap', center=True)
    nx = MX + cw + 24
    for y, line in ((cy1, 'the step it waits for: taken'),
                    (cy2, 'a step behind, too late: counted, dropped, nothing moves')):
        f.fits(line, 'f-sub', W - MX - nx, 'the confirm\'s note')
        f.text(nx, y + ch / 2.0 + 4, line, 'f-sub')

    jx, jy = MX, cy2 + ch + 40
    m = motion.Motion(f, 'device-tag', period=13)
    still1 = 'a step told apart from the 63 before it; eight kinds, four taken'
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
            motion.text(MX + cw / 2.0, cy1 + ch / 2.0 - 3, '0x10000aa5', 'f-aid', 'middle') +
            motion.text(MX + cw / 2.0, cy1 + ch / 2.0 + 13, 'slot 5, kind 2, step 37', 'f-asub', 'middle'))

    say(0.0, 1.6, 'confirm · tag 0x10000aa5 · SUCCESS', 'owner 1: the core hands it to the device layer')
    confirm(cy1, '0x10000aa5', 'slot 5, kind 2, step 37', 0.0, 9.4)
    lit(0, 1.6, 4.0, 'slot', 'the device\'s index + 1')
    say(1.6, 4.0, 'slot 5', 'the device in slot 5, index 4: its frames counted')
    lit(1, 4.0, 6.4, 'kind', 'the machine')
    m.at(4.0, 6.4, motion.rect(kpos[2][0] - 4, kpos[2][1] - 14, kw - 8, 20, 'f-now'), 0.2)
    m.at(4.0, 6.4, motion.text(kpos[2][0], kpos[2][1], '2', 'f-aid'))
    m.at(4.0, 6.4, motion.text(kpos[2][0] + 44, kpos[2][1], 'DEVICE_TAG_READ', 'f-aid'))
    say(4.0, 6.4, 'kind 2 · DeviceRead_Confirm', 'handed to the device\'s item read')
    lit(2, 6.4, 9.4, 'step', 'its low 6 bits')
    say(6.4, 9.4, 'step 37 · the read\'s step is 37', 'DeviceTag_IsStep: the read it waits for is confirmed')
    confirm(cy2, '0x10000aa4', 'slot 5, kind 2, step 36', 9.4, 13.0)
    lit(2, 9.4, 13.0, 'step', 'its low 6 bits')
    say(9.4, 13.0, 'step 36 · the read\'s step is 37', 'a confirm that came too late: counted, dropped, '
        'nothing moves')

    m.end()
    f.h = jy + 20 + S4 + 8
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-tag', build, paths=PATHS, symbols=SYMBOLS))
