#!/usr/bin/env python3
"""The process's life: main sets everything up before the threads run, waits for a signal, and
frees everything at once at the end.

    python3 diagrams/arch-life.py          # images/arch-life.png
Brief: arch-life.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072

PATHS = ['src/app/main.c', 'src/app/app_setup.c', 'src/runtime/rt.h', 'src/app/supervisor.h']
SYMBOLS = ['AppSetup_FromArgs', 'Rt_Init', 'Rt_StartQueueThread', 'Supervisor_RequestStart',
           'Supervisor_RequestStop', 'Pl_SignalWait', 'Rt_Shutdown']

PHASES = [('options', 'the log begins', 'main reads the options and starts the log'),
          ('setup', 'which actors run', 'AppSetup_FromArgs: the components, their order, their deadlines'),
          ('DDF index', 'read-only after', 'the atoms and the DDF index, made before any actor runs'),
          ('runtime', 'queues, threads', 'Rt_Init, each actor on its queue, each thread started'),
          ('start', 'store first', 'Supervisor_RequestStart: the components start one at a time'),
          ('running', 'main waits', 'main sleeps in Pl_SignalWait; the threads do the work'),
          ('stop', 'in reverse', 'a signal: Supervisor_RequestStop, network 0 first, the store last'),
          ('shutdown', 'all freed at once', 'Rt_Shutdown joins every thread and gives the memory back at once')]
THREADS = ['core', 'timer', 'store', 'net0', 'io', 'discovery']
LX = MX + 90
CW = (W - MX - LX) / float(len(PHASES))
BH = 46


def build():
    f = figure.Fig(W, 560, 'THE PROCESS',
                   'main sets everything up before the threads run, then only waits; at the end it frees it all at once')
    top = f.top + 24
    f.text(MX, top + BH / 2.0 + 4, 'main', 'f-id')
    for i, (name, sub, _) in enumerate(PHASES):
        f.block(LX + i * CW + 2, top, CW - 4, BH, name, sub, 'blk', center=True)
    ty = top + BH + 30
    lh, lg = 16, 8
    for k, name in enumerate(THREADS):
        y = ty + k * (lh + lg)
        f.text(MX, y + lh - 3, name, 'f-axl')
        x0 = LX + 3 * CW + (CW * 0.85 if name == 'core' else CW * 0.3 + k * 6)
        x1 = LX + 7 * CW + CW * 0.6
        f.rect(x0, y, x1 - x0, lh, 'f-blk', rx=2)
    by = ty + len(THREADS) * (lh + lg) + 6
    f.text(LX, by + 12, 'each thread from its actor\'s start in the runtime phase, the core\'s last, '
           'to its join at the shutdown', 'f-sub')

    m = motion.Motion(f, 'arch-life', period=14)
    ry = by + 44
    m.still(motion.text(MX, ry, 'between the start and the stop, main does nothing but wait for a signal', 'f-msg'))
    i = [p[0] for p in PHASES].index('running')
    x = LX + i * CW + 2
    m.still(motion.rect(x, top, CW - 4, BH, 'f-amb') +
            motion.text(x + (CW - 4) / 2.0, top + BH / 2.0 - 3, 'running', 'f-aid', 'middle') +
            motion.text(x + (CW - 4) / 2.0, top + BH / 2.0 + 13, PHASES[i][1], 'f-asub', 'middle'))
    t = 0.4
    for i, (name, sub, words) in enumerate(PHASES):
        dt = 3.0 if name == 'running' else 1.4
        x = LX + i * CW + 2
        m.at(t, t + dt, motion.rect(x, top, CW - 4, BH, 'f-now') +
             motion.text(x + (CW - 4) / 2.0, top + BH / 2.0 - 3, name, 'f-aid', 'middle') +
             motion.text(x + (CW - 4) / 2.0, top + BH / 2.0 + 13, sub, 'f-asub', 'middle'))
        m.at(t, t + dt, motion.rect(x - 2, top - 6, CW, ty + len(THREADS) * (lh + lg) - top + 6, 'f-alt'))
        m.at(t, t + dt, m.text(MX, ry, words, 'f-msg'), 0)
        t += dt

    ly = f.legend(ry + 34, [('amb', 'running: main only waits'),
                            ('blk', "a phase of main's; a thread, while it runs")])
    f.text(MX, ly + 22, 'not to scale: the phases before running take moments, running takes the whole run', 'f-sub')
    m.end()
    f.h = ly + 22 + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('arch-life', build, paths=PATHS, symbols=SYMBOLS))
