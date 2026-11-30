# DDF JavaScript survey

This document lists the JavaScript that the deCONZ v2 DDFs use, so the owner can decide
what a minimal interpreter must cover (G12). It makes no recommendation. All DDFs are
in the deCONZ v2 tree under `src/plugins/de_web/devices/` (761 `.json` and 53 `.js` files
on 2026-11-15).

**Decided** (the owner, 2026-11-15): a minimal interpreter of our own, instead of an
external engine as in deCONZ v2, covering what the DDFs use: ES5 statements and
operators without functions, about 30 built-ins and the host objects. The quirks some
DDFs depend on are reproduced and listed in `ddf-fixes.md`, so those DDFs can be
corrected later; correcting them is not the prototypes' work.
**After reading** you know which syntax, built-ins, host objects and odd behaviour
the DDFs use, and which they never use.

## Summary

- **Must cover:** ES5 statements without functions. That is `var`/`let`/`const`
  (all treated as `var`), `if`/`else`, `for`, `while`, `switch`/`break`, `throw`,
  and expression statements. It must also cover the ES5 operators (`== != === !==`,
  the bitwise ops, `?:`, `+=`, `++`/`--`, `in`), object and array literals with
  indexing, and IEEE doubles with ToInt32 bit ops.
- **Must also cover** about 30 built-ins (Math, String, Number, a few
  string/array methods, `JSON.stringify`, `Date`) and the host objects
  `Item`, `Attr`, `R`, `ZclFrame` and `SrcEp`.
- **Never used:** functions (any kind), `return`, closures, `this`, `try`/`catch`,
  `do`, `continue`, labels, `typeof`, `instanceof`, `delete`, classes and prototypes,
  getters/setters, spread, destructuring, template literals, regex, the comma operator
  and `^`.
- **Must reproduce exactly:** statement completion values, which are the result of
  write, read and matchexpr scripts. It must also reproduce sloppy-mode globals,
  silently ignored writes to getter-only properties, `==` coercions, JS
  number-to-string conversion and `Math.round`.

## 1. Corpus and method

| Source | Count | Distinct texts |
| --- | --- | --- |
| DDF `.json` files | 761, of which 505 contain JS | |
| inline `"eval"` strings (parse 1497, write 360, read 18) | 1875 | 348 |
| `"script"` references (parse 492, write 4) | 496 | 52 of the 53 `.js` files |
| top-level `"matchexpr"` (evaluated with only `R`) | 25 | 15 |

No other key holds JS, and no item has both `eval` and `script`.

Method: Python (`-I`) collected every `eval`, `script` and `matchexpr`. A JS
tokenizer dropped comments and kept strings apart, so a `?` or `/` inside a string
is not counted. Rare hits were read by hand. In the tables, **src** counts distinct
source texts, **ddf** the DDF files whose JS has the feature, and **tok** tokens
over the distinct texts.

Caveats: a generic item (`generic/items/*.json`) counts once, though every item
that inherits its default parse runs it. `generic/items/cap_group_item.json`
points at `../generic/touchlink_commissioning_cluster/1000_get_group_identifiers.js`,
which does not resolve on disk; the bundle loader (`DDF_ResolveBundleParamScript`)
matches by base name, so it is counted as used. No DDF references
`xiaomi/xiaomi_rtczcgq11lm_presenceevent.js`.

deCONZ v2 runs all of it in Duktape 2.7.0 (`device_js/device_js_duktape.cpp`), so
the corpus is the ES5.1 that Duktape accepts. Duktape parses `const` as `var` and
has no `let`, which `DDF_TryCompileAndFixJavascript` rewrites to `var` as text.
No script depends on block scoping. The one redeclared name, `const pl0` in
sibling blocks of `tuya/_TZ3000_TS004F_smart_knob_on.js`, works either way.

## 2. Syntax

