#!/usr/bin/env python3
"""The four body slots over three seconds: each request lends one until its handler answers; a
fifth finds none and waits for the first let go; a slow handler's request is answered 504 but
keeps its slot.

    python3 diagrams/http-slots.py          # images/http-slots.png
Brief: http-slots.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
X0, PX = 190, 260          # time 0, a second
LH, LG = 34, 20            # a lane's height, the gap

PATHS = ['src/http/http_actor.c', 'src/http/http_actor.h']
SYMBOLS = ['HTTP_ACTOR_SLOT_COUNT', 'HTTP_ACTOR_ANSWER_MS', 'HTTP_ACTOR_WAIT_MS', 'HTTP_SLOT_FREE', 'HTTP_SLOT_LENT',
           'httpLendSlot', 'httpServeWaiting']

# (slot, from s, to s, name, kind): a request lending a slot
BARS = [(0, 0.10, 0.35, 'a', 'blk'), (1, 0.20, 2.20, 'b', 'blk'), (1, 2.20, 2.90, 'b', 'amb'),
        (0, 0.45, 0.70, 'c', 'blk'), (0, 1.00, 1.60, 'd', 'blk'), (2, 1.02, 1.45, 'e', 'blk'),
        (3, 1.05, 1.50, 'f', 'blk'), (2, 1.47, 1.77, 'h', 'blk')]
WAIT = (1.10, 1.45)        # h, every slot lent: waiting for e's


def X(t):
    return X0 + t * PX


def build():
    f = figure.Fig(W, 480, 'FOUR BODY SLOTS',
                   'a request lends one until its handler answers, however late; with none free, it waits')
    top = f.top + 30
    ys = [top + i * (LH + LG) for i in range(4)]
    for i, y in enumerate(ys):
        f.text(MX, y + LH / 2.0 + 4, 'slot %d' % i, 'f-lab')
        f.line([(X0 - 10, y + LH / 2.0), (X(3.2), y + LH / 2.0)], 'f-rule')
    yc = ys[-1] + LH + 34                       # the clients' lane: what they were answered
    f.text(MX, yc + 4, 'clients', 'f-lab')
    f.line([(X0 - 10, yc), (X(3.2), yc)], 'f-rule')
    ya = yc + 44
    f.line([(X0 - 10, ya), (X(3.2), ya)], 'f-rule')
    for k in range(4):
        f.line([(X(k), ya), (X(k), ya + 5)], 'f-tickm')
        f.text(X(k), ya + 18, '%d s' % k, 'f-axl', 'middle')

    bars = []
    for slot, t0, t1, name, kind in BARS:
        y = ys[slot] + 4
        if kind == 'amb':
            # lent while its client already has its answer: amber in the still, lit while it lasts
            f.raw(motion.rect(X(t0), y, X(t1) - X(t0), LH - 8, 'f-gap', rx=2) +
                  motion.text(X(t0) + 6, y + LH / 2.0, 'lent still', 'f-sub'))
            slow = (t0, t1, motion.rect(X(t0), y, X(t1) - X(t0), LH - 8, 'f-amb', rx=2) +
                    motion.text(X(t0) + 6, y + LH / 2.0, 'lent still', 'f-asub'))
            continue
        svg = motion.rect(X(t0), y, X(t1) - X(t0), LH - 8, 'f-blk', rx=2)
        svg += motion.text(X(t0) + 6, y + LH / 2.0, name, 'f-num')
        f.raw(svg)
        bars.append((t0, svg))
    f.fits('the late answer frees it', 'f-sub', X(2.90) - X(2.20), 'the note under the slot lent still')
    f.text(X(2.90), ys[1] + LH + 12, 'the late answer frees it', 'f-sub', 'end')

    # the clients' answers
    marks = []

    def answer(t, words, cls='f-num', anchor='middle'):
        f.raw('<path class="f-br" d="M%g %g V%g"/>' % (X(t), yc - 6, yc + 6))
        svg = motion.text(X(t), yc - 10, words, cls, anchor)
        f.raw(svg)
        w = figure.textW(words, 'f-err') + 10
        marks.append((t, motion.rect(X(t) - w / 2.0, yc - 24, w, 19, 'f-now', rx=2) +
                      motion.text(X(t), yc - 10, words, 'f-aid', anchor), 0.8))

    # h finds every slot lent and waits for the first let go
    w0, w1 = X(WAIT[0]), X(WAIT[1])
    f.raw(motion.rect(w0, yc - 9, w1 - w0, 18, 'f-gap', rx=2) + motion.text(w0 + 6, yc + 4, 'h waits', 'f-sub'))
    marks.append((WAIT[0], motion.rect(w0, yc - 9, w1 - w0, 18, 'f-now', rx=2) +
                  motion.text(w0 + 6, yc + 4, 'h waits', 'f-aid'), WAIT[1] - WAIT[0]))
    f.text((w0 + w1) / 2.0, yc + 26, 'h: every slot lent; it takes e\'s', 'f-sub', 'middle')
    answer(2.20, '504', 'f-err')
    f.text(X(2.20), yc + 26, 'b: no answer in 2 s', 'f-sub', 'middle')

    m = motion.Motion(f, 'http-slots', period=5.4)
    m.still(slow[2])
    m.at(0.3 + slow[0], 0.3 + slow[1], slow[2])
    head = '<path d="M0 %g V%g" style="stroke: var(--amber); stroke-width: 2"/>' % (top - 8, ya)
    m.travel([(X(0), 0), (X(3.2), 0)], 0.3, 3.5, head)
    m.at(3.5, 5.0, '<g transform="translate(%g 0)">%s</g>' % (X(3.2), head))
    for t, svg in bars:
        m.at(0.3 + t, 0.3 + t + 0.5, svg.replace('f-blk', 'f-now').replace('f-num', 'f-aid'))
    for t, svg, d in marks:
        m.at(0.3 + t, 0.3 + t + d, svg)

    ly = f.legend(ya + 50, [('blk', 'a request at its handler: its slot lent'),
                            ('gap', 'waiting for a slot, 2 s at most, then 503'),
                            ('amb', 'answered 504, the slot still the handler\'s')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('http-slots', build, paths=PATHS, symbols=SYMBOLS))
