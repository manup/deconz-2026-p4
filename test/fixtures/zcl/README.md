# ZCL fixtures

`strings.txt` holds ZCL character strings (type 0x42), one a line: its octets in hex
after the length octet (`-` for none), a tab and what the case is. Hand-picked cases
come first: ASCII, UTF-8 of two to four octets, Latin-1 at the start, inside and at the
end, its no-break space and soft hyphen, control octets, NULs inside and at the end,
ill-formed UTF-8 (overlong forms, surrogates, leads past U+10FFFF, leads cut short),
and the 120-octet limit. 400 random ones follow, from a fixed seed. `unit.zcl_codec`
reads each with `ZclCodec_StringText` (`src/zcl/zcl_codec.h`).

`strings-expected.txt` holds, line for line, what deCONZ v2 makes of each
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

**The Qt is the bench's 6.11.1**; deCONZ v2 builds against Qt 5 by default, whose
`fromUtf8` has not been measured here.

What the answers say, in short:
- deCONZ v2's UTF-8 walk asks of a lead only that its following octets are not 0, so
  `C5 44` (Latin-1 "Å", then "D") passes it, and Qt's `fromUtf8` then makes the lead a
  U+FFFD: Qt replaces the first octet of an ill-formed sequence and reads the next
  again, one U+FFFD an octet, not one for each maximal subpart as the Unicode Standard
  suggests.
- Latin-1 is taken only where the walk fails: an octet of 0x80 to 0xBF where a lead
  should be (`®`, `°`), a lead of 0xF8 and up, or a sequence cut short by the end, as
  `café` in Latin-1, and only when no octet is a control one, tab, newline and return
  aside.
- Anything else is `0x` and the octets in lower case hex.

## Octet strings

`octets.txt` holds ZCL octet strings (type 0x41), one a line as `strings.txt` holds its
own: the hand-picked character strings first, then cases of octet strings' own (an
invalid octet before or after a NUL, trailing NULs, leads cut short or followed by a NUL,
up to 255 octets), then 300 random ones from a fixed seed, made by
`~/src/deconz/tmp/qt-oracle/zcloctet-cases.py`. `unit.zcl_codec` reads each with
`ZclCodec_OctetText` (`src/zcl/zcl_codec.h`).

`octets-expected.txt` holds, line for line, what deCONZ v2 makes of each (deCONZ commit
d35ca41c): `ZclAttribute::readFromStream`'s octet string branch, `toString` with
`U_sstream_is_valid_utf8` and its `U_sstream_utf8_codepoint` copied as they are, Qt 6.11.1's
own `QString`, then `qPrintable` into `duk_push_string`, so up to its first NUL:
`~/src/deconz/tmp/qt-oracle/zcloctet.cpp`, built as `zclstring.cpp` is.

What the answers say, in short:
- No Latin-1 step, and no trailing NUL dropped: what the walk refuses is `0x` and every
  octet in hex, NULs included (`ff00` is `0xff00`).
- The walk stops, valid, at the first code point that comes to 0: a NUL, or a sequence
  of no bits such as `c0 40`, whose following octet it never checks; what comes after is
  not walked, and Qt's `fromUtf8` makes the whole of it text up to the first NUL octet.
- A lead whose following octets are there and not 0 passes, whatever they are, and Qt
  makes each octet it cannot read a U+FFFD, as for character strings.

## Xiaomi special reports

`xiaomi.txt` holds the payloads of Report Attributes frames, one a line: their octets
in hex after the ZCL header (`-` for none), a tab, the tag asked (hex), a tab and what
the case is. Hand-picked cases come first: lumi.sensor_ht's 0xff01 report and each of
its tags, attributes before and after the special one, a tag twice, values cut short,
0xff02 structures and 0x00f7 octet strings, arrays, an unknown type. Then every type
octet, 0x00 to 0xff, as tag 5 between tags 1 and 2, which measures how much of the
frame each type takes and which end the walk; then 300 random ones from a fixed seed,
20261118, by `~/src/deconz/tmp/qt-oracle/xiaomitag-cases.py` (run with `python3 -I`).
`unit.function_scripts` runs `xiaomi:special`'s script on each
(`devices/generic/functions/xiaomi_special_report_tag.js`), and compares what it sets
`Attr` to with deCONZ v2's answer, its value as `Attr.val` gives one of that type.

`xiaomi-expected.txt` holds, line for line, what deCONZ v2 finds (deCONZ commit
d35ca41c35b50fef17766b0335b6978dc21815e8, de_web ebb7216d7d254195d72eb2ad4a342ec791374af9):
`none`, or the tag, its type and the octets its value took, in hex (`-` for none), a
string's length octet included. A throwaway program outside this tree made it:
`~/src/deconz/tmp/qt-oracle/xiaomitag.cpp`, `parseXiaomiZclTag` (`device_access_fn.cpp`)
as it is, over the part of `ZclAttribute::readFromStream` (`src/lib/zcl.cpp`) that decides
how far it reads, with `knownDataType` and the lengths of `general.xml`'s data types,
on Qt's own `QDataStream`. On the bench:

    cd ~/src/deconz/tmp/qt-oracle && clang++ -std=c++17 -O1 -w -F"$HOME/Qt/6.11.1/macos/lib" \
        -framework QtCore -Wl,-rpath,"$HOME/Qt/6.11.1/macos/lib" xiaomitag.cpp -o xiaomitag && \
        ./xiaomitag ~/src/deconz-2026-p4/test/fixtures/zcl/xiaomi.txt > xiaomi-expected.txt

What the answers say, in short:
- The walk takes the frame's first 0xff01 character string, 0xff02 structure or 0x00f7
  octet string, whichever it is, and reads its elements to the end of the frame: the
  attribute's own length is not a bound, and an attribute after it is read as tags.
- Before it, only a character string is skipped. Any other attribute leaves the walk
  inside its value, which then misreads the frame.
- A structure's elements are tagged by their index from 0, unless it counts none: then
  every element is tag 0. Its count is no bound either.
- 44 types are read, at Table 2-18's lengths: those of `knownDataType`. Any other type,
  among them the structure, the semi and double precision floats, time of day, date
  and the long strings, ends the walk, as does a value cut short. An array takes the
  rest of the frame, or only its header when it counts none, 0xffff or more than 32.
- The tag asked is found only before the walk ends: tag 0x64 after lumi.sensor_ht's
  40-bit element (0x24, tag 6) is found.
