#!/usr/bin/env python3
"""The language the DDFs write: the keywords taken and those refused, and when each failure shows.

    python3 diagrams/js-keywords.py          # images/js-keywords.png
Brief: js-keywords.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S4, textW  # noqa: E402

W = 1072

PATHS = ['src/js/js_lex.h', 'src/js/js_parse.c', 'src/js/js_native.c']
SYMBOLS = ['JS_KW_UNSUPPORTED', 'Js_Compile', 'Js_Run', 'JS_ERROR_SYNTAX', 'JS_ERROR_TYPE']

TAKEN = ['var', 'let', 'const', 'if', 'else', 'for', 'while', 'switch', 'case', 'default', 'break', 'throw',
         'new', 'true', 'false', 'null', 'in']
REFUSED = ['do', 'continue', 'function', 'return', 'try', 'catch', 'finally', 'typeof', 'instanceof', 'delete',
           'void', 'this', 'with', 'class', 'debugger']


def chips(f, y, words, kind):
    x = MX
    for w in words:
        cw = textW(w, 'f-id') + 2 * S2
        if x + cw > W - MX:
            x, y = MX, y + 34
        if kind == 'gap':
            f.rect(x + 0.75, y + 0.75, cw - 1.5, 24 - 1.5, 'f-gap', rx=1)
        else:
            f.rect(x, y, cw, 24, 'f-tag', rx=1)
        f.text(x + S2, y + 16.5, w, 'f-id')
        x += cw + 8
    return y + 24


def build():
    f = figure.Fig(W, 520, 'THE LANGUAGE A DDF WRITES',
                   'what the DDFs use, let and const too; a keyword they must not use is refused when the DDF is compiled')
    y = f.top + 20
    f.group(MX, y, W - 2 * MX, 'taken', '\'let\' and \'const\' declare as \'var\' does')
    y = chips(f, y + 18, TAKEN, 'tag')
    y += 40
    f.group(MX, y, W - 2 * MX, 'refused', 'after JS_KW_UNSUPPORTED: a syntax error at its position, never read as a name')
    y = chips(f, y + 18, REFUSED, 'gap')

    # when each failure shows
    y += 48
    f.group(MX, y, W - 2 * MX, 'when it fails', '')
    by = y + 22
    bw = (W - 2 * MX - 40) / 2.0
    f.block(MX, by, bw, 60, 'function f() { ... }', 'Js_Compile: the DDF loads without that program')
    f.block(MX + bw + 40, by, bw, 60, 'R.item(\'x\').val.toLowerCase()', 'compiles; a missing built-in fails '
            'when called')
    f.text(MX, by + 80, 'at the DDF\'s compile, once', 'f-cap')
    f.text(MX + bw + 40, by + 80, 'at each run that reaches it, a TypeError', 'f-cap')
    ly = f.legend(by + 116, [('tag', 'a keyword the DDFs use'), ('gap', 'a keyword refused')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('js-keywords', build, paths=PATHS, symbols=SYMBOLS))
