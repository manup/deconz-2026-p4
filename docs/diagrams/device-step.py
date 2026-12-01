#!/usr/bin/env python3
"""One step of a machine: its request out, tagged, and the confirm and answer back to it.

    python3 diagrams/device-step.py --root <deconz-2026-p4>    # images/device-step.png
Brief: device-step.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import D, S2, S4  # noqa: E402

PATHS = ['src/device/device_tag.h', 'src/device/device.c', 'src/core/core_actor.c']
SYMBOLS = ['DeviceTag_Make', 'DeviceTag_IsStep', 'Device_Send', 'Device_OnConfirm', 'Device_OnIndication',
           'Device_Turn', 'INTERVIEW_ACT_SEND', 'INTERVIEW_EV_CONFIRMED', 'INTERVIEW_EV_ANSWER',
           'INTERVIEW_EV_DEADLINE']

TAG = 'device ' + D + ' machine ' + D + ' step'


def build():
    f = figure.Fig(1000, 1100, 'ONE STEP OF A MACHINE',
                   'the machine only answers events; the tag brings back what belongs to its step')
    seq = figure.Seq(f, {'m': (120, 'machine', 'pure'),
                         'd': (370, 'device layer', 'the glue'),
                         'n': (720, 'network', 'via the core actor'),
                         'x': (900, 'device', 'on the air')}, f.top + S2, head_w=170)
    seq = motion.Replay(seq)

    seq.msg('m', 'd', 'SEND  step 7', 'what to ask, and a deadline', back=True)
    seq.msg('d', 'n', 'data request', 'tag: ' + TAG + ' 7', amber=True)
    seq.msg('n', 'x', 'the frame')
    seq.msg('n', 'd', 'confirm', 'the same tag back', back=True, amber=True)
    seq.msg('d', 'm', 'CONFIRMED  step 7', 'to the tag\'s device and machine')
    seq.msg('m', 'd', 'WAIT', 'a deadline for the answer', back=True)
    seq.msg('x', 'n', 'its answer', back=True)
    seq.msg('n', 'd', 'indication', 'matched by its sequence number', back=True)
    seq.msg('d', 'm', 'ANSWER  step 7')
    seq.msg('m', 'd', 'SEND  step 8', 'the next question', back=True)

    y1 = seq.y
    seq.skip(24)
    seq.msg('d', 'm', 'DEADLINE  step 7', 'no confirm by its deadline')
    seq.msg('m', 'd', 'SEND  step 8', 'the same question again', back=True)
    seq.msg('d', 'n', 'data request', 'tag: ' + TAG + ' 8')
    seq.msg('n', 'd', 'confirm, late', 'tag: ' + TAG + ' 7', back=True)
    seq.msg('d', 'm', 'CONFIRMED  step 7', 'an older step: counted, dropped', amber=True)
    # the alternative's frame, its label clear of the lifelines, between the layer and the network
    x0, x1 = seq.x['m'] - 80, seq.x['n'] + 80
    f.rect(x0, y1, x1 - x0, seq.y - y1, 'f-alt', rx=2)
    f.text(seq.x['d'] + 20, y1 + 16, 'OR, FROM THE CONFIRM ON: IT COMES LATE', 'f-cap')
    seq.skip(S2)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'an event, or a request sent'), ('back', 'an action, or what comes back'),
                             ('now', 'where the tag decides')])
    m = motion.Motion(f, 'device-step', period=19)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('device-step', build, paths=PATHS, symbols=SYMBOLS))