| Feature | src | ddf | tok | Example |
| --- | --- | --- | --- | --- |
| `var` / `let` / `const` | 30 / 24 / 44 | 160 / 49 / 116 | 45 / 33 / 117 | `const vmin = 2700` (`xiaomi/xiaomi_battery.js`) |
| `if` / `else` | 171 / 114 | 176 / 101 | 385 / 229 | `if (Attr.val != 65535) { Item.val = Attr.val; }` |
| ternary `?:` | 56 | 114 | 69 | `Item.val = Attr.val > 0 ? 1003: 1001` |
| `switch` / `case` / `default` | 4 / 4 / 1 | 12 | 5 / 38 / 2 | `switch (effect) {` (`philips/fc03_state.js`) |
| `break` | 5 | 13 | 40 | in `switch`, and once in `for` (`ikea/fc7e_tvoc_level.js`) |
| `for` / `while` | 11 / 1 | 44 / 1 | 11 / 1 | `while (v) { r += v & 1; v >>>= 1; }` (`xiaomi/xiaomi_fp300_presence_multi_sensor.json`) |
| `throw new TypeError(…)` | 1 | 1 | 1 | `tuya/_TZ3000_TS004F_smart_knob_group_add.js` |
| `new` (only `Date`, `TypeError`) | 3 | 3 | 5 | `new Date().getTime()` (`ikea/0008_rotaryevent.js`) |
| `in` | 4 | 4 | 4 | `if(ZclFrame.at(0) in t){Item.val=t[ZclFrame.at(0)]}` (`legrand/remote_switch_home_away.json`) |
| object literal | 15 | 16 | 16 | `({ 0: 'off', 1: 'low', … }[Attr.val])` (`owon/ac201.json`) |
| array literal / index `a[i]` | 43 / 45 | 51 / 49 | 51 / 55 | `Item.val = ['hs', 'xy', 'ct', 'xy'][Attr.val]` |
| dot access | 412 | 505 | 1692 | `R.item('config/offset').val` |
| string literal / `+` next to one | 230 / 26 | 280 / 140 | 783 / 57 | `'0.0.0_' + v` |
| `==` / `!=` | 102 / 35 | 93 / 54 | 240 / 40 | `Item.val == 'heat'` |
| `===` / `!==` | 36 / 24 | 49 / 27 | 75 / 39 | `status === 0x0000` |
| `&&` / `\|\|` / `!` | 24 / 7 / 3 | 62 / 11 / 2 | 35 / 9 / 3 | `Item.val = !Attr.val` (`ikea/starkvind_air_purifier.json`) |
| `&` / `\|` / `~` | 34 / 21 / 5 | 157 / 27 / 3 | 74 / 36 / 8 | `val & ~0x02 \| 0x20` (`eurotronic/eurotronic_spzb0001_trv.json`) |
| `<<` / `>>` / `>>>=` | 23 / 23 / 1 | 31 / 123 / 1 | 37 / 36 / 1 | `ZclFrame.at(1) << 8 \| ZclFrame.at(0)` |
| `+ - * /` / `%` | 79 / 69 / 69 / 76 / 1 | 231 / 137 / 176 / 270 / 1 | 147 / 96 / 85 / 85 / 1 | `[Attr.val % 2]` (`wiser/wall_switch_shutter.json`) |
| `+=` / `-=` / `++` / `--` | 10 / 1 / 11 / 2 | 43 / 9 / 44 / 10 | 25 / 9 / 18 / 2 | `s += Number(ZclFrame.at(5 + i)).toString(16);`, `ZclFrame.at(o++)` |
| newline ASI (no `;` at line end) | 23 `.js` | 98 refs | | all of `philips/fc03_state.js` |

Unary `-` occurs 41 times. Hex literals are in 67 sources (110 DDFs) and float
literals in 11 (38). `null`, `undefined`, `true` and `false` are in 5, 3, 24 and 18
sources, and 31 sources have comments. Inline evals that end without `;`
(`Item.val = Attr.val`, `{ Item.val=25 }`) rely on ASI at the end of the input or
before `}`. Some statements continue across lines (`fireangel/0019_swversion.js`
ends lines in `+`, and `ikea/fc7e_tvoc_level.js` has a multi-line array), so the
parser needs spec ASI. A newline must not simply end a statement. No line starts
with `(`, `[`, `+`, `-` or `/` right after a complete statement, so the classic
ASI hazard does not occur.

**Never occur** (tokenizer and grep): functions of any kind (declarations,
expressions, arrows), so no closures; `return`, `do`, `continue`, labels,
`try`/`catch`/`finally`, `for…in`, `for…of`; `typeof`, `instanceof`, `delete`,
`void`, `with`, `this`, `class`, `prototype`; getters/setters, spread,
destructuring, template literals, regex; the comma operator (every comma is in a
call or a literal), `^`, `**`, `??`, `?.`, plain `>>>`; `*=`, `/=`, `%=`, `<<=`,
`>>=`, `&=`, `|=`, `^=`. The `function`, `return`, `try` and `with` hits are all in
comments.

## 3. Built-ins

