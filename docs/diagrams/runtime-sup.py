#!/usr/bin/env python3
"""The supervisor's states, played through a run that starts every component and stops them.

    python3 diagrams/runtime-sup.py          # images/runtime-sup.png
Brief: runtime-sup.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/app/sup.h', 'src/app/sup.c', 'src/app/supervisor.c', 'src/app/app_setup.c',
         'src/runtime/lifecycle.h']
SYMBOLS = ['SUP_STATE_IDLE', 'SUP_STATE_STARTING', 'SUP_STATE_RUNNING', 'SUP_STATE_STOPPING',
           'SUP_STATE_STOPPED', 'SUP_EVENT_START', 'SUP_EVENT_STOP', 'SUP_EVENT_STARTED',
           'SUP_EVENT_FAILED', 'SUP_EVENT_STOPPED', 'SUP_EVENT_DEADLINE', 'Sup_Handle',
           'LIFECYCLE_M_START', 'LIFECYCLE_M_STOP']

ROW1, ROW2 = 184, 384
X = {'idle': 110, 'starting': 460, 'running': 840, 'stopping': 460, 'stopped': 110}
COMPONENTS = ['store', 'model', 'rest', 'http', 'discovery', 'network 0']


def build():
    f = figure.Fig(W, 760, "THE SUPERVISOR'S STATES",
                   'components start one at a time in their order and stop in the reverse; '
                   'each command is a new step')
    sm = motion.States(f)
    sm.state('idle', X['idle'], ROW1, 'IDLE', 'nothing started', w=150)
    sm.state('starting', X['starting'], ROW1, 'STARTING', 'one component at a time', w=190)
    sm.state('running', X['running'], ROW1, 'RUNNING', 'every one started', w=170)
    sm.state('stopping', X['stopping'], ROW2, 'STOPPING', 'one at a time, in reverse', w=190)
    sm.state('stopped', X['stopped'], ROW2, 'STOPPED', 'the process may end', w=170)
    sm.start('idle', 'n', 40)

    e = {}
    e['start'] = sm.edge('idle', 'starting', 'e', 'w', label='START', at=(X['idle'] + 90, ROW1 - 8),
                         room=120)
    # the next component, from STARTING: a loop over the top
    sx = X['starting']
    e['next'] = sm.edge('starting', 'starting', 'n', 'n', off=(-40, 40),
                        via=[(sx - 40, ROW1 - 62), (sx + 40, ROW1 - 62)],
                        label='STARTED: the next one starts', at=(sx - 40, ROW1 - 70), room=300)
    e['run'] = sm.edge('starting', 'running', 'e', 'w', label='STARTED by the last',
                       at=((sx + 95 + X['running'] - 85) / 2.0, ROW1 - 8), anchor='middle', room=180)
    # a failure while starting: two ways down to STOPPING
    e['failed'] = sm.edge('starting', 'stopping', 's', 'n', off=(-45, -45))
    f.text(sx - 55, ROW1 + 84, 'FAILED', 'f-msg', 'end')
    f.text(sx - 55, ROW1 + 98, 'from the one below: it has let go', 'f-sub', 'end')
    e['late'] = sm.edge('starting', 'stopping', 's', 'n', off=(45, 45))
    f.text(sx + 55, ROW1 + 84, 'its deadline passed', 'f-msg')
    f.text(sx + 55, ROW1 + 98, 'from it: it may hold something', 'f-sub')
    # a stop, or a failure, while running
    rx = X['running']
    e['stop'] = sm.edge('running', 'stopping', 's', 'e', via=[(rx, ROW2)],
                        label='STOP, or any FAILED', at=(rx + S2, ROW1 + 70), room=200)
    f.text(rx + S2, ROW1 + 84, 'from the last one', 'f-sub')
    # the next one below, from STOPPING: a loop under it
    px = X['stopping']
    e['below'] = sm.edge('stopping', 'stopping', 's', 's', off=(40, -40),
                         via=[(px + 40, ROW2 + 62), (px - 40, ROW2 + 62)])
    f.text(px + 52, ROW2 + 58, 'STOPPED, or its deadline passed:', 'f-msg')
    f.text(px + 52, ROW2 + 72, 'the one below stops; one not in time is given up', 'f-sub')
    e['done'] = sm.edge('stopping', 'stopped', 'w', 'e', label='the first one done',
                        at=((X['stopped'] + 85 + px - 95) / 2.0, ROW2 - 8), anchor='middle', room=200)
    e['quit'] = sm.edge('idle', 'stopped', 's', 'n', label='STOP', sub='before a start',
                        at=(X['idle'] + S2, (ROW1 + ROW2) / 2.0 - 2), room=100)

    # the components, in their order; the readout of the step under way
    cy = ROW2 + 120
    f.group(MX, cy, W - 2 * MX, 'components', 'in the order app_setup.c gives them, every one of a full run')
    n = len(COMPONENTS)
    cw, cg = 150, (W - 2 * MX - n * 150) / float(n - 1)
    by = cy + 24
    xs = [MX + i * (cw + cg) for i in range(n)]
    for x, name in zip(xs, COMPONENTS):
        f.block(x, by, cw, 36, name, None, 'blk', center=True)
    ry = by + 64
    m = motion.Motion(f, 'runtime-sup', period=26)
    m.still(sm.hot('starting'))
    m.still(motion.text(MX, ry, 'start: step 1 to 6, store first  ' + figure.D +
                        '  stop: step 7 to 12, network 0 first', 'f-msg'))
    m.still(motion.text(MX, ry + 18, 'each command goes out with its step as its tag, and its deadline is '
                        'armed under the same step', 'f-sub'))

    def lit(i):
        return (motion.rect(xs[i], by, cw, 36, 'f-now') +
                motion.text(xs[i] + cw / 2.0, by + 22.5, COMPONENTS[i], 'f-aid', 'middle'))

    def say(t0, t1, line, sub):
        m.at(t0, t1, m.text(MX, ry, line, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, ry + 18, sub, 'f-sub'), 0)

    tr, dt = 0.4, 1.2
    m.at(0, 1.2, sm.hot('idle'))
    say(0, 1.2, 'IDLE', 'main has started the threads; the supervisor waits for its start')
    m.at(1.2 - tr, 1.2, motion.hotEdge(e['start']))
    m.travel(e['start'], 1.2 - tr, 1.2)
    t = 1.2
    m.at(t, t + n * dt, sm.hot('starting'))
    for i in range(n):
        m.at(t + i * dt, t + (i + 1) * dt, lit(i))
        say(t + i * dt, t + (i + 1) * dt, 'step %d  LIFECYCLE_M_START to %s' % (i + 1, COMPONENTS[i]),
            'its deadline armed as timer %d; STARTED with tag %d moves on' % (i + 1, i + 1))
        if i < n - 1:
            m.at(t + (i + 1) * dt - tr, t + (i + 1) * dt, motion.hotEdge(e['next']))
            m.travel(e['next'], t + (i + 1) * dt - tr, t + (i + 1) * dt)
    t += n * dt
    m.at(t - tr, t, motion.hotEdge(e['run']))
    m.travel(e['run'], t - tr, t)
    m.at(t, t + 3.0, sm.hot('running'))
    say(t, t + 3.0, 'RUNNING', 'nothing to wait for; a component that fails now stops every one')
    t += 3.0
    m.at(t - tr, t, motion.hotEdge(e['stop']))
    m.travel(e['stop'], t - tr, t)
    m.at(t, t + n * dt, sm.hot('stopping'))
    for k in range(n):
        i = n - 1 - k
        m.at(t + k * dt, t + (k + 1) * dt, lit(i))
        say(t + k * dt, t + (k + 1) * dt, 'step %d  LIFECYCLE_M_STOP to %s' % (n + k + 1, COMPONENTS[i]),
            'STOPPED with tag %d, or its deadline, moves on to the one below' % (n + k + 1))
        if k < n - 1:
            m.at(t + (k + 1) * dt - tr, t + (k + 1) * dt, motion.hotEdge(e['below']))
            m.travel(e['below'], t + (k + 1) * dt - tr, t + (k + 1) * dt)
    t += n * dt
    m.at(t - tr, t, motion.hotEdge(e['done']))
    m.travel(e['done'], t - tr, t)
    m.at(t, 26, sm.hot('stopped'))
    say(t, 26, 'STOPPED', 'the supervisor reports done, and main shuts the runtime down')

    ly = f.legend(ry + 52, [('blk', 'a state'), ('now', 'the state under way, and on the site its component'),
                            ('out', 'an event and what it does')])
    f.text(MX, ly + 22, 'not to scale: a start takes from a moment to seconds', 'f-sub')
    m.end()
    f.h = ly + 22 + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('runtime-sup', build, paths=PATHS, symbols=SYMBOLS))
