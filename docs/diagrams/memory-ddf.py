#!/usr/bin/env python3
"""The DDF arena only grows: the generic items at start-up, then each DDF the first time a device
asks for it, kept until the stop; one that does not fit is rewound and left out.

    python3 diagrams/memory-ddf.py          # images/memory-ddf.png
Brief: memory-ddf.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/app/main.c', 'src/base/dc_sizes_64mb.h', 'src/ddf/ddf_load.h', 'src/ddf/ddf_compile.c']
SYMBOLS = ['MAIN_DDF_ARENA_BYTES', 'DdfLoad_Device', 'DDF_LOAD_COMPILED', 'DDF_LOAD_FULL', 'Arena_Rewind']

BX = MX
BW = W - 2 * MX
BH = 46
# (label, sub, fraction of the bar: not to scale)
STEPS = [('generic items', 'at start-up', 0.20), ('DDF of a plug', 'its first device', 0.17),
         ('DDF of a switch', 'its first device', 0.13), ('DDF of a light', 'its first device', 0.19)]


def arenaMiB():
    with open(os.path.join(figure.ROOT, 'src/base/dc_sizes_64mb.h')) as f:
        m = re.search(r'#define DC_SIZES_DDF_ARENA_BYTES \((\d+)u \* 1024 \* 1024\)', f.read())
    if not m:
        raise SystemExit('memory-ddf: DC_SIZES_DDF_ARENA_BYTES is no longer (n * 1024 * 1024)')
    return int(m.group(1))


def build():
    f = figure.Fig(W, 520, 'THE DDF ARENA',
                   'it only grows: each DDF compiled once, the first time a device asks for it, and kept until the stop')
    top = f.top + 40
    f.text(MX, top - 14, 'MAIN_DDF_ARENA_BYTES, %d MiB; the parts not to scale' % arenaMiB(), 'f-sub')
    xs = []
    x = BX
    f.rect(BX, top, BW, BH, 'f-gap')
    for name, sub, frac in STEPS:
        w = frac * BW
        f.fits(name, 'f-aid', w - 8, 'its part')
        f.fits(sub, 'f-asub', w - 8, 'its part')
        xs.append((x, w))
        x += w
    used = x
    f.text(BX + BW - S3, top + BH / 2.0 + 4, 'free', 'f-sub', 'end')

    # one that does not fit
    fy = top + BH + 60
    f.text(MX, fy - 12, 'a DDF that does not fit: DDF_LOAD_FULL', 'f-msg')
    x = BX
    for (px, w) in xs:
        f.rect(px, fy, w, BH, 'f-blk')
    f.rect(used, fy, BX + BW - used, BH, 'f-gap')
    f.rect(used, fy, BX + BW - used, BH, 'f-fail')
    f.text(used + S3, fy + BH / 2.0 - 3, 'its compile runs out of room', 'f-id')
    f.text(used + S3, fy + BH / 2.0 + 13, 'rewound to its mark, the DDF left out', 'f-sub')
    f.text(MX, fy + BH + 22, 'Its refusal is kept, so it is not tried again in this run; a device that asks for a DDF '
           'already there takes it as it is.', 'f-sub')

    m = motion.Motion(f, 'memory-ddf', period=10)

    def part(i):
        (name, sub, frac), (px, w) = STEPS[i], xs[i]
        return (motion.rect(px, top, w, BH, 'f-amb') + motion.text(px + w / 2.0, top + BH / 2.0 - 3, name, 'f-aid', 'middle') +
                motion.text(px + w / 2.0, top + BH / 2.0 + 13, sub, 'f-asub', 'middle'))

    m.still(''.join(part(i) for i in range(len(STEPS))))
    t = 0.4
    for i, ((name, sub, frac), (px, w)) in enumerate(zip(STEPS, xs)):
        m.at(t, 9.6, part(i))
        t += 1.3
    # the one that does not fit grows into the free part, then is rewound
    rest = BX + BW - used
    for k in range(4):
        m.at(t + 0.35 * k, t + 1.6, motion.rect(used, fy, rest * (k + 1) / 4.0, BH, 'f-now'))
    m.at(t + 1.6, 9.6, motion.rect(used - 3, fy - 3, rest + 6, BH + 6, 'f-alt'))

    ly = f.legend(fy + BH + 52, [('amb', 'compiled, kept until the stop'), ('gap', 'free'),
                                 ('fail', 'no room: rewound, left out')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('memory-ddf', build, paths=PATHS, symbols=SYMBOLS))
