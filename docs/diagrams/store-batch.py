#!/usr/bin/env python3
"""The store's batch: the jobs that arrived together run in one transaction, a savepoint each;
every answer goes out after the commit.

    python3 diagrams/store-batch.py          # images/store-batch.png
Brief: store-batch.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/store/store.c', 'src/store/store.h']
SYMBOLS = ['STORE_M_JOB', 'STORE_M_JOB_DONE', 'Store_Submit', 'DC_ERR_IO']

BH = 48
JOBS = [('model', 'a device\'s save', True), ('network 0', 'its state', False), ('rest', 'a new API key', True)]


def build():
    f = figure.Fig(W, 600, "THE STORE'S BATCH",
                   'the jobs that came together share one transaction, each in a savepoint; '
                   'the answers go out after the commit')
    top = f.top + 24
    n = len(JOBS)
    ys = [top + 44 + i * (BH + 14) for i in range(n)]

    # who lent the jobs
    qx, qw = MX, 170
    f.group(qx, top, qw, 'STORE_M_JOB', 'lent, in order')
    for (who, what, ok), y in zip(JOBS, ys):
        f.block(qx, y, qw, BH, who, what, 'tag')

    # the batch, in the store thread
    bx = qx + qw + 60
    bw = 470
    by0 = top - 16
    by1 = ys[-1] + BH + 56
    f.band(bx, by0, bw, by1 - by0, 'STORE THREAD ' + figure.D + ' ONE WAKE')
    f.text(bx + S3, top + 34, 'BEGIN IMMEDIATE', 'f-msg')
    sx = bx + S3
    sw = bw - 2 * S3
    ins = []
    for (who, what, ok), y in zip(JOBS, ys):
        if ok:
            f.block(sx, y, sw, BH, 'SAVEPOINT job', 'its writes, then RELEASE job')
        else:
            f.rect(sx, y, sw, BH, 'f-fail')
            f.text(sx + S3, y + BH / 2.0 - 3, 'SAVEPOINT job', 'f-id')
            f.text(sx + S3, y + BH / 2.0 + 13, 'it fails: ROLLBACK TO job takes back its writes alone', 'f-sub')
        a = [(qx + qw + 1, y + BH / 2.0), (sx - 2, y + BH / 2.0)]
        f.arrow(a)
        ins.append(a)
    cy = ys[-1] + BH + 12
    f.block(sx, cy, sw, 32, 'COMMIT', None, 'amb')

    # the answers, after the commit
    ax = bx + bw + 50
    aw = W - MX - ax
    f.group(ax, top, aw, 'STORE_M_JOB_DONE', 'each to its lender')
    outs = []
    words = [('DC_OK', 'written'), ('an error', 'its own'), ('DC_OK', 'written')]
    for (code, sub), y in zip(words, ys):
        f.block(ax, y, aw, BH, code, sub, 'blk')
    jx = bx + bw + 24
    f.line([(sx + sw + 1, cy + 16), (jx, cy + 16), (jx, ys[0] + BH / 2.0)], 'f-back')
    for y in ys:
        a = [(jx, y + BH / 2.0), (ax - 2, y + BH / 2.0)]
        f.arrow(a, back=True)
        outs.append([(sx + sw + 1, cy + 16), (jx, cy + 16), (jx, y + BH / 2.0), (ax - 2, y + BH / 2.0)])
    f.text(MX, by1 + 26, 'A commit that fails answers every job of the batch DC_ERR_IO: DC_OK means written. '
           'A batch ends early once it holds a queue\'s worth of answers.', 'f-sub')

    m = motion.Motion(f, 'store-batch', period=11)
    t = 0.4
    for i, ((who, what, ok), y) in enumerate(zip(JOBS, ys)):
        m.travel(ins[i], t, t + 0.5)
        if ok:
            m.at(t + 0.5, t + 1.6, motion.rect(sx, y, sw, BH, 'f-now') +
                 motion.text(sx + S3, y + BH / 2.0 - 3, 'SAVEPOINT job', 'f-aid') +
                 motion.text(sx + S3, y + BH / 2.0 + 13, 'its writes, then RELEASE job', 'f-asub'))
        else:
            m.at(t + 0.5, t + 1.6, motion.rect(sx - 3, y - 3, sw + 6, BH + 6, 'f-alt'))
        t += 1.6
    m.at(t, t + 1.2, motion.rect(sx - 4, cy - 4, sw + 8, 40, 'f-alt'))
    t += 1.0
    for i in range(n):
        m.travel(outs[i], t, t + 0.8)
    m.at(t + 0.8, 10.6, ''.join(motion.rect(ax - 3, y - 3, aw + 6, BH + 6, 'f-alt') for y in ys))

    ly = f.legend(by1 + 60, [('amb', 'the commit, before any answer'), ('fail', 'a job that failed'),
                             ('tag', 'a lender'), ('back', 'its answer')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('store-batch', build, paths=PATHS, symbols=SYMBOLS))
