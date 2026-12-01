#!/usr/bin/env python3
"""The tag the device layer puts on a request, which its confirm carries back.

    python3 diagrams/aps-tag.py          # images/aps-tag.png
Brief: aps-tag.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S1, S2, S4  # noqa: E402

W = 1072
CW = (W - 2 * MX) / 16.0             # one bit
H = 44

PATHS = ['src/device/device_tag.c', 'src/device/device_tag.h', 'src/device/device.c']
SYMBOLS = ['DeviceTag_Make', 'DeviceTag_Answer', 'DeviceTag_Read', 'DeviceTag_IsStep', 'DEVICE_TAG_ANSWER',
           'DEVICE_TAG_STEP_MASK', 'DEVICE_TAG_INTERVIEW', 'DEVICE_TAG_BIND', 'DEVICE_TAG_READ', 'DEVICE_TAG_CHANGE',
           'DEVICE_TAG_NEIGHBORS']

TAG = (5 << 9) | (2 << 6) | 13       # the device in slot 5, an item read, its step 13


def svgOf(draw):
    g = figure.Fig(W, 10)
    draw(g)
    return ''.join(g.parts)


def bits(f, y, value):
    for i in range(16):
        b = 15 - i
        x = MX + i * CW
        f.block(x, y, CW, 30, str((value >> b) & 1), None, 'blk', center=True)
        f.text(x + CW / 2.0, y - S1, str(b), 'f-bit', 'middle')


def build():
    f = figure.Fig(W, 700, 'THE TAG ON A REQUEST',
                   'its confirm carries it back: which device, which sender, and the sender\'s step when it sent')
    y = f.top + 12
    f.group(MX, y, W - 2 * MX, 'a sender\'s request', 'tag 0x%04x' % TAG)
    yf = y + 22
    F = [('slot 5', 'the device: its index + 1', 7), ('kind 2', 'the sender: an item read', 3),
         ('step 13', 'the low 6 bits of its step', 6)]
    pos, x = [], MX
    for name, sub, n in F:
        f.block(x, yf, n * CW, H, name, sub, 'blk')
        pos.append((x, n * CW, name, sub))
        x += n * CW
    yb = yf + H + 20
    bits(f, yb, TAG)
    f.text(MX, yb + 30 + 22, 'the kinds: 0 interview, 1 binding round, 2 item read, 3 a request\'s change, '
           '4 neighbour tables', 'f-sub')

    y2 = yb + 30 + 56
    f.group(MX, y2, W - 2 * MX, 'an answer no sender waits for', 'zcl_server\'s answers, a group command, a leave')
    ya = y2 + 22
    f.block(MX, ya, 7 * CW, H, '0x7f', 'not a device\'s slot', 'tag')
    f.block(MX + 7 * CW, ya, 9 * CW, H, 'the device\'s index', 'nine bits', 'blk')

    # two confirms for the same device and sender, as the read waits at step 13
    y3 = ya + H + 46
    f.group(MX, y3, W - 2 * MX, 'two confirms come back', 'the read is at step 13 now')
    yc = y3 + 22
    f.block(MX, yc, 160, H, '0x%04x' % (TAG - 1), 'slot 5, kind 2', 'gap', center=True)
    f.text(MX + 176, yc + H / 2.0 + 4, 'step 12: an earlier step\'s, late; ignored', 'f-sub')
    yc2 = yc + H + 12
    f.block(MX, yc2, 160, H, '0x%04x' % TAG, 'slot 5, kind 2', 'amb', center=True)
    f.text(MX + 176, yc2 + H / 2.0 + 4, 'step 13: the step it waits on; taken', 'f-sub')

    yr = yc2 + H + 40
    m = motion.Motion(f, 'aps-tag', period=12)
    m.still(motion.text(MX, yr, 'net never reads it: it gives the stack a tag of its own and gives this one back',
                        'f-sub'))
    says = ['the slot: the device at index 4, found at once', 'the kind: the item read waits on it',
            'the step: compared with the read\'s current one']
    t = 0.4
    for (x, w, name, sub), words in zip(pos, says):
        m.at(t, t + 1.8, svgOf(lambda g, x=x, w=w, n=name, s=sub: g.block(x, yf, w, H, n, s, 'amb')))
        m.at(t, t + 1.8, m.text(MX, yr, words, 'f-sub'), 0)
        t += 1.8
    t += 0.4
    m.at(t, t + 2.0, motion.rect(MX - 4, yc - 4, 168, H + 8, 'f-now', rx=3) +
         svgOf(lambda g: g.block(MX, yc, 160, H, '0x%04x' % (TAG - 1), 'slot 5, kind 2', 'gap', center=True)))
    m.at(t, t + 2.0, m.text(MX, yr, 'a confirm of step 12 arrives after the read moved on: ignored', 'f-sub'), 0)
    t += 2.2
    m.at(t, t + 2.4, motion.rect(MX - 4, yc2 - 4, 168, H + 8, 'f-now', rx=3) +
         svgOf(lambda g: g.block(MX, yc2, 160, H, '0x%04x' % TAG, 'slot 5, kind 2', 'amb', center=True)))
    m.at(t, t + 2.4, m.text(MX, yr, 'the confirm of step 13: the read goes on', 'f-sub'), 0)

    ly = f.legend(yr + 36, [('blk', 'a field, a bit'), ('tag', 'a marker, no device'), ('amb', 'the confirm taken'),
                            ('gap', 'a confirm ignored')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-tag', build, paths=PATHS, symbols=SYMBOLS))
