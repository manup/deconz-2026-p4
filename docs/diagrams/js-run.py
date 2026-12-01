#!/usr/bin/env python3
"""One run of a parse script: built-ins answered inside, every Item and Attr access a host call.

    python3 diagrams/js-run.py --root <p4>     # images/js-run.png
Brief: js-run.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import S2, S4  # noqa: E402

W = 1000
SCRIPT = 'Item.val = Math.round(Attr.val / 10)'

PATHS = ['src/device/device_parse.c', 'src/js/js_run.c', 'src/js/js_native.c']
SYMBOLS = ['Js_Run', 'attrGet', 'itemSet', 'Arena_Rewind']


def build():
    f = figure.Fig(W, 1000, 'ONE RUN', 'a parse script, ' + SCRIPT + ', for an attribute report of 2700')
    seq = figure.Seq(f, {'dev': (190, 'device layer', 'the caller and the host'),
                         'nat': (540, 'js_native', 'built-ins, host objects'),
                         'run': (850, 'js_run', 'walks the tree')},
                     f.top + S2, head_w=210)
    seq = motion.Replay(seq)

    seq.msg('dev', 'run', 'Js_Run(program, host, scratch)', 'a parse: Item, Attr and ZclFrame exist')
    seq.msg('run', 'nat', 'get Attr.val')
    seq.msg('nat', 'dev', 'attrGet("val")', 'asked now, nothing is cached', amber=True)
    seq.msg('dev', 'nat', '2700', 'the attribute as the frame carried it', back=True)
    seq.msg('nat', 'run', '2700', back=True)
    seq.self_msg('run', '2700 / 10 = 270', side='left')
    seq.msg('run', 'nat', 'call Math.round(270)')
    seq.msg('nat', 'run', '270', 'a built-in: answered inside', back=True)
    seq.msg('run', 'nat', 'set Item.val = 270')
    seq.msg('nat', 'dev', 'itemSet(Item, 270)', 'a refusal becomes a TypeError', amber=True)
    seq.msg('dev', 'nat', 'DC_OK', 'the item takes the value', back=True)
    seq.msg('run', 'dev', 'DC_OK, result 270', 'or DC_ERR_INVALID and the error', back=True)
    seq.self_msg('dev', 'read result and error', 'then Arena_Rewind(scratch)', side='right')
    end = seq.end()

    ly = f.legend(end + 30, [('out', 'a call'), ('back', 'its answer'),
                             ('now', 'a host callback into the device layer')])
    m = motion.Motion(f, 'js-run', period=16)
    seq.play(m, step=1.1)
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('js-run', build, paths=PATHS, symbols=SYMBOLS))
