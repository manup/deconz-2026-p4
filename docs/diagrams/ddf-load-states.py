#!/usr/bin/env python3
"""A DDF's first ask: read again, checked against the index, compiled; the outcome kept for the run.

    python3 diagrams/ddf-load-states.py          # images/ddf-load-states.png
Brief: ddf-load-states.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/ddf/ddf_load.h', 'src/ddf/ddf_load.c', 'src/ddf/ddf_compile.h']
SYMBOLS = ['DdfLoad_Device', 'DDF_LOAD_NOT_TRIED', 'DDF_LOAD_COMPILED', 'DDF_LOAD_UNREADABLE', 'DDF_LOAD_CHANGED',
           'DDF_LOAD_INVALID', 'DDF_LOAD_FULL', 'Ddf_Compile', 'DdfReader_File', 'DcFnv1a_64']

Y1, Y2 = 236, 366
YC = Y1 - 110
YL = Y2 + 80
XS = [130, 360, 600, 850]       # not tried, then the three checks


def build():
    f = figure.Fig(W, 640, 'A DDF ASKED FOR THE FIRST TIME',
                   'its file read again and compiled only when it is still the one indexed; whatever comes of '
                   'it is kept, and never tried again')
    sm = motion.States(f)
    sm.state('nt', XS[0], Y1, 'NOT_TRIED', 'indexed only', w=170)
    checks = [('DdfReader_File', 'its file read again'), ('DcFnv1a_64', 'length and hash as indexed'),
              ('Ddf_Compile', 'into the arena')]
    cw, ch = 200, 52
    for (name, sub), x in zip(checks, XS[1:]):
        f.block(x - cw / 2.0, Y1 - ch / 2.0, cw, ch, name, sub, 'tag')
    sm.state('unreadable', XS[1], Y2, 'UNREADABLE', 'gone, or unreadable', w=200)
    sm.state('changed', XS[2], Y2, 'CHANGED', 'edited since the start', w=200)
    sm.state('invalid', XS[3] - 75, YL, 'INVALID', 'the compiler refused it', w=190)
    sm.state('full', XS[3] + 112, YL, 'FULL', 'no room left', w=130)
    sm.state('compiled', XS[3], YC, 'COMPILED', 'kept until the stop', w=200)
    sm.start('nt', 'w', 30)

    e = {}
    e['ask'] = [(XS[0] + 85, Y1), (XS[1] - cw / 2.0 - 2, Y1)]
    f.arrow(e['ask'])
    f.text((XS[0] + 85 + XS[1] - cw / 2.0) / 2.0, Y1 - 8, 'asked', 'f-msg', 'middle')
    e['read'] = [(XS[1] + cw / 2.0 + 2, Y1), (XS[2] - cw / 2.0 - 2, Y1)]
    f.arrow(e['read'])
    f.text((XS[1] + XS[2]) / 2.0, Y1 - 8, 'read', 'f-msg', 'middle')
    e['same'] = [(XS[2] + cw / 2.0 + 2, Y1), (XS[3] - cw / 2.0 - 2, Y1)]
    f.arrow(e['same'])
    f.text((XS[2] + XS[3]) / 2.0, Y1 - 8, 'same', 'f-msg', 'middle')
    e['ok'] = [(XS[3], Y1 - ch / 2.0 - 2), (XS[3], YC + 25 + 2)]
    f.arrow(e['ok'])
    f.text(XS[3] + 8, (Y1 + YC) / 2.0 + 4, 'DC_OK', 'f-msg')
    e['unreadable'] = [(XS[1], Y1 + ch / 2.0 + 2), (XS[1], Y2 - 25 - 2)]
    f.arrow(e['unreadable'])
    f.text(XS[1] + 8, (Y1 + Y2) / 2.0 + 4, 'not read', 'f-sub')
    e['changed'] = [(XS[2], Y1 + ch / 2.0 + 2), (XS[2], Y2 - 25 - 2)]
    f.arrow(e['changed'])
    f.text(XS[2] + 8, (Y1 + Y2) / 2.0 + 4, 'differs', 'f-sub')
    e['invalid'] = [(XS[3] - 75, Y1 + ch / 2.0 + 2), (XS[3] - 75, YL - 25 - 2)]
    f.arrow(e['invalid'])
    f.text(XS[3] - 67, (Y1 + Y2) / 2.0 + 4, 'DC_ERR_INVALID', 'f-msg')
    e['full'] = [(XS[3] + 60, Y1 + ch / 2.0 + 2), (XS[3] + 60, Y2 + 20), (XS[3] + 112, Y2 + 20),
                 (XS[3] + 112, YL - 25 - 2)]
    f.arrow(e['full'])
    f.text(XS[3] + 68, (Y1 + Y2) / 2.0 + 4, 'DC_ERR_NO_SPACE', 'f-msg')

    # every outcome is kept: an ask again is answered from it
    f.group(MX, YL + 70, W - 2 * MX, 'kept', 'an outcome other than COMPILED leaves the DDF out of the match')
    jx, jy = MX, YL + 70 + 34
    m = motion.Motion(f, 'ddf-load-states', period=16)
    still1 = 'asked again, DdfLoad_Device answers from what it kept: no file is read twice'
    still2 = 'a refused compile leaves the arena as it was'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))
    m.still(sm.hot('compiled'))

    def go(edge, t, run=0.4):
        m.at(t - run, t, motion.hotEdge(e[edge]))
        m.travel(e[edge], t - run, t)

    def chk(i, t0, t1):
        x = XS[i + 1]
        name, sub = checks[i]
        m.at(t0, t1, motion.rect(x - cw / 2.0, Y1 - ch / 2.0, cw, ch, 'f-now'))
        m.at(t0, t1, motion.text(x - cw / 2.0 + 12, Y1 - 3, name, 'f-aid'))
        m.at(t0, t1, motion.text(x - cw / 2.0 + 12, Y1 + 13, sub, 'f-asub'))

    def say(t0, t1, mono, words):
        m.at(t0, t1, m.text(jx, jy, mono, 'f-msg'), 0)
        m.at(t0, t1, m.text(jx, jy + 20, words, 'f-sub'), 0)

    # a plug's DDF, first asked
    m.at(0, 1.2, sm.hot('nt'))
    say(0, 1.2, 'DdfLoad_Device · a plug\'s DDF', 'a device\'s match names it for the first time')
    go('ask', 1.6)
    chk(0, 1.6, 2.6)
    go('read', 3.0)
    chk(1, 3.0, 4.0)
    go('same', 4.4)
    chk(2, 4.4, 5.4)
    go('ok', 5.8)
    m.at(5.8, 8.0, sm.hot('compiled'))
    say(1.6, 5.8, 'DdfLoad_Device · a plug\'s DDF', 'read, still the text indexed, compiled with the '
        'generic items')
    say(5.8, 8.0, 'COMPILED', 'kept: the device layer may hold pointers into it for the run')
    # a sensor's DDF, edited since the start
    m.at(8.0, 9.0, sm.hot('nt'))
    go('ask', 9.4)
    chk(0, 9.4, 10.4)
    go('read', 10.8)
    chk(1, 10.8, 11.8)
    go('changed', 12.2)
    m.at(12.2, 14.0, sm.hot('changed'))
    say(8.0, 12.2, 'DdfLoad_Device · a sensor\'s DDF', 'its file was edited after the start')
    say(12.2, 14.0, 'CHANGED', 'its length or hash is not the index\'s: left out of the match')
    # the plug's again
    m.at(14.0, 16.0, sm.hot('compiled'))
    say(14.0, 16.0, 'DdfLoad_Device · the plug\'s DDF again', 'a second plug: answered from what is kept, '
        'nothing read')

    ly = f.legend(jy + 56, [('blk', 'an outcome, kept'), ('tag', 'a check'), ('amb', 'the one a match can use')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('ddf-load-states', build, paths=PATHS, symbols=SYMBOLS))
