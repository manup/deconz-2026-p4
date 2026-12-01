#!/usr/bin/env python3
"""An upload's way into the library: allowed before a byte is written, written to a part file,
checked once all is there, and renamed into place or removed.

    python3 diagrams/graphics-upload.py          # images/graphics-upload.png
Brief: graphics-upload.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072
SW, SG = 172, 41          # a station's width, the gap between two
BH = 60

PATHS = ['src/graphics/graphics_files.c', 'src/graphics/graphics_files.h', 'src/rest/rest_graphics_api.c',
         'src/http/http_actor.c']
SYMBOLS = ['GraphicsFiles_Take', 'GraphicsFiles_Put', 'GRAPHICS_PIECE', 'GRAPHICS_FILE_BYTES_MAX',
           'GRAPHICS_UPLOADS_BYTES_MAX', 'GRAPHICS_FILES_MAX', 'HTTP_MSG_TAKE']


def build():
    f = figure.Fig(W, 520, 'AN UPLOAD',
                   'allowed before a byte is written, checked once every byte is there; only a good file '
                   'takes its place')
    xs = [MX + i * (SW + SG) for i in range(5)]
    y = f.top + 44
    where = ['a client', 'core thread', 'io thread', 'core thread', 'on disk']
    for x, w in zip(xs, where):
        f.text(x, y - 12, w, 'f-cap')
    f.block(xs[0], y, SW, BH, 'PUT', '…/graphics/plan/house', 'tag')
    f.block(xs[1], y, SW, BH, 'Take', 'name, length, the total')
    f.block(xs[2], y, SW, BH, 'in-<tag>.part', 'the body as it comes')
    f.block(xs[3], y, SW, BH, 'Put', 'read back, checked')
    f.block(xs[4], y, SW, BH, 'plan/house.grph', 'renamed into place')
    ym = y + BH / 2.0
    runs = []
    for i in range(4):
        pts = [(xs[i] + SW + 2, ym), (xs[i + 1] - 2, ym)]
        f.arrow(pts)
        runs.append(pts)
    f.text(xs[1] + SW + S2, ym - 8, 'taken', 'f-sub')
    f.text(xs[2] + SW + S2, ym - 8, 'all in', 'f-sub')
    f.text(xs[3] + SW + S2, ym - 8, 'good', 'f-sub')

    # the refusals: past 1 MiB at the http actor, at Take before a byte is written, at Put once all is
    yr = y + BH + 56
    refusals = [(0, '413', 'past 1 MiB: the http actor', 'refuses it before Take'),
                (1, '400 · 507', 'a bad name, or the uploads', 'full: nothing written'),
                (3, '400', "the check's verdict, or not", 'the length taken: removed')]
    down = {}
    for i, codes, l1, l2 in refusals:
        x = xs[i] + SW / 2.0
        pts = [(x, y + BH + 2), (x, yr - 2)]
        f.arrow(pts)
        down[i] = pts
        f.rect(xs[i], yr, SW, 52, 'f-fail', rx=2)
        f.text(xs[i] + 12, yr + 18, codes, 'f-err')
        f.text(xs[i] + 12, yr + 33, l1, 'f-sub')
        f.text(xs[i] + 12, yr + 46, l2, 'f-sub')
        f.fits(l1, 'f-sub', SW - 20, 'the refusal')
        f.fits(l2, 'f-sub', SW - 20, 'the refusal')

    # the event once in place
    xe = xs[4] + SW / 2.0
    pts_e = [(xe, y + BH + 2), (xe, yr - 2)]
    f.arrow(pts_e)
    f.block(xs[4], yr, SW, 52, 'an event', 'added, or changed: its hash')

    # the caption
    cy = yr + 52 + 40
    f.group(MX, cy, W - 2 * MX, 'step', 'played on the site: a good file, one the check refuses, one too long')
    m = motion.Motion(f, 'graphics-upload', period=18)
    m.still(motion.rect(xs[4], y, SW, BH, 'f-amb') + motion.text(xs[4] + 12, ym - 3, 'plan/house.grph', 'f-aid') +
            motion.text(xs[4] + 12, ym + 13, 'renamed into place', 'f-asub'))
    m.still(motion.text(MX, cy + 30, 'Take, the part file, Put, renamed; the index and its event follow', 'f-msg'))
    m.still(motion.text(MX, cy + 48, 'the part file is in the same tree as its place, so the rename is one step',
                        'f-sub'))

    def say(t0, t1, head, words):
        m.at(t0, t1, m.text(MX, cy + 30, head, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, cy + 48, words, 'f-sub'), 0)

    def go(pts, t0, t1, hold=0.5):
        m.at(t0, t1 + hold, motion.hotEdge(pts))
        m.travel(pts, t0, t1)

    def lit(i, t0, t1, kind='f-now'):
        m.at(t0, t1, motion.rect(xs[i] - 2, y - 2, SW + 4, BH + 4, kind, rx=3) +
             motion.text(xs[i] + 12, ym - 3, ['PUT', 'Take', 'in-<tag>.part', 'Put', 'plan/house.grph'][i], 'f-aid') +
             motion.text(xs[i] + 12, ym + 13, ['…/graphics/plan/house', 'name, length, the total',
                                               'the body as it comes', 'read back, checked',
                                               'renamed into place'][i], 'f-asub'))

    def litfail(i, t0, t1):
        _, codes, l1, l2 = [r for r in refusals if r[0] == i][0]
        m.at(t0, t1, motion.rect(xs[i] - 3, yr - 3, SW + 6, 58, 'f-now', rx=3) +
             motion.text(xs[i] + 12, yr + 18, codes, 'f-aid') + motion.text(xs[i] + 12, yr + 33, l1, 'f-asub') +
             motion.text(xs[i] + 12, yr + 46, l2, 'f-asub'))

    # a good file
    say(0.2, 1.6, 'PUT, 2 KiB', 'its head held, its body not read yet')
    go(runs[0], 0.4, 1.0)
    lit(1, 1.0, 2.6)
    say(1.6, 2.6, 'Take', 'the name\'s form, room in 32 MiB and 256 files: taken, its part file named')
    go(runs[1], 2.6, 3.2)
    lit(2, 3.2, 4.6)
    say(2.6, 4.6, 'the part file', 'the http actor writes the body to it as it comes, then syncs it')
    go(runs[2], 4.6, 5.2)
    lit(3, 5.2, 6.6)
    say(4.6, 6.6, 'Put', 'read back 4096 octets at a time and checked: GOOD, its SHA-1 taken')
    go(runs[3], 6.6, 7.2)
    lit(4, 7.2, 9.0)
    go(pts_e, 7.6, 8.2)
    say(6.6, 9.0, 'in place', 'renamed over any upload of its name; "added", or "changed", to the sockets that asked')

    # one the check refuses
    say(9.4, 12.0, 'PUT, a file with HEAD second', 'taken and written as before, then checked')
    go(runs[0], 9.6, 10.0)
    go(runs[1], 10.2, 10.6)
    go(runs[2], 10.8, 11.2)
    lit(3, 11.2, 12.0)
    go(down[3], 11.6, 12.0)
    litfail(3, 12.0, 13.0)
    say(12.0, 13.0, '400: HEAD not first', 'the part file removed, the library as it was')

    # one too long
    say(13.4, 14.4, 'PUT, 1.5 MiB', 'its length past the site\'s most for a body to a file')
    lit(0, 13.4, 14.4)
    go(down[0], 14.0, 14.4)
    litfail(0, 14.4, 17.4)
    say(14.4, 17.4, '413', 'at once: the answer sent, what of the body comes read and dropped for 2 s at most')

    ly = f.legend(cy + 84, [('tag', 'the client'), ('blk', 'a step'), ('amb', 'the file in its place'),
                            ('fail', 'refused')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('graphics-upload', build, paths=PATHS, symbols=SYMBOLS))
