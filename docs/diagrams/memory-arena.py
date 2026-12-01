#!/usr/bin/env python3
"""An arena's life: a mark, memory taken front to back, one rewind gives it all back; played
through three script runs in the device layer's scratch arena, the last of which runs out.

    python3 diagrams/memory-arena.py          # images/memory-arena.png
Brief: memory-arena.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/base/arena.h', 'src/base/arena.c', 'src/device/device.h', 'src/device/device_parse.c']
SYMBOLS = ['Arena_Mark', 'Arena_Alloc', 'Arena_Rewind', 'DEVICE_SCRATCH_BYTES']

BX = MX + 150
BW = W - MX - BX
BH = 40


def scratchBytes():
    with open(os.path.join(figure.ROOT, 'src/device/device.h')) as f:
        m = re.search(r'#define DEVICE_SCRATCH_BYTES \((\d+) \* 1024\)', f.read())
    if not m:
        raise SystemExit('memory-arena: DEVICE_SCRATCH_BYTES is no longer (n * 1024)')
    return int(m.group(1)) * 1024


def build():
    size = scratchBytes()
    f = figure.Fig(W, 560, 'AN ARENA',
                   'work takes a mark, takes memory front to back, and gives it all back with one rewind')
    top = f.top + 34
    f.text(MX, top - 10, 'the device layer\'s scratch arena, %d KiB, which every script run borrows' % (size // 1024), 'f-sub')
    stages = [('a mark', 'Arena_Mark: where the run begins', []),
              ('a run', 'Arena_Alloc: taken front to back, never freed one by one', [(0.18, 'tokens'), (0.22, 'values'), (0.12, 'strings')]),
              ('a rewind', 'Arena_Rewind: all of it back at once', [])]
    ys = [top + 26 + i * (BH + 48) for i in range(3)]
    for (name, sub, parts), y in zip(stages, ys):
        f.text(MX, y + 16, name, 'f-msg')
        f.text(MX, y + 32, sub.split(':')[0], 'f-axl')
        f.rect(BX, y, BW, BH, 'f-gap')
        x = BX
        for frac, word in parts:
            w = frac * BW
            f.block(x, y, w, BH, word, None, 'amb', center=True)
            x += w
        f.line([(BX, y - 6), (BX, y + BH + 6)], 'f-br')
        f.text(BX + 4, y - 9, 'mark', 'f-bit')
        f.fits(sub.split(': ')[1], 'f-sub', BW - S3, 'its line')
        f.text(BX + S2, y + BH + 16, sub.split(': ')[1], 'f-sub')

    oy = ys[2] + BH + 44
    f.text(MX, oy, 'too much', 'f-msg')
    f.text(MX, oy + 16, 'Arena_Alloc', 'f-axl')
    f.rect(BX, oy - 16, BW, BH, 'f-gap')
    f.block(BX, oy - 16, BW * 0.9, BH, 'a run that asks for more than is left', None, 'amb', center=True)
    f.rect(BX + BW * 0.9, oy - 16, BW * 0.1 - 1, BH, 'f-fail')
    f.text(BX + S2, oy + BH, 'it gets 0 and the refusal is counted; the run stops with an error, and the rewind still '
           'gives it all back', 'f-sub')

    # on the site: three runs, the bar filling and rewinding; the third runs out
    m = motion.Motion(f, 'memory-arena', period=12)
    my = ys[1]
    runs = [[0.18, 0.22, 0.12], [0.30, 0.16], [0.35, 0.40, 0.25]]
    t = 0.4
    for k, run in enumerate(runs):
        x = BX
        total = 0
        for j, frac in enumerate(run):
            w = min(frac, 1.0 - total) * BW
            last = total + frac > 1.0
            body = motion.rect(x, my, w, BH, 'f-fail' if last else 'f-now')
            m.at(t + 0.5 * (j + 1), t + 0.5 * len(run) + 1.0, body)
            x += w
            total += frac
            if last:
                break
        m.at(t, t + 0.5 * len(run) + 1.0, motion.rect(BX - 3, my - 3, BW + 6, BH + 6, 'f-alt'))
        t += 0.5 * len(run) + 1.6

    ly = f.legend(oy + BH + 30, [('amb', 'taken by the run'), ('gap', 'free'), ('fail', 'not there: refused'),
                                 ('br', 'the mark')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('memory-arena', build, paths=PATHS, symbols=SYMBOLS))
