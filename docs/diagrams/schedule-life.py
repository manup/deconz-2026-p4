#!/usr/bin/env python3
"""A schedule's life: waiting for its time, due, then waiting again, disabled or deleted; played
through a timer that runs twice, is enabled again and deleted.

    python3 diagrams/schedule-life.py          # images/schedule-life.png
Brief: schedule-life.brief.md
"""

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/schedule/schedule.c', 'src/schedule/schedule.h', 'src/core/core_actor.c', 'src/core/core.c']
SYMBOLS = ['Schedules_Turn', 'Schedules_Make', 'Schedules_Set', 'Schedules_Delete', 'SCHEDULE_LATE_S',
           'SCHEDULE_ONCE', 'SCHEDULE_WEEKLY', 'SCHEDULE_TIMER']

ROW1, ROW2 = 220, 430
XW, XD = 300, 760


def build():
    f = figure.Fig(W, 760, "A SCHEDULE'S LIFE",
                   'fired at its time, a schedule waits again, or ends disabled or deleted')
    sm = motion.States(f)
    sm.state('wait', XW, ROW1, 'waiting', 'enabled, its next time set', w=200)
    sm.state('due', XD, ROW1, 'due', 'fired, or missed when 5 s late', w=220)
    sm.state('off', XW, ROW2, 'disabled', 'no time; its row kept', w=200)
    sm.state('gone', XD, ROW2, 'deleted', 'its row deleted', w=220)
    sm.start('wait', 'w', 60)
    f.text(XW - 100 - 64, ROW1 - 10, 'POST', 'f-msg', 'end')

    e = {}
    e['due'] = sm.edge('wait', 'due', 'e', 'w', off=(10, 10), label='its time',
                       at=((XW + 100 + XD - 110) / 2.0, ROW1 + 4), anchor='middle', room=200)
    e['again'] = sm.edge('due', 'wait', 'n', 'n', off=(0, 0), via=[(XD, ROW1 - 70), (XW, ROW1 - 70)])
    f.text((XW + XD) / 2.0, ROW1 - 92, 'weekly: the next day it names', 'f-msg', 'middle')
    f.text((XW + XD) / 2.0, ROW1 - 78, 'a timer with runs left: its last time plus its timeout',
           'f-sub', 'middle')
    # down beside the deleted state, never through it, and into disabled from above
    e['end'] = sm.edge('due', 'off', 's', 'n', off=(-85, 70), via=[(XD - 85, ROW2 - 45), (XW + 70, ROW2 - 45)])
    f.text((XW + 70 + XD - 85) / 2.0, ROW2 - 74, 'once, a timer\'s last run,', 'f-msg', 'middle')
    f.text((XW + 70 + XD - 85) / 2.0, ROW2 - 58, 'or missed: all but weekly', 'f-msg', 'middle')
    e['auto'] = sm.edge('due', 'gone', 's', 'n', off=(40, 40))
    f.text(XD + 50, ROW1 + 70, 'the same, with autodelete', 'f-msg')
    f.text(XD + 50, ROW1 + 86, 'its default', 'f-sub')
    e['disable'] = sm.edge('wait', 'off', 's', 'n', off=(-40, -40))
    f.text(XW - 50, ROW1 + 70, 'PUT, status', 'f-msg', 'end')
    f.text(XW - 50, ROW1 + 86, 'disabled', 'f-msg', 'end')
    e['enable'] = sm.edge('off', 'wait', 'n', 's', off=(40, 40))
    f.text(XW + 50, ROW1 + 70, 'PUT, status enabled', 'f-msg')
    f.text(XW + 50, ROW1 + 86, 'its time anew, from now', 'f-sub')
    e['delete'] = sm.edge('off', 'gone', 'e', 'w', off=(14, 14), label='DELETE, from any state',
                          at=((XW + 100 + XD - 110) / 2.0, ROW2 + 32), anchor='middle', room=240)

    # the played case: what the schedule's GET says, and when it fires
    ry = ROW2 + 92
    f.group(MX, ry, W - 2 * MX, 'a timer', 'POST /schedules, "time": "R02/PT00:00:04", "autodelete": false')
    jy = ry + 34
    m = motion.Motion(f, 'schedule-life', period=20)
    m.still(sm.hot('due'))
    m.still(motion.text(MX, jy, 'runs at 4 s and at 8 s, each its last time plus 4, then disabled', 'f-msg'))
    m.still(motion.text(MX, jy + 18, 'one late by SCHEDULE_LATE_S, 5 s, or more, as after a stop, is missed: '
                        'a weekly one waits for its next day', 'f-sub'))

    def say(t0, t1, line, sub):
        m.at(t0, t1, m.text(MX, jy, line, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, jy + 18, sub, 'f-sub'), 0)

    def go(edge, t, run=0.4):
        m.at(t - run, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - run, t)

    def wait(t0, t1, due, which):
        """waiting from t0 to t1, due at due: the seconds left, counted down as the code counts"""
        m.at(t0, t1, sm.hot('wait'))
        for s in range(int(math.ceil(due - t0 - 1e-9)), 0, -1):
            a, b = max(t0, due - s), min(t1, due - s + 1)
            if a < b:
                m.at(a, b, m.text(MX, jy, '"status": "enabled"  ' + figure.D + '  fires in %d s' % s, 'f-msg'), 0)
        m.at(t0, t1, m.text(MX, jy + 18, which, 'f-sub'), 0)

    # the second run is due 4 s after the first, from its time, not from when the first ended
    t = 0.6
    wait(t, t + 4, t + 4, 'made at 12:00:00: due at 12:00:04, two runs')
    t += 4
    first = t
    go('due', t)
    m.at(t, t + 0.5, sm.hot('due'))
    say(t, t + 0.5, 'fired: its command run through api_write', 'one run left: due at 12:00:08, from 12:00:04')
    t += 0.5
    go('again', t)
    wait(t, first + 4, first + 4, 'due at 12:00:08, its last run')
    t = first + 4
    go('due', t)
    m.at(t, t + 0.9, sm.hot('due'))
    say(t, t + 0.9, 'fired: its last run', 'autodelete false: disabled, not deleted')
    t += 0.9
    go('end', t)
    m.at(t, t + 2.4, sm.hot('off'))
    say(t, t + 2.4, '"status": "disabled"', 'its row written again, no time due')
    t += 2.4
    go('enable', t)
    wait(t, t + 3, t + 4, 'PUT {"status": "enabled"}: its time anew from now, two runs again')
    t += 3
    go('disable', t)
    m.at(t, t + 1.6, sm.hot('off'))
    say(t, t + 1.6, 'PUT {"status": "disabled"}', "no time due; the core's deadline forgets it")
    t += 1.6
    go('delete', t)
    m.at(t, 20, sm.hot('gone'))
    say(t, 20, 'DELETE /schedules/1', 'its row deleted at the next save, its id free again')

    ly = f.legend(jy + 48, [('blk', 'a state of the schedule'), ('now', 'the state it is in'),
                            ('out', 'what moves it')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('schedule-life', build, paths=PATHS, symbols=SYMBOLS))