| Built-in | src | ddf | tok | Example |
| --- | --- | --- | --- | --- |
| `Math.round` | 36 | 98 | 38 | `Math.round(Attr.val / 10)` |
| `Math.max` / `Math.min` | 11 / 7 | 51 / 42 | 13 / 9 | `Math.max(0, Math.min(bat, 100))` |
| `Math.pow` / `Math.log10` | 4 / 3 | 23 / 17 | 4 / 3 | `Math.round(10000 * Math.log10(lux) + 1)` (`generic/illuminance_cluster/lux_to_lightlevel.js`) |
| `Math.floor` / `ceil` / `abs`; `atan` / `sqrt` / `PI` | 2 / 1 / 1; 1 each | 16 / 9 / 1; 1 | 2 / 2 / 1; 3 each | `Math.floor(l)`; `xiaomi/0101_orientation.js` |
| `String(x)` / `Number(x)` | 6 / 8 | 94 / 35 | 11 / 9 | `Item.val = String(Attr.val/100);` |
| `parseInt` / `isNaN` / `String.fromCharCode` | 1 / 1 / 1 | 1 / 1 / 6 | 1 each | `parseInt(Item.val / 100);` (`ubisys/h1.json`) |
| `JSON.stringify` (object with an array of arrays) | 1 | 9 | 1 | `philips/fc03_state.js` |
| `new Date()`, `new Date(str)`, `.getTime()` | 2 | 2 | 4 | `ikea/0008_00_rotaryevent.js` |
| `.toString()` / `.toString(16)` | 25 | 94 | 14 / 21 | `(Attr.val & 0xFF).toString()` |
| `.slice(n)` / `.slice(a,b)` on strings | 16 | 39 | 21 | `('0000' + v).slice(-4)` |
| `.padStart(n, s)` (polyfill, §7.7) | 4 | 24 | 5 | `v.padStart(4, "0")` (`xiaomi/xiaomi_swversion.js`) |
| `.indexOf(x)` | 14 | 22 | 17 | `Far.indexOf(Item.val)` |
| `.toUpperCase` / `.split` / `.join` | 4 / 2 / 2 | 7 / 7 / 2 | 4 / 2 / 2 | `R.item('attr/swversion').val.split('.')[0]` |
| `.push(x)` / `.length` | 2 / 9 | 10 / 18 | 3 / 10 | `error.push("E" + (i + 1))` (`danfoss/danfoss_errorcode.js`) |

**Never used:** `toFixed`, `parseFloat`, `substr`/`substring`,
`charAt`/`charCodeAt`, `replace`, `trim`, `toLowerCase`, `concat`, `includes`; all
`Object.*` and `Array.*`, and `map`/`filter`/`forEach`/`reduce`/`sort`; `RegExp`,
`Boolean`, `isFinite`, `console`, the other `Math` functions, and every `Date`
method but `getTime`. `map` and `exp` occur only as variable names.

## 4. Host objects

They are defined in `device_js_duktape.cpp`. "write" means the member is the target
of an assignment.

| Member | Kind | tok | src | ddf | Note |
| --- | --- | --- | --- | --- | --- |
| `Item.val` write | setter | 379 | 271 | 503 | bool, number or string. Anything else throws `TypeError` |
| `Item.val` read | getter | 176 | 100 | 151 | follows the item type: Int64/UInt64 → string, Double/Array → `TypeError` |
| `Attr.val` read | getter | 381 | 254 | 497 | ZCL type → JS type (§5) |
| `Attr.val` write | no setter | 7 | 6 | 12 | silently ignored (§7.2) |
| `Attr.id` | getter | 6 | 3 | 2 | `Attr.index` and `Attr.dataType` are never used |
| `R.item(s).val` read / write | `RItem` | 84 / 100 | 61 / 41 | 101 / 74 | 55 distinct suffixes |
| `R.item(s)` kept in a variable | `RItem` | 8 | 8 | 3 | `var i = R.item("state/buttonevent"); … i.val = button;` |
| `ZclFrame.at(i)` | method | 117 | 37 | 68 | byte 0..255. `RangeError` when out of range |
| `ZclFrame.cmd` / `.payloadSize` | getter | 16 / 7 | 10 / 7 | 4 / 11 | `ZclFrame.isClCmd` is never used |
| `R.endpoints` (`.length`, `.indexOf`) | getter → array | 10 | 7 | 9 | matchexpr only |
| `R.hasCluster(ep, cl)` | method | 1 | 1 | 9 | matchexpr only (`philips/light_*.json`) |
| `SrcEp` | global int | 5 | 2 | 1 | `dresden_elektronik/lighting_switch_on.js`, `_bri.js` |

