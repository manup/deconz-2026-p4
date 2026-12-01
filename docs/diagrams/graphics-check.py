#!/usr/bin/env python3
"""A graphic file checked as its octets come: each field gathered in turn, the chunk's head saying
what comes next, and where each verdict is given.

    python3 diagrams/graphics-check.py          # images/graphics-check.png
Brief: graphics-check.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
H = 44

PATHS = ['src/graphics/graphics_check.c', 'src/graphics/graphics_check.h', 'webapp/js/grph.js']
SYMBOLS = ['GraphicsCheck_Feed', 'GraphicsCheck_Finish', 'STEP_RIFF', 'STEP_CHUNK', 'STEP_HEAD', 'STEP_TEXT_COUNT',
           'STEP_TEXT_LENGTH', 'STEP_TEXT', 'STEP_PAD', 'STEP_RECORDS', 'STEP_SKIP', 'STEP_END',
           'GRAPHICS_CHECK_NOT_GRPH', 'GRAPHICS_CHECK_SIZE', 'GRAPHICS_CHECK_HEAD', 'GRAPHICS_CHECK_TWICE',
           'GRAPHICS_CHECK_RECORDS', 'GRAPHICS_CHECK_TEXTS', 'GRAPHICS_CHECK_GOOD']

# (name, sub, width, kind, offset)
ROW1 = [('RIFF', None, 66, 'blk', '0'), ('102', 'size', 62, 'blk', '4'), ('GRPH', 'form', 66, 'blk', '8'),
        ('HEAD', None, 66, 'blk', '12'), ('4', 'size', 52, 'blk', '16'), ('0 · 0', 'version, flags', 112, 'blk', '20'),
        ('STRS', None, 66, 'blk', '24'), ('13', 'size', 52, 'blk', '28'), ('1', 'texts', 56, 'blk', '32'),
        ('7', 'length', 60, 'blk', '36'), ('kitchen', 'its octets', 96, 'gap', '38'), ('·', 'pad', 48, 'gap', '45')]
ROW2 = [('PNTS', None, 66, 'blk', '46'), ('40', 'size', 52, 'blk', '50'), ('2', 'records', 66, 'blk', '54'),
        ('16', 'record size', 88, 'blk', '58'), ('2 × 16 octets', 'the records', 176, 'gap', '62'),
        ('XTRA', 'not known', 88, 'blk', '94'), ('8', 'size', 52, 'blk', '98'),
        ('8 octets', 'its body', 120, 'gap', '102'), ('', None, 0, 'blk', '110')]

# the steps in turn: (row, first field, last field, step, what it checks)
STEPS = [
    (1, 0, 2, 'STEP_RIFF', 'RIFF, GRPH: the file ends at the size + 8, 110'),
    (1, 3, 4, 'STEP_CHUNK', 'a chunk\'s head: HEAD first, its size inside the file'),
    (1, 5, 5, 'STEP_HEAD', 'version 0, a version known; the rest of HEAD skipped'),
    (1, 6, 7, 'STEP_CHUNK', 'STRS once, size 13: odd, so a pad octet comes after it'),
    (1, 8, 8, 'STEP_TEXT_COUNT', 'one text to walk'),
    (1, 9, 9, 'STEP_TEXT_LENGTH', '7 octets, no more than STRS has left'),
    (1, 10, 10, 'STEP_TEXT', 'skipped: a text\'s UTF-8 is the renderer\'s'),
    (1, 11, 11, 'STEP_PAD', 'the pad octet: STRS filled exactly'),
    (2, 0, 1, 'STEP_CHUNK', 'PNTS, a chunk of records'),
    (2, 2, 3, 'STEP_RECORDS', '16 is PNTS\'s size at least, and 8 + 2 × 16 is 40'),
    (2, 4, 4, 'STEP_SKIP', 'the records skipped: their fields are the renderer\'s'),
    (2, 5, 6, 'STEP_CHUNK', 'XTRA: a tag not known'),
    (2, 7, 7, 'STEP_SKIP', 'skipped whole'),
    (2, 8, 8, 'STEP_END', '110 octets fed, the RIFF\'s end: GOOD, and the SHA-1 taken beside'),
]


def hot(field, at, y):
    """A field lit: its block in amber, its words on it."""
    name, sub = field[0], field[1]
    x, w = at
    out = motion.rect(x, y, w, H, 'f-now', rx=2)
    if sub:
        out += motion.text(x + w / 2.0, y + H / 2.0 - 3, name, 'f-aid', 'middle')
        out += motion.text(x + w / 2.0, y + H / 2.0 + 13, sub, 'f-asub', 'middle')
    else:
        out += motion.text(x + w / 2.0, y + H / 2.0 + 4.5, name, 'f-aid', 'middle')
    return out


def build():
    f = figure.Fig(W, 600, 'A FILE CHECKED AS IT COMES',
                   'each field gathered in turn, nothing of the file kept; a chunk\'s head says what comes next '
                   '(not to scale)')
    x0 = MX
    y1 = f.top + 28
    y2 = y1 + H + 92

    def lay(row, y):
        xs, cx = [], x0
        for name, sub, w, kind, off in row:
            xs.append((cx, w))
            if w:
                f.block(cx, y, w, H, name, sub, kind, center=True)
            f.text(cx + 2, y - 4, off, 'f-bit')
            cx += w
        return xs

    xs1 = lay(ROW1, y1)
    xs2 = lay(ROW2, y2)

    # each part of the file and the verdicts given while it is read
    def part(xs, a, b, y, name, verdicts):
        x_a, x_b = xs[a][0], xs[b][0] + xs[b][1]
        f.hbracket(x_a + 2, x_b - 2, y + H + 6, None, below=True)
        f.text(x_a + 4, y + H + 28, name, 'f-lab')
        if verdicts:
            f.fits(verdicts, 'f-err', x_b - x_a - 6, 'the verdicts of %s' % name)
            f.text(x_a + 4, y + H + 44, verdicts, 'f-err')

    part(xs1, 0, 2, y1, 'the RIFF', 'NOT_GRPH · SIZE')
    part(xs1, 3, 5, y1, 'HEAD', 'HEAD · TWICE · SIZE')
    part(xs1, 6, 11, y1, 'STRS: the texts', 'TEXTS · TWICE · SIZE')
    part(xs2, 0, 4, y2, 'PNTS: records', 'RECORDS · TWICE · SIZE')
    part(xs2, 5, 7, y2, 'not known: skipped', 'TWICE · SIZE')

    # the readout
    ry = y2 + H + 84
    f.group(MX, ry, W - 2 * MX, 'step', 'what the next octets are, as GraphicsCheck_Feed gathers them')
    m = motion.Motion(f, 'graphics-check', period=18)
    m.still(motion.text(MX, ry + 30, 'STEP_RIFF, STEP_CHUNK, then the chunk\'s own steps, … STEP_END', 'f-msg'))
    m.still(motion.text(MX, ry + 48, 'a verdict other than GOING ends the check at the octet that broke the '
                        'format', 'f-sub'))
    t, dt = 0.4, 1.2
    for row, a, b, step, words in STEPS:
        xs, y = (xs1, y1) if row == 1 else (xs2, y2)
        x_a = xs[a][0]
        x_b = xs[b][0] + xs[b][1]
        if x_b - x_a < 6:
            lit = motion.rect(x_a - 3, y - 6, 6, H + 12, 'f-now', rx=1)
        else:
            lit = ''.join(hot((ROW1 if row == 1 else ROW2)[k], xs[k], y) for k in range(a, b + 1))
        m.at(t, t + dt, lit)
        m.at(t, t + dt, m.text(MX, ry + 30, step, 'f-msg'), 0)
        m.at(t, t + dt, m.text(MX, ry + 48, words, 'f-sub'), 0)
        t += dt

    ly = f.legend(ry + 84, [('blk', 'a field the check gathers'), ('gap', 'octets it skips')])
    f.text(W - MX, ly, 'GRAPHICS_CHECK_… under each part: the verdicts given there', 'f-sub', 'end')
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('graphics-check', build, paths=PATHS, symbols=SYMBOLS))
