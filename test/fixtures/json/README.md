# JSON fixtures

`cases.txt` holds the values p4's JSON writer (`src/json/json_write.h`) is compared with
deCONZ v2's on, one a line: its kind, a tab, the value, a tab and what the case is.

- `double`: the 64 bits of an IEEE 754 double in hex. Hand-picked cases come first:
  zero and -0, integers to 2^64, the powers of ten where notations change, the largest,
  the smallest normal and subnormal, NaN and the infinities. Then 200 random bit
  patterns, 100 random values of moderate size and 40 random integers.
- `string`: UTF-8 octets in hex (`-` for none): ASCII, the escaped characters, every
  control, UTF-8 of one to four octets, ill-formed sequences (lone and cut short,
  overlong, surrogates, past U+10FFFF, 0xff), Latin-1, byte order marks. Then 150
  strings of random pieces of those and 100 of random octets.
- `keys`: the keys of an object in hex, comma separated, given in an order of their
  own: ids as text, case, prefixes, a Latin letter, the code points past the
  surrogates. Then 60 random sets.

The random ones come from a fixed seed, 20261118, by
`~/src/deconz/tmp/qt-oracle/jsonout-cases.py` (run with `python3 -I`).

`expected.txt` holds, line for line, the octets deCONZ v2 writes for each, in hex
(de_web ebb7216d7d254195d72eb2ad4a342ec791374af9): `Json::serialize` (`json.cpp`) of a
`QVariant` holding the double, the `QString` that `QString::fromUtf8` makes of the
octets, or a `QVariantMap` with each key and the value 0. A throwaway program outside
this tree made it: `~/src/deconz/tmp/qt-oracle/jsonout.cpp`, `serialize`'s branches and
`sanitizeString` copied as they are, on Qt's own `QVariant`, `QString` and `QMap`. On the
bench:

    cd ~/src/deconz/tmp/qt-oracle && clang++ -std=c++17 -O1 -w -F"$HOME/Qt/6.11.1/macos/lib" \
        -framework QtCore -Wl,-rpath,"$HOME/Qt/6.11.1/macos/lib" jsonout.cpp -o jsonout && \
        ./jsonout ~/src/deconz-2026-p4/test/fixtures/json/cases.txt > expected.txt

**The Qt is the bench's 6.11.1**, which the bench's deCONZ v2 build links too
(`~/src/deconz/build-p3`); deCONZ v2 builds against Qt 5 by default, which has not been
measured here.

What the answers say, in short:
- A double is written in fixed notation with the fewest digits that read back as it,
  never with an exponent: 1e21 as 22 digits, 5e-324 as 324 decimals; -0 as `0`; NaN as
  `nan` and the infinities as `inf` and `-inf`, which no JSON parser takes.
- Text: `\\`, `\"`, `\b`, `\f`, `\n`, `\r` and `\t` are escaped; every other control,
  NUL among them, is written as it is, which no strict parser takes; `/` and U+2028
  are not escaped.
- `fromUtf8` drops a leading byte order mark, only the first, and makes every octet of
  an ill-formed sequence a U+FFFD of its own: `E2 82` is two, not one maximal subpart.
- A map's keys come in the order of their UTF-16 code units: U+1F600 (`D83D DE00`)
  before U+E000 and U+FFFF; `"10"` before `"2"`.

`unit.json_write` writes each case and requires deCONZ v2's octets, but where deCONZ v2 writes
what no parser takes: there it requires `\u00xx` for a control and `null` for NaN and
the infinities (`docs/internal/http-parity.md`).