Defined but never used: `ClusterId`, `Item.name`, `RItem`, and `Utils.padStart`
and `Utils.log10` (reached only through the polyfill).

Contexts: parse has `Item`, `Attr` (on attribute paths only), `ZclFrame` and
`R`. Write and read have `Item` and `R`, and none of them reads `Attr` or
`ZclFrame`. Matchexpr has only `R`. `SrcEp` and `ClusterId` are always set, to 255
and 0xFFFF when there is no indication.

## 5. Numbers

- **Doubles are needed.** There are 18 float literals (`0.4095`, `2.54`,
  `9.09090909`). `/` appears in 76 sources (270 DDFs), mostly feeding `Math.round`.
  The scripts also use `Math.pow`, `log10`, `atan` and `sqrt`.
  `Item.val = Attr.val / 1000` stores a fraction into the UInt64
  `state/consumption`, and the resource item (C++), not the script, converts it.
- **Bit operations are ToInt32 on doubles.** Shift counts are 0, 1, 2, 3, 4, 6, 8,
  12, 16 and 24, plus two variables. The widest mask is `0xff000000`. Results are
  signed: `v & 0xff000000` (`fireangel/0019_swversion.js`) and
  `ZclFrame.at(8) << 24 | …` (`generic/items/cap_otau_file_version_item.json`) go
  negative when the top byte is 0x80 or more, and `Attr.val << 16 >> 16`
  sign-extends (`xiaomi/0101_orientation.js`). That file also computes `(Attr.val / 0x10000) >> 16` on attribute
  0x0101/0x0508, which looks like a 48-bit value, so ToInt32 must wrap values
  above 2^32. The 48-bit width is **unverified**.
- **No 64-bit integer math.** `Attr.val` turns unsigned ZCL types of up to 64 bits
  into a double, exact only to 2^53, and 56/64-bit signed types into a decimal
  string. No script reads a 64-bit `Item.val`. The UInt64 items
  `state/consumption`, `consumption_2` and `production` are only assigned. The
  largest literal is `0xff000000`.
- **Number-to-string** must be JS ToString (shortest round-trip). It is used by
  `String(Attr.val/100)`, `'…' + number`, `.toString()` (14) and `.toString(16)` (21).
  Radix 16 is applied to integers. **unverified**: whether one is ever negative
  (e.g. `effect.toString(16)`). Duktape's own conversion was not compared with the
  ES algorithm.
- **Rounding:** `Math.round(-2.5)` is -2 (C `round` gives -3), on signed values
  such as temperatures. `parseInt(Item.val / 100)` truncates through a string.

## 6. Size and triviality

| Kind | Distinct | Median tokens | Largest |
| --- | --- | --- | --- |
| inline eval | 348 | 21 | 124 tokens on one line (`xiaomi/xiaomi_fp300_presence_multi_sensor.json`) |
| `.js` file | 53 | 87 | `philips/fc03_state.js`: 138 code lines, 955 tokens, nested `if`, 2 `switch`, `for`, `JSON.stringify` |
| matchexpr | 15 | 10 | 28 tokens: `(R.endpoints.indexOf(0x15) !== -1) && (R.endpoints.indexOf(0x1F) !== -1);` |

Next by size: `xiaomi/xiaomi_cube_gestures.js` (347 tokens),
`philips/0000_capabilities.js` (223), two Tuya knob scripts (198, 183) and
`ikea/fc7e_tvoc_level.js` (177). Every other source is under 150 tokens.

Inline evals by shape (occurrences / distinct):

| Shape | parse | write | read |
| --- | --- | --- | --- |
| exactly `Item.val = Attr.val` (± `;`) | 617 / 2 | | |
| exactly `Item.val` (pass the value through) | | 153 / 2 | |
| `Item.val =` arithmetic of `Attr.val` and constants | 296 / 29 | | |
| another single expression (ternary, `Math.*`, `R.item`, compare) | 359 / 125 | 117 / 38 | 15 / 5 |
| statements or control flow | 225 / 94 | 90 / 50 | 3 / 3 |

770 of 1875 evals (41 %) are trivial, 1066 (57 %) with plain arithmetic. 318 evals
(147 distinct) and the 52 used `.js` files have statements or control flow.

## 7. Behaviour to reproduce exactly

