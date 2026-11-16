# Item fixtures

`setvalue.txt` holds values a DDF script sets with `Item.val = …`, each with the kind
of item it is set on: `String`, `Bool`, `Real` (Double), `Int` (UInt8 to Int32, and the
64-bit types, which legacy sets the same way) and `Int0to100`, an integer item whose
descriptor has the range 0 to 100. `unit.model_item` sets each on a p4 item
(`src/model/model_item.h`).

`setvalue-expected.txt` holds, line for line, what legacy deCONZ's
`ResourceItem::setValue` (`src/plugins/de_web/resource.cpp`, deCONZ commit
d35ca41c35b50fef17766b0335b6978dc21815e8) makes of it: `ok`, a tab and the value
stored, or `refused` where `setValue` returns false and the script's setter throws a
TypeError. A throwaway program outside this tree made it:
`~/src/deconz/tmp/qt-oracle/setvalue.cpp`, which follows `setValue`'s branches for
those kinds with Qt's own `QVariant`, given what `DJS_SetItemVal` gives it (a `bool`, a
`QVariant(double)` for a number, a `QString` from `QLatin1String` for a string). On the
bench, `~/src/deconz/tmp/qt-oracle/build.sh setvalue.txt > setvalue-expected.txt`
rebuilds it and answers again.

**The Qt is the bench's 6.11.1; legacy builds against Qt 5 by default**
(`QT_VERSION_MAJOR`, and `build-macos.sh` takes `qt@5`). The answers are Qt 6's: where
Qt 5's `QVariant` converts otherwise, rounding or `toBool` of a double among them, legacy
on Qt 5 differs, and nothing here has measured it. Out of the 64-bit range, a double's
conversion to an integer is undefined in Qt; the answers are arm64's, which saturates.

What the answers say, in short:
- **Bool:** a number is true when it rounds to an integer other than 0, so 0.1 and NaN
  are false; a string is false when it is empty, `"0"` or `"false"` in any case.
- **Int:** a number rounds to the nearest, a half away from zero, then keeps its low
  32 bits (4294967296 is 0); a string is base 10, with a sign, trimmed of ASCII spaces
  only (a Latin-1 0xA0 or 0x85 refuses it); the range comes after.
- **Real:** a string as `QString::toDouble` reads it, trimmed of Latin-1's spaces too
  (0xA0, 0x85), `inf` and `nan` too.
- **String:** a number as `QString::number(d, 'g', shortest)` writes it, plain or with
  an exponent of two digits at least, whichever is shorter (100000 is `"1e+05"`); then
  trimmed.
