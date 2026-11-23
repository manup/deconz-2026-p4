#!/usr/bin/env python3
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

"""p4's rules of what an item takes (docs/internals/item-definitions.md section 4), written
apart from the C, which unit.model_item holds to: the answer to each case of
test/fixtures/items/setvalue.txt, a line each, as setvalue-expected.txt holds them.

    python3 -I test/tools/item_rules.py test/fixtures/items/setvalue.txt > test/fixtures/items/setvalue-expected.txt
"""

import decimal
import math
import sys

TEXT_MAX = 128                      # MODEL_ITEM_TEXT_MAX: a String's text is shorter
INT64 = 2 ** 63
SPACES = b" \t\n\x0b\x0c\r"
KINDS = {
    b"String": ("string", None),
    b"Bool": ("bool", None),
    b"Real": ("real", None),
    b"Int": ("int", (0, 65535)),        # the suite's: a UInt16
    b"Int0to100": ("int", (0, 100)),    # a UInt16 whose file gives it 0 to 100
}


def value_of(text):
    """The case's value, as the suite reads it: a bool, a string's octets, or a number."""
    if text == b"true":
        return True
    if text == b"false":
        return False
    if text.startswith(b'"'):
        return text[1:-1]
    if text == b"NaN":
        return math.nan
    if text == b"Infinity":
        return math.inf
    if text == b"-Infinity":
        return -math.inf
    return float(text)


def number_text(x):
    """A finite number as p4's JSON writes it: its shortest digits, in fixed notation."""
    if x == 0:
        return b"0"
    text = format(decimal.Decimal(repr(x)), "f")
    if "." in text:
        text = text.rstrip("0").rstrip(".")
    return text.encode()


def rounded(x):
    """The nearest integer, a half away from zero; None when not finite or out of an int64."""
    if x != x or abs(x) >= INT64:
        return None
    m = abs(x)
    whole = math.floor(m)
    if m - whole >= 0.5:
        whole += 1
    if whole >= INT64:
        return None
    return -whole if x < 0 else whole


def answer(kind, value):
    name, bounds = KINDS[kind]
    if name == "string":
        if isinstance(value, bool):
            text = b"true" if value else b"false"
        elif isinstance(value, bytes):
            text = value.strip(SPACES)
        elif math.isfinite(value):
            text = number_text(value)
        else:
            return "refused"
        if len(text) >= TEXT_MAX:
            return "refused"
        return 'ok\t"' + text.decode("latin-1") + '"'
    if name == "bool":
        if isinstance(value, bytes) or (not isinstance(value, bool) and value != value):
            return "refused"
        return "ok\ttrue" if value != 0 else "ok\tfalse"
    if name == "real":
        if isinstance(value, (bool, bytes)) or not math.isfinite(value):
            return "refused"
        return "ok\t%.17g" % value
    if isinstance(value, (bool, bytes)):
        return "refused"
    n = rounded(value)
    if n is None or n < bounds[0] or n > bounds[1]:
        return "refused"
    return "ok\t%d" % n


def main():
    out = sys.stdout.buffer
    with open(sys.argv[1], "rb") as cases:
        for line in cases:
            line = line.rstrip(b"\n")
            if not line or line.startswith(b"#"):
                continue
            kind, text = line.split(b"\t", 1)
            out.write(answer(kind, value_of(text)).encode("latin-1") + b"\n")


if __name__ == "__main__":
    main()
