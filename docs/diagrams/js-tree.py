#!/usr/bin/env python3
"""A run walks the tree: each node's value from its children's, host objects asked as they are reached.

    python3 diagrams/js-tree.py          # images/js-tree.png
Brief: js-tree.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/js/js_parse.h', 'src/js/js_run.c', 'src/js/js_native.c']
SYMBOLS = ['JS_NODE_PROGRAM', 'JS_NODE_EXPRESSION', 'JS_NODE_ASSIGN', 'JS_NODE_MEMBER', 'JS_NODE_NAME',
           'JS_NODE_CALL', 'JS_NODE_BINARY', 'JS_NODE_NUMBER', 'JsNative_Global', 'attrGet', 'itemSet']

NW, NH = 150, 44
LY = 68
# key: (column x centre, level, kind, text, value, its parent, is a host call)
N = {
    'prog': (536, 0, 'PROGRAM', '', 'result 270', None, False),
    'expr': (536, 1, 'EXPRESSION', '', '270', 'prog', False),
    'asgn': (536, 2, 'ASSIGN', '=', '270, itemSet', 'expr', True),
    'mitem': (250, 3, 'MEMBER', '.val', 'Item.val', 'asgn', False),
    'nitem': (250, 4, 'NAME', 'Item', 'host Item', 'mitem', False),
    'call': (730, 3, 'CALL', '', '270', 'asgn', False),
    'mround': (570, 4, 'MEMBER', '.round', 'round', 'call', False),
    'nmath': (570, 5, 'NAME', 'Math', 'Math', 'mround', False),
    'bin': (880, 4, 'BINARY', '/', '270', 'call', False),
    'mattr': (760, 5, 'MEMBER', '.val', '2700, attrGet', 'bin', True),
    'nattr': (760, 6, 'NAME', 'Attr', 'host Attr', 'mattr', False),
    'num': (960, 5, 'NUMBER', '10', '10', 'bin', False),
}
# the order a run reaches each node's value: children before their parent, left before right
ORDER = ['nitem', 'mitem', 'nmath', 'mround', 'nattr', 'mattr', 'num', 'bin', 'call', 'asgn', 'expr', 'prog']
WORDS = {
    'nitem': ('Item', 'JsNative_Global: the host\'s Item, no data of its own'),
    'mitem': ('Item.val', 'a reference to set, not read'),
    'nmath': ('Math', 'a built-in, answered inside the module'),
    'mround': ('Math.round', 'the method, with its object'),
    'nattr': ('Attr', 'the host\'s Attr'),
    'mattr': ('Attr.val = 2700', 'attrGet: asked of the device layer now, nothing cached'),
    'num': ('10', 'a constant of the tree'),
    'bin': ('2700 / 10 = 270', 'js_run divides itself'),
    'call': ('Math.round(270) = 270', 'a built-in call'),
    'asgn': ('Item.val = 270', 'itemSet: the item changes at once'),
    'expr': ('270', 'the statement\'s value'),
    'prog': ('result 270', 'the last statement\'s value: the run\'s result'),
}


def build():
    f = figure.Fig(W, 700, 'A RUN WALKS THE TREE',
                   'Item.val = Math.round(Attr.val / 10) for a report of 2700: each node\'s value from its '
                   'children\'s, in this order')
    y0 = f.top + 10

    def box(k):
        x, lv = N[k][0], N[k][1]
        return x - NW / 2.0, y0 + lv * LY

    for k, (x, lv, kind, text, val, parent, host) in N.items():
        if parent:
            px, py = box(parent)
            bx, by = box(k)
            f.line([(N[parent][0], py + NH), (N[parent][0], py + NH + 12), (x, py + NH + 12), (x, by)], 'f-rule')
    for k, (x, lv, kind, text, val, parent, host) in N.items():
        bx, by = box(k)
        f.block(bx, by, NW, NH, kind + (' ' + text if text else ''), val, kind='blk', center=True)
    for i, k in enumerate(ORDER):
        bx, by = box(k)
        host = N[k][6]
        f.text(bx - 6, by + NH / 2.0 + 4, str(i + 1), 'f-bit', 'end')
        if host:
            f.rect(bx, by, 4, NH, 'f-now', rx=0)

    ry = y0 + 7 * LY + 10
    f.group(MX, ry, W - 2 * MX, 'the run', 'Js_Run, js_run.c')
    jx, jy = MX, ry + 34
    m = motion.Motion(f, 'js-tree', period=len(ORDER) * 1.1 + 2.0)
    still1 = 'Attr.val and Item.val are calls into the device layer at the moment the run reaches them'
    still2 = 'a run that nests its evaluation deeper than 64 is ended, as one that takes too many steps'
    f.fits(still1, 'f-msg', W - 2 * MX, 'the still readout')
    f.fits(still2, 'f-sub', W - 2 * MX, 'the still readout')
    m.still(motion.text(jx, jy, still1, 'f-msg'))
    m.still(motion.text(jx, jy + 20, still2, 'f-sub'))

    t = 0.6
    for k in ORDER:
        bx, by = box(k)
        x, lv, kind, text, val, parent, host = N[k]
        label = kind + (' ' + text if text else '')
        m.at(t, t + 1.1, motion.rect(bx, by, NW, NH, 'f-now') +
             motion.text(x, by + NH / 2.0 - 3, label, 'f-aid', 'middle') +
             motion.text(x, by + NH / 2.0 + 13, val, 'f-asub', 'middle'))
        m.at(t, t + 1.1, m.text(jx, jy, WORDS[k][0], 'f-msg'), 0)
        m.at(t, t + 1.1, m.text(jx, jy + 20, WORDS[k][1], 'f-sub'), 0)
        t += 1.1

    ly = f.legend(jy + 56, [('blk', 'a JsNode, its kind and text'), ('now', 'a call into the device layer')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('js-tree', build, paths=PATHS, symbols=SYMBOLS))
