# ZCL fixtures

`strings.txt` holds ZCL character strings (type 0x42), one a line: its octets in hex
after the length octet (`-` for none), a tab and what the case is. Hand-picked cases
come first: ASCII, UTF-8 of two to four octets, Latin-1 at the start, inside and at the
end, its no-break space and soft hyphen, control octets, NULs inside and at the end,
ill-formed UTF-8 (overlong forms, surrogates, leads past U+10FFFF, leads cut short),
and the 120-octet limit. 400 random ones follow, from a fixed seed. `unit.model_zcl`
reads each with `ModelZcl_StringText` (`src/model/model_zcl.h`).

`strings-expected.txt` holds, line for line, what legacy deCONZ makes of each
(deCONZ commit d35ca41c35b50fef17766b0335b6978dc21815e8): `none` where
`ZclAttribute::readFromStream` (`src/lib/zcl.cpp`) refuses it, else `text`, a tab and
the octets a DDF script's `Attr.val` holds, in hex: `ZclAttribute::toString`, through
`qPrintable` into `duk_push_string` (`DJS_GetAttribute`), so up to its first NUL. A
throwaway program outside this tree made it: `~/src/deconz/tmp/qt-oracle/zclstring.cpp`,
`readFromStream`'s branch with its helpers (`U_utf8_codepoint`, `isLikelyLatin1String`,
`latin1ToUtf8Opinionated`) copied as they are, and Qt's own `QString`. On the bench:

    cd ~/src/deconz/tmp/qt-oracle && clang++ -std=c++17 -O1 -w -F"$HOME/Qt/6.11.1/macos/lib" \
        -framework QtCore -Wl,-rpath,"$HOME/Qt/6.11.1/macos/lib" zclstring.cpp -o zclstring && \
        ./zclstring ~/src/deconz-2026-p4/test/fixtures/zcl/strings.txt > strings-expected.txt

**The Qt is the bench's 6.11.1**; legacy builds against Qt 5 by default, whose
`fromUtf8` has not been measured here.

What the answers say, in short:
- Legacy's UTF-8 walk asks of a lead only that its following octets are not 0, so
  `C5 44` (Latin-1 "Å", then "D") passes it, and Qt's `fromUtf8` then makes the lead a
  U+FFFD: Qt replaces the first octet of an ill-formed sequence and reads the next
  again, one U+FFFD an octet, not one for each maximal subpart as the Unicode Standard
  suggests.
- Latin-1 is taken only where the walk fails: an octet of 0x80 to 0xBF where a lead
  should be (`®`, `°`), a lead of 0xF8 and up, or a sequence cut short by the end, as
  `café` in Latin-1, and only when no octet is a control one, tab, newline and return
  aside.
- Anything else is `0x` and the octets in lower case hex.
