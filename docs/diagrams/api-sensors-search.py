#!/usr/bin/env python3
"""A search for new sensors as GET /sensors/new tells it: lastscan none, active for the 60 s the
network is open, then the time the search began; a new search forgets what the last found.

    python3 diagrams/api-sensors-search.py          # images/api-sensors-search.png
Brief: api-sensors-search.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/rest/rest_sensors.c', 'src/rest/rest_sensors_api.c', 'src/api_write/api_write_sensor.c',
         'src/rest/rest_actor.c']
SYMBOLS = ['API_WRITE_SEARCH_S', 'RestSensors_New', 'RestSensors_Found', 'lastscan', 'API_ROUTE_SENSORS_NEW']


def build():
    f = figure.Fig(W, 560, 'A SEARCH FOR NEW SENSORS',
                   'lastscan as GET /sensors/new tells it; not to scale: the loop plays the 60 s in 6')
    row = f.top + 110
    X = {'none': 160, 'active': 520, 'closed': 880}
    sm = motion.States(f)
    sm.state('none', X['none'], row, '"none"', 'no search yet', w=190)
    sm.state('active', X['active'], row, '"active"', 'the network open, 60 s', w=210)
    sm.state('closed', X['closed'], row, '"<its start>"', 'the time it began, UTC', w=210)
    e = {}
    e['post'] = sm.edge('none', 'active', 'e', 'w', label='POST /sensors', at=(340, row - 8), anchor='middle',
                        room=150)
    e['end'] = sm.edge('active', 'closed', 'e', 'w', label='60 s passed', at=(700, row - 8), anchor='middle',
                       room=150)
    low = row + 70
    e['again'] = sm.edge('closed', 'active', 's', 's', off=(0, 30), via=[(X['closed'], low), (X['active'] + 30, low)],
                         label='POST again: what the last found forgotten', at=(X['active'] + 42, low + 16),
                         room=400)
    # a sensor joining while it is open: a loop over the state
    ax = X['active']
    top = row - 25
    loop = [(ax - 40, top), (ax - 40, top - 40), (ax + 40, top - 40), (ax + 40, top)]
    f.line(loop, 'f-out', 'ink')
    f.text(ax + 52, top - 34, 'a sensor joins: its added event,', 'f-msg')
    f.text(ax + 52, top - 20, 'listed by its id', 'f-msg')
    f.fits('a sensor joins: its added event,', 'f-msg', W - MX - ax - 52, 'the loop')
    sm.start('none', 'w', 40)

    ry = low + 60
    f.group(MX, ry, W - 2 * MX, 'GET /sensors/new', 'what it answers')
    jy = ry + 30
    m = motion.Motion(f, 'api-sensors-search', period=14)
    m.still(sm.hot('active'))
    m.still(motion.text(MX, jy, '{"7": {"name": "Switch 7"}, "lastscan": "active"}', 'f-msg'))
    m.still(motion.text(MX, jy + 20, 'each sensor that joined since the search began, by its id, lastscan last',
                        'f-sub'))

    def get(text):
        return m.text(MX, jy, text, 'f-msg')

    def say(t0, t1, words):
        m.at(t0, t1, m.text(MX, jy + 20, words, 'f-sub'), 0)

    def go(k, t):
        m.at(t - 0.4, t, motion.hotEdge(e[k]))
        m.travel(e[k], t - 0.4, t)

    m.at(0, 1.5, sm.hot('none'))
    m.at(0, 1.5, get('{"lastscan": "none"}'), 0)
    say(0, 1.5, 'since the start, no search')
    go('post', 1.5)
    m.at(1.5, 7.5, sm.hot('active'))
    m.at(1.5, 3.8, get('{"lastscan": "active"}'), 0)
    m.steps(1.5, 1.0, [m.text(MX, jy + 20, 'the network open: %d s left' % s, 'f-sub') for s in (60, 50, 40)])
    m.at(3.6, 4.2, motion.hotEdge(loop))
    m.travel(loop, 3.6, 4.0)
    m.at(3.8, 7.5, get('{"7": {"name": "Switch 7"}, "lastscan": "active"}'), 0)
    m.steps(4.5, 1.0, [m.text(MX, jy + 20, 'Switch 7 joined; %d s left' % s, 'f-sub') for s in (30, 20, 10)])
    go('end', 7.5)
    m.at(7.5, 11.0, sm.hot('closed'))
    m.at(7.5, 11.0, get('{"7": {"name": "Switch 7"}, "lastscan": "2026-11-27T15:40:12"}'), 0)
    say(7.5, 11.0, 'closed: what it found stays listed, lastscan the time it began')
    go('again', 11.0)
    m.at(11.0, 14.0, sm.hot('active'))
    m.at(11.0, 14.0, get('{"lastscan": "active"}'), 0)
    say(11.0, 14.0, 'a new search: Switch 7 no longer listed')

    ly = f.legend(jy + 50, [('blk', 'what lastscan says'), ('now', 'where it is'), ('out', 'what moves it')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-sensors-search', build, paths=PATHS, symbols=SYMBOLS))
