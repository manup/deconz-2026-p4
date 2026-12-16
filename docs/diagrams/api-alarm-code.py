#!/usr/bin/env python3
"""The alarm system's code: kept as an scrypt string of its own parameters and salt, and checked
by deriving the key again with what that string says.

    python3 diagrams/api-alarm-code.py          # images/api-alarm-code.png
Brief: api-alarm-code.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S2, S4  # noqa: E402

W = 1072

PATHS = ['src/crypto/crypto_scrypt.c', 'src/crypto/crypto.h', 'src/core/core_actor.c',
         'src/alarm/alarm.c']
SYMBOLS = ['Crypto_ScryptHashRandomSalt', 'Crypto_ScryptVerify', 'CORE_ACTOR_ALARM_SCRYPT_N', 'CORE_ACTOR_ALARM_SCRYPT_R',
           'CORE_ACTOR_ALARM_SCRYPT_P', 'CORE_ACTOR_ALARM_SALT_OCTETS', 'CRYPTO_SCRYPT_KEY_OCTETS', 'code0']

# the kept string's fields: (name, sub, width, its first character)
FIELDS = [('$scrypt', None, 120, '0'), ('$N=1024', None, 130, '7'), ('$r=8', None, 90, '14'),
          ('$p=16', None, 100, '18'), ('$<salt>', '22 characters', 200, '23'),
          ('$<key>', '86 characters', 384, '46')]
BH = 50


def build():
    f = figure.Fig(W, 700, 'THE CODE, KEPT AND CHECKED',
                   'never kept itself: a key derived of it, with the parameters and salt it was derived with')
    m = motion.Motion(f, 'api-alarm-code', period=13)

    # set: the code and a fresh salt into scrypt, its key written into the kept string
    y1 = f.top + 8
    f.text(MX, y1 + 10, 'SET, BY PUT …/config', 'f-cap')
    y1 += 22
    code = (MX, y1, 200)
    salt = (MX, y1 + 62, 200)
    sx, sy, sw = 300, y1 + 31, 200
    kx, kw = 576, 230
    f.block(code[0], code[1], code[2], BH, 'code0', 'as the PUT sent it')
    f.block(salt[0], salt[1], salt[2], BH, 'salt', '16 random octets')
    f.block(sx, sy, sw, BH, 'scrypt', 'N 1024, r 8, p 16')
    f.block(kx, sy, kw, BH, 'key', '64 octets, in base64url')
    e_code = [(MX + 200, y1 + BH / 2.0), (262, y1 + BH / 2.0), (262, sy + 18), (sx - 2, sy + 18)]
    e_salt = [(MX + 200, salt[1] + BH / 2.0), (262, salt[1] + BH / 2.0), (262, sy + 32), (sx - 2, sy + 32)]
    e_key = [(sx + sw, sy + BH / 2.0), (kx - 2, sy + BH / 2.0)]
    f.line(e_code, 'f-out', 'ink')
    f.line(e_salt, 'f-out', 'ink')
    f.arrow(e_key)

    # the kept string
    ys = salt[1] + BH + 56
    kc = kx + kw / 2.0
    e_keep = [(kc, sy + BH), (kc, ys - 30), (MX + 512, ys - 30), (MX + 512, ys - 14)]
    f.line(e_keep, 'f-out', 'ink')
    f.text(kc + S2, sy + BH + 20, 'written whole, with what it was derived of', 'f-sub')
    f.fits('written whole, with what it was derived of', 'f-sub', W - MX - kc - S2, 'the keep arrow')
    xs = [MX]
    for fld in FIELDS:
        xs.append(xs[-1] + fld[2])
    figure.strip(f, MX, ys, [(n, s, w, 'blk', off) for n, s, w, off in FIELDS], 1, h=BH)
    f.text(W - MX, ys - 4, 'the secrets row, as deCONZ v2 keeps it', 'f-sub', 'end')

    def field(i, kind='now'):
        n, s, w, _ = FIELDS[i]
        x = xs[i]
        out = motion.rect(x, ys, w, BH, 'f-now')
        if s:
            out += motion.text(x + w / 2.0, ys + BH / 2.0 - 3, n, 'f-aid', 'middle')
            out += motion.text(x + w / 2.0, ys + BH / 2.0 + 13, s, 'f-asub', 'middle')
        else:
            out += motion.text(x + w / 2.0, ys + BH / 2.0 + 4.5, n, 'f-aid', 'middle')
        return out

    # checked: what the string says read back, the key derived again of the code sent
    y3 = ys + BH + 64
    f.text(MX, ys + BH + 30, 'CHECKED', 'f-cap')
    bus = y3 - 18
    cs = [xs[i] + FIELDS[i][2] / 2.0 for i in (1, 2, 3, 4)]
    reads = [[(c, ys + BH), (c, bus)] for c in cs]
    for r in reads:
        f.line(r, 'f-out')
    f.line([(cs[0], bus), (cs[-1], bus)], 'f-out')
    e_read = [(sx + sw / 2.0, bus), (sx + sw / 2.0, y3 - 2)]
    f.arrow(e_read)
    f.text(cs[-1] + S2, bus - 4, 'read back', 'f-sub')
    cx = 836
    cw = W - MX - cx
    f.block(MX, y3, 200, BH, 'code0', 'of an arm, or a keypad\'s Arm')
    f.block(sx, y3, sw, BH, 'scrypt', 'with what the string says')
    f.block(kx, y3, kw, BH, 'a key again', 'of the code sent')
    f.block(cx, y3, cw, BH, 'the same key?', 'yes: the system\'s code', 'amb')
    e_code2 = [(MX + 200, y3 + BH / 2.0), (sx - 2, y3 + BH / 2.0)]
    e_key2 = [(sx + sw, y3 + BH / 2.0), (kx - 2, y3 + BH / 2.0)]
    e_cmp = [(kx + kw, y3 + BH / 2.0), (cx - 2, y3 + BH / 2.0)]
    kept = xs[5] + FIELDS[5][2] / 2.0 + 60
    e_kept = [(kept, ys + BH), (kept, y3 - 2)]
    for e in (e_code2, e_key2, e_cmp, e_kept):
        f.arrow(e)

    # motion: the set, its key written; then a check, each field read in turn
    def go(pts, t0, t1):
        m.at(t0, t1 + 0.4, motion.hotEdge(pts))
        m.travel(pts, t0, t1)

    go(e_code, 0.4, 1.0)
    go(e_salt, 0.4, 1.0)
    m.at(1.0, 2.2, motion.rect(sx, sy, sw, BH, 'f-now') +
         motion.text(sx + 12, sy + BH / 2.0 - 3, 'scrypt', 'f-aid') +
         motion.text(sx + 12, sy + BH / 2.0 + 13, 'N 1024, r 8, p 16', 'f-asub'))
    go(e_key, 2.2, 2.7)
    go(e_keep, 2.9, 3.6)
    for i in range(6):
        m.at(3.6 + i * 0.25, 5.4, field(i))
    for i, r in enumerate(reads):
        t = 6.0 + i * 0.7
        m.at(t, t + 0.7, field(i + 1))
        go(r, t, t + 0.4)
    go(e_read, 8.8, 9.2)
    go(e_code2, 8.8, 9.2)
    go(e_key2, 9.6, 10.0)
    m.at(10.1, 12.6, field(5))
    go(e_kept, 10.1, 10.6)
    go(e_cmp, 10.1, 10.6)
    m.at(10.7, 12.6, motion.rect(cx, y3, cw, BH, 'f-now') +
         motion.text(cx + 12, y3 + BH / 2.0 - 3, 'the same key?', 'f-aid') +
         motion.text(cx + 12, y3 + BH / 2.0 + 13, 'yes: the system\'s code', 'f-asub'))

    ly = f.legend(y3 + BH + 34, [('blk', 'a value or a step'), ('amb', 'the verdict'),
                                 ('out', 'what goes into what')])
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('api-alarm-code', build, paths=PATHS, symbols=SYMBOLS))
