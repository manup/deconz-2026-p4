#!/usr/bin/env python3
"""A DDF script compiled once: its text cut into tokens, the tokens into a tree kept with the DDF.

    python3 diagrams/js-pipeline.py          # images/js-pipeline.png
Brief: js-pipeline.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4, textW  # noqa: E402

W = 1072

PATHS = ['src/js/js_lex.h', 'src/js/js_parse.h', 'src/js/js_run.h', 'src/ddf/ddf_compile.c']
SYMBOLS = ['JsLex_Next', 'Js_Compile', 'Js_Run', 'JS_TOK_NAME', 'JS_TOK_PUNCT', 'JS_TOK_NUMBER', 'JS_TOK_END',
           'JsProgram']

SRC = 'Item.val = Math.round(Attr.val / 10)'
TOKENS = [('Item', 'NAME'), ('.', 'PUNCT'), ('val', 'NAME'), ('=', 'PUNCT'), ('Math', 'NAME'), ('.', 'PUNCT'),
          ('round', 'NAME'), ('(', 'PUNCT'), ('Attr', 'NAME'), ('.', 'PUNCT'), ('val', 'NAME'), ('/', 'PUNCT'),
          ('10', 'NUMBER'), (')', 'PUNCT'), ('', 'END')]


def build():
    f = figure.Fig(W, 560, 'A SCRIPT COMPILED ONCE',
                   'when its DDF is compiled: the text cut into tokens, the tokens built into a tree; every run '
                   'walks that tree')
    # the source, one character a column
    cw = textW('x', 'f-id')
    sy = f.top + 34
    f.text(MX, sy - 22, 'THE SOURCE, AN ITEM\'S PARSE EVAL', 'f-cap')
    sx = MX
    f.text(sx, sy, SRC, 'f-id')
    spans = []
    at = 0
    for tok, kind in TOKENS:
        if not tok:
            spans.append((len(SRC), 0))
            continue
        i = SRC.index(tok, at)
        spans.append((i, len(tok)))
        at = i + len(tok)

    # the tokens
    ty = sy + 50
    f.group(MX, ty, W - 2 * MX, 'js_lex', 'JsLex_Next: the next token, its type, where a line ended before it')
    cy = ty + 26
    cx = MX
    chips = []
    for tok, kind in TOKENS:
        label = tok or 'END'
        w = textW(label, 'f-id') + 2 * S2
        w = max(w, textW(kind, 'f-bit') + 8)
        f.rect(cx, cy, w, 28, 'f-tag', rx=1)
        f.text(cx + w / 2.0, cy + 19, label, 'f-id', 'middle')
        f.text(cx + w / 2.0, cy + 44, kind, 'f-bit', 'middle')
        chips.append((cx, w))
        cx += w + 6

    # the tree and the runs
    py = cy + 80
    f.group(MX, py, W - 2 * MX, 'js_parse', 'Js_Compile: a tree of JsNode, or a syntax error at its position')
    by = py + 26
    bw = 300
    f.block(MX, by, bw, 60, 'JsProgram', '12 nodes, in the DDF arena', 'amb')
    f.text(MX, by + 80, 'made once, read-only from then on', 'f-sub')
    rx = MX + bw + 80
    f.arrow([(MX + bw + 2, by + 30), (rx - 2, by + 30)])
    f.text(MX + bw + 40, by + 22, 'each run', 'f-sub', 'middle')
    f.block(rx, by, 300, 60, 'Js_Run', 'walks it, the device layer as host', 'blk')
    f.block(rx + 340, by, W - MX - rx - 340, 60, 'scratch arena', 'the run\'s values', 'blk')
    f.arrow([(rx + 302, by + 30), (rx + 338, by + 30)])

    m = motion.Motion(f, 'js-pipeline', period=len(TOKENS) * 0.6 + 4.0)
    t = 0.6
    for (i, n), (x, w), (tok, kind) in zip(spans, chips, TOKENS):
        if n:
            m.at(t, t + 0.6, motion.rect(sx + i * cw - 1, sy - 15, n * cw + 2, 20, 'f-now', rx=1) +
                 motion.text(sx + i * cw, sy, tok, 'f-aid'), 0)
        m.at(t, t + 0.6, motion.rect(x, cy, w, 28, 'f-now', rx=1) +
             motion.text(x + w / 2.0, cy + 19, tok or 'END', 'f-aid', 'middle'), 0)
        t += 0.6
    m.travel([(MX + 40, cy + 60), (MX + 40, by - 2)], t, t + 0.5)
    m.at(t + 0.5, t + 2.2, motion.rect(MX - 3, by - 3, bw + 6, 66, 'f-now', rx=3), 0.3)
    m.at(t + 0.5, t + 2.2, motion.text(MX + 12, by + 27, 'JsProgram', 'f-aid') +
         motion.text(MX + 12, by + 43, '12 nodes, in the DDF arena', 'f-asub'), 0.3)
    m.travel([(MX + bw + 2, by + 30), (rx - 2, by + 30)], t + 2.2, t + 2.7)
    m.travel([(MX + bw + 2, by + 30), (rx - 2, by + 30)], t + 3.0, t + 3.5)

    ly = f.legend(by + 110, [('tag', 'a token'), ('amb', 'the program, kept with its DDF'),
                             ('blk', 'what each run uses')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('js-pipeline', build, paths=PATHS, symbols=SYMBOLS))
