#!/usr/bin/env python3
"""The alarm system's phases: arming, set off, disarming, and what each change sends.

    python3 diagrams/alarm-phases.py          # images/alarm-phases.png
Brief: alarm-phases.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072

PATHS = ['src/alarm/alarm.c', 'src/alarm/alarm.h', 'src/rest/rest_alarmsystems.c']
SYMBOLS = ['ALARM_PHASE_DISARMED', 'ALARM_PHASE_EXIT_DELAY', 'ALARM_PHASE_ARMING', 'ALARM_PHASE_ARMED',
           'ALARM_PHASE_ENTRY_DELAY', 'ALARM_PHASE_IN_ALARM', 'Alarm_Arm', 'Alarm_Trigger', 'Alarm_Turn',
           'ALARM_TICK_MS']

ROW1, ROW2 = 196, 330
X = {'disarmed': 100, 'exit': 400, 'arming': 640, 'armed': 860}


def build():
    f = figure.Fig(W, 640, 'THE ALARM SYSTEM\'S PHASES',
                   'a new mode, by its code, begins its exit delay from any phase; a device of the mask sets it off')
    sm = motion.States(f)
    sm.state('disarmed', X['disarmed'], ROW1, 'disarmed', 'nothing watched', w=150)
    sm.state('exit', X['exit'], ROW1, 'exit_delay', 'counts down, 1 s ticks', w=176)
    sm.state('arming', X['arming'], ROW1, 'arming_<mode>', 'one tick', w=160)
    sm.state('armed', X['armed'], ROW1, 'armed_<mode>', 'its devices watched', w=170)
    sm.state('entry', X['armed'], ROW2, 'entry_delay', 'counts down, 1 s ticks', w=160)
    sm.state('alarm', X['arming'], ROW2, 'in_alarm', 'for the trigger duration', w=160)

    e = {}
    e['arm'] = sm.edge('disarmed', 'exit', 'e', 'w', off=(-10, -10), label='arm, by code',
                       at=(X['disarmed'] + 83, ROW1 - 18), room=125)
    e['off'] = sm.edge('exit', 'disarmed', 'w', 'e', off=(12, 12), back=True, label='passed, disarmed',
                       at=(X['disarmed'] + 83, ROW1 + 34), room=125)
    e['armin'] = sm.edge('exit', 'arming', 'e', 'w', label='passed', at=(524, ROW1 - 8), anchor='middle', room=66)
    e['armed'] = sm.edge('arming', 'armed', 'e', 'w', label='tick', at=(748, ROW1 - 8), anchor='middle', room=50)
    e['trig'] = sm.edge('armed', 'entry', 's', 'n', off=(30, 30), label='set off',
                        sub='by a device of the mask', at=(X['armed'] + 40, 258), room=148)
    e['alarm'] = sm.edge('entry', 'alarm', 'w', 'e', label='passed', at=(750, ROW2 - 8), anchor='middle', room=56)
    e['rearm'] = sm.edge('alarm', 'armed', 'n', 's', off=(-40, -40),
                         via=[(X['arming'] - 40, 263), (X['armed'] - 40, 263)],
                         label='trigger duration passed', at=(X['arming'] - 28, 256), room=200)

    # a new mode, by code, from any phase that watches or counts: one line in at the top
    top = 118
    e['disarm'] = sm.edge('armed', 'exit', 'n', 'n', off=(0, 30), via=[(X['armed'], top), (X['exit'] + 30, top)],
                          label='disarm, or another mode, by code', at=(X['exit'] + 44, top - 6), room=420)
    bus = 400
    f.line([(X['arming'], ROW2 + 25), (X['arming'], bus), (X['exit'] - 30, bus), (X['exit'] - 30, ROW1 + 25)],
           'f-out', 'ink')
    f.line([(X['armed'], ROW2 + 25), (X['armed'], bus), (X['arming'], bus)], 'f-out')
    f.text(X['exit'] - 18, bus - 8, 'the same, from either', 'f-msg')
    sm.start('disarmed', 'n', 40)

    # what the event stream sends: the still says it once, motion shows it change
    ry = 452
    f.group(MX, ry, W - 2 * MX, 'state', 'each change sent as a changed event of /alarmsystems/1')
    jx, jy = MX, ry + 34
    m = motion.Motion(f, 'alarm-phases', period=26)
    m.still(sm.hot('armed'))
    m.still(motion.text(jx, jy, '{"armstate": "exit_delay", "seconds_remaining": 5}  ...  3, 2, 1, 0'
                        '  then  "arming_away", "armed_away"', 'f-msg'))
    m.still(motion.text(jx, jy + 20, 'the exit and entry delays count down a second at a time: the delay, '
                        'then two short of it, to 0', 'f-sub'))

    def json(state, secs):
        return m.text(jx, jy, '{"armstate": "%s", "seconds_remaining": %d}' % (state, secs), 'f-msg')

    def say(t0, t1, words):
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    tr = 0.4
    # disarmed, then PUT /arm_away with exit, entry 5 s and a trigger duration of 3 s
    m.at(0, 2.0, sm.hot('disarmed'))
    m.at(0, 2.0, json('disarmed', 0), 0)
    say(0, 2.0, 'disarmed; the away delays are set to 5 s, its trigger duration to 3 s')
    m.at(2.0 - tr, 2.0, motion.hotEdge(e['arm']))
    m.travel(e['arm'], 2.0 - tr, 2.0)
    say(2.0, 7.6, 'PUT /alarmsystems/1/arm_away with the code: the away delays are taken, the exit delay begins')
    m.at(2.0, 7.0, sm.hot('exit'))
    m.steps(2.0, 1.0, [json('exit_delay', s) for s in (5, 3, 2, 1, 0)])
    m.at(7.0 - tr, 7.0, motion.hotEdge(e['armin']))
    m.travel(e['armin'], 7.0 - tr, 7.0)
    m.at(7.0, 8.0, sm.hot('arming'))
    m.at(7.0, 8.0, json('arming_away', 0), 0)
    m.travel(e['armed'], 8.0 - tr, 8.0)
    m.at(8.0, 10.4, sm.hot('armed'))
    m.at(8.0, 10.4, json('armed_away', 0), 0)
    say(7.6, 10.4, 'one tick in arming_away, then armed_away: its devices whose armmask holds A are watched')

    # a door of the mask opens
    m.at(10.4 - tr, 10.4, motion.hotEdge(e['trig']))
    m.travel(e['trig'], 10.4 - tr, 10.4)
    say(10.4, 15.4, 'a door contact, armmask AS, reports state/open true: the entry delay begins')
    m.at(10.4, 15.4, sm.hot('entry'))
    m.steps(10.4, 1.0, [json('entry_delay', s) for s in (5, 3, 2, 1, 0)])
    m.travel(e['alarm'], 15.4 - tr, 15.4)
    m.at(15.4, 18.4, sm.hot('alarm'))
    m.at(15.4, 18.4, json('in_alarm', 0), 0)
    say(15.4, 18.4, 'in alarm for the trigger duration; a keypad added shows it, its panel in alarm')
    m.at(18.4 - tr, 18.4, motion.hotEdge(e['rearm']))
    m.travel(e['rearm'], 18.4 - tr, 18.4)
    m.at(18.4, 21.0, sm.hot('armed'))
    m.at(18.4, 21.0, json('armed_away', 0), 0)
    say(18.4, 21.0, 'armed again, still watching')

    # PUT /disarm: the disarmed exit delay, 0 unless set, is one tick
    m.at(21.0 - 0.6, 21.0, motion.hotEdge(e['disarm']))
    m.travel(e['disarm'], 21.0 - 0.6, 21.0)
    m.at(21.0, 22.0, sm.hot('exit'))
    m.at(21.0, 22.0, json('exit_delay', 0), 0)
    say(21.0, 22.4, 'PUT /alarmsystems/1/disarm with the code: disarmed_exit_delay, 0 s, runs out at the next tick')
    m.at(22.0 - tr, 22.0, motion.hotEdge(e['off']))
    m.travel(e['off'], 22.0 - tr, 22.0)
    m.at(22.0, 26.0, sm.hot('disarmed'))
    m.at(22.0, 26.0, json('disarmed', 0), 0)
    say(22.4, 26.0, 'disarmed')

    ly = f.legend(ry + 84, [('blk', 'a phase'), ('amb', 'armed: where a device sets it off'),
                            ('out', 'a change of phase'), ('back', 'back to disarmed')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('alarm-phases', build, paths=PATHS, symbols=SYMBOLS))
