#!/usr/bin/env python3
"""A component's start and its deadline, both named by the supervisor's step.

    python3 diagrams/runtime-deadline.py --root <deconz-2026-p4>    # images/runtime-deadline.png
Brief: runtime-deadline.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S2, S4  # noqa: E402

PATHS = ['src/runtime/lifecycle.h', 'src/runtime/timer.h', 'src/app/supervisor.c']
SYMBOLS = ['LIFECYCLE_M_START', 'LIFECYCLE_M_STATE', 'LIFECYCLE_STARTED', 'TIMER_M_START',
           'TIMER_M_STOP', 'TIMER_M_EXPIRED']


def build():
    f = figure.Fig(1072, 1000, 'A START AND ITS DEADLINE',
                   'the command and its timer carry the same step; '
                   'whatever carries an old step is ignored')
    seq = figure.Seq(f, {'sup': (210, 'supervisor', None),
                         'timer': (460, 'timer', None),
                         'comp': (710, 'a component', None),
                         'next': (920, 'the next one', None)}, f.top + S2, head_w=160)
    seq = motion.Replay(seq)

    seq.msg('sup', 'comp', 'LIFECYCLE_M_START  tag 4')
    seq.msg('sup', 'timer', 'TIMER_M_START  id 4', 'its deadline, named by the step')
    seq.self_msg('comp', 'starts', 'may take seconds')

    y1 = seq.y
    seq.skip(26)
    seq.msg('comp', 'sup', 'LIFECYCLE_M_STATE  4, STARTED', 'the tag it was given', back=True)
    seq.msg('sup', 'next', 'LIFECYCLE_M_START  tag 5')
    seq.msg('sup', 'timer', 'TIMER_M_STOP  id 4')
    seq.msg('sup', 'timer', 'TIMER_M_START  id 5')
    seq.msg('timer', 'sup', 'TIMER_M_EXPIRED  id 4', 'not step 5: ignored',
            back=True, amber=True)
    seq.frame('sup', 'next', y1, 'IN TIME', pad=140)

    y2 = seq.y
    seq.skip(26)
    seq.msg('timer', 'sup', 'TIMER_M_EXPIRED  id 4', 'step 4 is current: the start failed', back=True)
    seq.frame('sup', 'next', y2, 'OR NO ANSWER', pad=140)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a command'), ('back', 'an answer or an expiry'),
                             ('now', 'a stale expiry'), ('alt', 'one way on')])
    m = motion.Motion(f, 'runtime-deadline', period=12)
    seq.play(m, step=1.15)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('runtime-deadline', build, paths=PATHS, symbols=SYMBOLS))
