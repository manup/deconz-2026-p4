#!/usr/bin/env python3
"""The core actor's start and stop with the store: what the supervisor waits for.

    python3 diagrams/core-lifecycle.py          # images/core-lifecycle.png
Brief: core-lifecycle.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/core/core_actor.c', 'src/store/store.h', 'src/runtime/lifecycle.h', 'src/app/sup.h',
         'src/app/app_setup.c', 'src/model/model_keep.h']
SYMBOLS = ['LIFECYCLE_M_START', 'LIFECYCLE_M_STOP', 'LIFECYCLE_STARTED', 'LIFECYCLE_STOPPED',
           'Store_Submit', 'STORE_M_JOB_DONE', 'ModelKeep_Read', 'ModelKeep_Write',
           'ModelKeep_WriteItems', 'Device_Restore', 'NET_M_STATE', 'NET_STATE_UP']


def build():
    f = figure.Fig(W, 1400, 'START AND STOP',
                   'the core actor reports started after the load, stopped after the last save')
    seq = figure.Seq(f, {'sup': (130, 'supervisor', 'core thread'),
                         'core': (400, 'core actor', 'core thread'),
                         'store': (680, 'store', 'zll.db, its thread'),
                         'net': (950, 'network 0', 'its thread')}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)

    seq.msg('sup', 'core', 'START', 'the store has started already')
    seq.msg('core', 'store', 'load job', 'the kept devices, groups, nodes')
    seq.msg('store', 'core', 'job done', back=True)
    seq.self_msg('core', 'restore', 'every kept device known')
    seq.msg('core', 'sup', 'STARTED', 'only once the load answered', back=True, amber=True)
    seq.msg('sup', 'net', 'START', 'REST and http start in between')
    seq.msg('net', 'core', 'state: up', 'coordinator known; with --permit-join, its window noted', back=True)

    y0 = seq.y
    seq.skip(26)
    seq.msg('core', 'store', 'save job', 'one device due: its rows, its items')
    seq.msg('store', 'core', 'job done', 'then the next device due', back=True)
    seq.frame('core', 'store', y0, 'WHILE RUNNING', pad=150)

    seq.skip(8)
    seq.msg('sup', 'net', 'STOP', 'network 0 stops first')
    seq.msg('net', 'sup', 'STOPPED', back=True)
    seq.msg('sup', 'core', 'STOP')
    seq.self_msg('core', 'every item due', "a state item's delay waived")
    seq.msg('core', 'store', 'save job', 'one device at a time, until none is due')
    seq.msg('store', 'core', 'job done', back=True)
    seq.msg('core', 'sup', 'STOPPED', 'only once the last save answered', back=True, amber=True)
    seq.msg('sup', 'store', 'STOP', 'the store stops last')
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a command or a request'), ('back', 'an answer or a report'),
                             ('now', 'what the supervisor waits for'), ('alt', 'repeated while running')])
    m = motion.Motion(f, 'core-lifecycle', period=22)
    seq.play(m, step=1.15)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('core-lifecycle', build, paths=PATHS, symbols=SYMBOLS))
