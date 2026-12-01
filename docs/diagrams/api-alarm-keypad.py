#!/usr/bin/env python3
"""A keypad's IAS ACE frames: an Arm and a Get Panel Status answered from the alarm system, a
Panic taken unanswered; what the keypad shows set as its own items, with no frame.

    python3 diagrams/api-alarm-keypad.py          # images/api-alarm-keypad.png
Brief: api-alarm-keypad.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S4  # noqa: E402

W = 1072

PATHS = ['src/zcl_server/zcl_server.c', 'src/core/core_actor.c', 'src/alarm/alarm.c', 'src/rest/rest_actor.c']
SYMBOLS = ['ZHAAncillaryControl', 'ZCL_CMD_IAS_ACE_ARM', 'ZCL_CMD_IAS_ACE_ARM_RESPONSE',
           'ZCL_CMD_IAS_ACE_GET_PANEL_STATUS', 'ZCL_CMD_IAS_ACE_GET_PANEL_STATUS_RESPONSE', 'ZCL_CMD_IAS_ACE_PANIC',
           'Alarm_KeypadArm', 'Alarm_KeypadPanel', 'Alarm_Trigger', 'coreActorAlarmMirror']


def build():
    f = figure.Fig(W, 1100, 'A KEYPAD AND THE ALARM SYSTEM',
                   'its Arm and Get Panel Status are answered; what it shows is set as its own items, no frame sent')
    seq = figure.Seq(f, {'pad': (110, 'keypad', 'IAS ACE client'),
                         'zcl': (380, 'zcl_server', 'answers its frames'),
                         'core': (660, 'core', 'the alarm system'),
                         'rest': (960, 'event stream', 'REST clients')}, f.top + 8, head_w=170)
    seq = motion.Replay(seq)

    seq.label('ARMED BY ITS CODE', x=122)
    seq.msg('pad', 'zcl', 'Arm: away, its code', 'from its ZHAAncillaryControl endpoint')
    seq.msg('zcl', 'core', 'Alarm_KeypadArm', 'the code checked, the exit delay begun')
    seq.msg('core', 'rest', 'changed /alarmsystems/1', 'armstate exit_delay, then each second', back=True)
    seq.msg('core', 'rest', 'changed /sensors/<keypad>', 'state/panel, action: its own items, no frame', back=True)
    seq.msg('core', 'zcl', 'armed_away', 'or invalid_code, already_disarmed, not_ready', back=True)
    seq.msg('zcl', 'pad', 'Arm Response', 'that notification, one octet', back=True, amber=True)

    seq.label('ASKED FOR ITS STATUS', x=122)
    seq.msg('pad', 'zcl', 'Get Panel Status')
    seq.msg('zcl', 'core', 'Alarm_KeypadPanel', 'the system\'s phase, its seconds left')
    seq.msg('core', 'zcl', 'exit_delay, 25 s', back=True)
    seq.msg('zcl', 'pad', 'Get Panel Status Response', 'status, seconds, sound, alarm status', back=True,
            amber=True)

    seq.note('pad', 'rest', 'the exit delay passes: armed_away, mirrored onto the keypad\'s items')

    seq.label('ITS PANIC BUTTON', x=122)
    seq.msg('pad', 'zcl', 'Panic', 'Emergency and Fire alike; none answered')
    seq.msg('zcl', 'core', 'Alarm_Trigger', 'armed, in a mode of the keypad\'s mask')
    seq.msg('core', 'rest', 'changed /sensors/<keypad>', 'state/action panic', back=True)
    seq.msg('core', 'rest', 'changed /alarmsystems/1', 'armstate entry_delay, if it set it off', back=True)
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a frame or a call'), ('back', 'an answer or an event'),
                             ('now', 'what the keypad hears back')])
    m = motion.Motion(f, 'api-alarm-keypad', period=19)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-alarm-keypad', build, paths=PATHS, symbols=SYMBOLS))