1. **Completion values are the result.** For write, read and matchexpr, the host
   takes the value of the last evaluated statement (`duk_peval_string`).
   84 write/read evals (49 distinct) take it from an `if`:
   `if (Item.val == 'off') { 0 } else if (Item.val == 'heat') { 4 };`. Three write
   scripts end in `if (v >= 0) { v }` (`tuya/tuya_trv_preset_set.js`), a bare
   `mode` (`ikea/starkvind_write_target_mode.js`) and `group_hexstr + name_hexstr;`
   in an `else` (`tuya/_TZ3000_TS004F_smart_knob_group_add.js`).
   If no branch matches, the result is `undefined`. The host turns any result that
   is not a number or a bool into a string, so it gets `"undefined"`, and `null`
   (`fireangel/co_alarm.json`) gives `"null"`. zcl:cmd passes that string to
   `QByteArray::fromHex`. In parse the result is only logged. The work is done by
   the `Item.val` setter.
2. **Writes to `Attr.val`.** 17 write evals do this, e.g.
   `if (Item.val) { Attr.val = 255; } else { Attr.val = 0; }`. `Attr.val` has no
   setter, and the write paths set no attribute. In sloppy mode the put is silently
   ignored, and the assigned value (255) becomes the completion value. These evals
   work only because of that.
3. **Sloppy-mode globals.** Assigning to an undeclared name creates a global: `Far`
   (9 occurrences in Tuya radars), `i` (`danfoss/danfoss_errorcode.js`) and `v`
   (`tuya/tuya_trv_preset_set.js`). Nothing persists between evaluations, because
   `DeviceJs::reset` restores a heap snapshot first.
4. **ReferenceErrors that are reached.** `else { halogen }` and
   `else { previous }` (`moes/Moes_MS-105-M_1_gang_dimmer_module.json`); on the
   UInt8 `config/on/startup`, `Item.val == 'off'` is always false, so `previous`
   is always reached. Also `item.val = … (val & 0xFF)` (`xiaomi/lumi_airmonitor_acn01.json`).
5. **An unknown `R.item(s)` falls back to the current item.** A missing suffix gives
   `ridx = -1`, and `DJS_GetItemIndexHelper` then returns `_djsPriv->ritem`. So
   `R.item('state/humidiy').val = …` (`xiaomi/lumi_airmonitor_acn01.json`) writes
   its own item, `state/humidity_bis`. In matchexpr there is no current item, so
   `.val` on such an `RItem` throws ("item not defined"). The 649 `R.item` calls in
   non-generic DDFs were checked against the items listed in their sub-device,
   not counting `attr/*` and `state/lastupdated`. 21 name an item that is not
   listed. Only `state/humidiy` is certainly absent at runtime, because deCONZ v2 C++
   may add unlisted items. 20 of the 21 are `fc03_state.js` branches, guarded by
   mode bits, on white or ambiance Philips lights (`state/gradient`, `colormode`,
   `x`, `y`, `ct`). **unverified**: whether those items exist there and whether the
   branches run.
6. **Loose equality and key coercion.**
   - bool `==` number: `Item.val == 1 ? 1 : 0` on Bool items (19). Tuya bool
     datapoints give a bool `Attr.val`, and 51 tuya parse evals compare it with
     `== 0/1`; **unverified** how many of those are bool (known only at runtime).
   - number `==` string: `Attr.id == '0x014F'` (`xiaomi_fp300…`, hex ToNumber);
     UInt8 `Item.val == 'off'` (always false); string `>=` number in
     `R.item('attr/swversion').val.split('.')[0] >= 24` (`ikea/blind.json`).
   - keys: `({ true: 0, false : 2 }[Item.val])` (`wiser/wall_switch_shutter.json`),
     `{0: 'off', …}[Attr.val]`, `ZclFrame.at(0) in t` with keys like `'247'`. An
     out-of-range index gives `undefined`, and assigning that to `Item.val` throws.
     `switch` compares with `===`.
7. **`padStart` is a polyfill**, because Duktape 2.7 has none. It calls
   `Utils.padStart`, which throws on an empty string or a length over 32.
8. **Strings cross the host as Latin-1.** The setter copies a string with
   `QLatin1String`, and results are read back as UTF-8. All literals are ASCII.
   **unverified**: the format of an octet-string `Attr.val` (`ZclAttribute::toString`
   is in the deCONZ library).
9. **Dates.** `new Date(R.item('state/lastupdated').val)` parses
   `yyyy-MM-ddTHH:mm:ss.zzz`, which has no zone. Duktape's ISO parser
   (`duk__parse_string_iso8601_subset`) reads a missing offset as UTC, and the value
   is UTC. An ES2015-conforming parser would take local time. `new Date()` needs the
   wall clock.
10. **The `let` rewrite is textual.** It runs only after a failed compile and
    replaces any `let` after a space or `(`, inside strings and comments too. No
    source is affected.
