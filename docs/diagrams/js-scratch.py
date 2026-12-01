#!/usr/bin/env python3
"""A run's memory: made in the caller's scratch arena between its mark and its rewind; nothing survives.

    python3 diagrams/js-scratch.py          # images/js-scratch.png
Brief: js-scratch.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/js/js_run.h', 'src/device/device_parse.c', 'src/device/device.h']
SYMBOLS = ['Arena_Mark', 'Arena_Rewind', 'Js_Run', 'DEVICE_SCRATCH_BYTES', 'JsProgram']

SH = 48
ALLOC = [('globals', 'its variables', 150), ('"21.5"', 'a string it made', 150),
         ('an object', 'it made', 130), ('result', 'what Js_Run gives', 150)]


def block(x, y, w, h, name, sub, kind='blk'):
    box, tn, ts = figure.KIND[kind]
    return (motion.rect(x, y, w, h, box) + motion.text(x + 12, y + h / 2.0 - 3, name, tn) +
            motion.text(x + 12, y + h / 2.0 + 13, sub, ts))


def build():
    f = figure.Fig(W, 560, 'A RUN\'S MEMORY',
                   'all a run makes is in the caller\'s scratch arena, and gone at its rewind: the result too '
                   '(not to scale)')
    # the program, in the DDF arena
    py = f.top + 30
    f.text(W - MX, py - 10, 'THE DDF ARENA', 'f-cap', 'end')
    f.block(MX + 160, py, 330, SH, 'JsProgram', 'its tree and strings, kept with the DDF', 'amb')
    f.rect(MX, py, 150, SH, 'f-gap')
    f.rect(MX + 500, py, W - 2 * MX - 500, SH, 'f-gap')

    sy = py + SH + 90
    f.text(W - MX, sy - 10, 'THE SCRATCH ARENA, DEVICE_SCRATCH_BYTES', 'f-cap', 'end')
    f.rect(MX, sy, W - 2 * MX, SH, 'f-gap')
    f.rect(MX, sy, 120, SH, 'f-blk')
    f.text(MX + 12, sy + SH / 2.0 + 4, 'before', 'f-sub')
    mx = MX + 120
    xs = []
    x = mx
    for name, sub, w in ALLOC:
        f.fits(name, 'f-id', w - 24, 'its block')
        f.fits(sub, 'f-sub', w - 24, 'its block')
        xs.append(x)
        x += w
    end = x
    # the mark and the rewind
    f.line([(mx, sy - 6), (mx, sy + SH + 6)], 'f-out')
    f.text(mx, sy + SH + 20, 'Arena_Mark', 'f-msg', 'middle')
    f.arrow([(end, sy + SH + 34), (mx + 2, sy + SH + 34)])
    f.text(end + 8, sy + SH + 38, 'Arena_Rewind, once the caller has what it needs', 'f-sub')
    # a string of the run can be the program's own
    sx = xs[0] + 60
    f.arrow([(sx, sy - 2), (sx, py + SH + 30), (MX + 360, py + SH + 30), (MX + 360, py + SH + 2)])
    f.text(MX + 368, py + SH + 22, 'a name, a constant string: pointed at, not copied', 'f-sub')

    ry = sy + SH + 74
    f.group(MX, ry, W - 2 * MX, 'one run', 'Js_Run(program, host, scratch)')
    jx, jy = MX, ry + 34
    m = motion.Motion(f, 'js-scratch', period=12)
    m.still(''.join(block(xx, sy, w, SH, name, sub) for (name, sub, w), xx in zip(ALLOC, xs)))
    still1 = 'a caller that needs the result or the error message later copies it out before the rewind'
    still2 = 'the program must outlive every run, since a run\'s strings may point into it'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))

    def say(t0, t1, mono, words):
        m.at(t0, t1, m.text(jx, jy, mono, 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    say(0, 1.2, 'Arena_Mark', 'the caller marks the scratch arena')
    m.at(0, 1.2, motion.rect(mx - 2, sy - 6, 4, SH + 12, 'f-now', rx=0))
    t = 1.2
    words = ['the script\'s own variables', 'a string the run made', 'an object the run made',
             'the completion value, in the arena too']
    for i, ((name, sub, w), xx) in enumerate(zip(ALLOC, xs)):
        m.at(t, 9.0, block(xx, sy, w, SH, name, sub), 0.2)
        say(t, t + 1.4, 'Js_Run · %s' % name, words[i])
        t += 1.4
    m.at(t, 9.0, motion.rect(xs[3], sy, ALLOC[3][2], SH, 'f-now') +
         motion.text(xs[3] + 12, sy + SH / 2.0 - 3, 'result', 'f-aid') +
         motion.text(xs[3] + 12, sy + SH / 2.0 + 13, 'read by the caller', 'f-asub'))
    say(t, 9.0, 'the caller reads the result', 'and copies out what it keeps: an item\'s value, a payload')
    m.travel([(end, sy + SH + 34), (mx + 2, sy + SH + 34)], 9.0, 9.6)
    say(9.6, 12.0, 'Arena_Rewind', 'the arena as it was: nothing of the run is left')

    m.end()
    f.h = jy + 20 + S4 + 8
    return f


if __name__ == '__main__':
    sys.exit(figure.main('js-scratch', build, paths=PATHS, symbols=SYMBOLS))
