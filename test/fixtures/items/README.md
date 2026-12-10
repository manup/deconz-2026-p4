# Item fixtures

`setvalue.txt` holds values set on an item, each with the kind of item it is set on:
`String`, `Bool`, `Real` (Double), `Int` (a UInt16) and `Int0to100`, a UInt16 whose item
file gives it the range 0 to 100; `TimeMs`, `TimeMinZ` and `TimeLocal`, time items of the
formats of `state/lastupdated`, `attr/lastseen` and `state/localtime`, the last not served.
`unit.model_item` sets each on a p4 item (`src/model/model_item.h`).

`setvalue-expected.txt` holds, line for line, what p4's rules
(`docs/internal/item-definitions.md` §4) make of it: `ok`, a tab and the value
stored, or `refused`, where a script's setter throws a TypeError.
`test/tools/item_rules.py` wrote it, the rules stated in Python apart from the C, so the
suite holds the C to the rules, not to itself:

    python3 -I test/tools/item_rules.py test/fixtures/items/setvalue.txt > test/fixtures/items/setvalue-expected.txt

Until 2026-11-23 the answers were deCONZ v2's `ResourceItem::setValue` under Qt 6.11.1
(deCONZ commit d35ca41c35b50fef17766b0335b6978dc21815e8), made by a throwaway program
outside this tree, `~/src/deconz/tmp/qt-oracle/setvalue.cpp`; the owner had Qt's
conversions go that day. Of the 434 cases, 131 answer otherwise now: a string into a
Bool, an integer or a Double refused, as a bool into an integer or a Double, NaN and the
infinities, a number past an integer's datatype; a fraction below a half into a Bool
true; a number into a String without an exponent (`100000000`, where Qt wrote `1e+08`);
no Latin-1 space trimmed. `item-definitions.md` §3 says none is set by a DDF's script on
a real device.
