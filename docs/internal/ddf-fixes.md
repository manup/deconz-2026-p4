# DDF fixes for later

DDFs that work in deCONZ v2 only through a quirk of its JavaScript engine, and
that p4's own interpreter therefore reproduces (`ddf-js-survey.md`, decided). Each is a DDF to
correct once the prototypes are past; none is changed now. The evidence is
`ddf-js-survey.md` §7; paths are under deCONZ v2's `src/plugins/de_web/devices/`.
**After reading** you know which quirks the interpreter must keep, and which DDFs to
fix so that it need not.

| Quirk the DDF leans on | Where | The fix in the DDF |
| --- | --- | --- |
| The result of a write or read is the completion value of an `if`, `undefined` when no branch matches | 84 write/read evals (49 distinct), e.g. `if (Item.val == 'off') { 0 } else if …`; `tuya/tuya_trv_preset_set.js`, `ikea/starkvind_write_target_mode.js`, `tuya/_TZ3000_TS004F_smart_knob_group_add.js` | an expression that always has a value, or a final `else` |
| `Attr.val = 255` in a write eval: ignored, since `Attr.val` has no setter, and the value becomes the result | 17 write evals, e.g. `if (Item.val) { Attr.val = 255; } else { Attr.val = 0; }` | the value itself: `Item.val ? 255 : 0` |
| Assigning an undeclared name makes a global | `Far` in 9 Tuya radar evals, `i` in `danfoss/danfoss_errorcode.js`, `v` in `tuya/tuya_trv_preset_set.js` | declare it with `var` |
| A name that does not exist is reached, and throws | `halogen`, `previous` in `moes/Moes_MS-105-M_1_gang_dimmer_module.json` (`previous` always, as `Item.val == 'off'` on a UInt8 is never true); `item.val` and `val` in `xiaomi/lumi_airmonitor_acn01.json` | the intended value or item |
| `R.item()` of an item the resource lacks falls back to the current one | `R.item('state/humidiy')` in `xiaomi/lumi_airmonitor_acn01.json` writes `state/humidity_bis` | `state/humidity` |
| Loose `==` across types | bool `==` 1 on Bool items (19); `Attr.id == '0x014F'` (xiaomi FP300, a hex string read as a number); `Item.val == 'off'` on a UInt8; `…split('.')[0] >= 24` in `ikea/blind.json` | compare like with like |
| An object indexed with a bool or a number as its key | `({ true: 0, false: 2 }[Item.val])` in `wiser/wall_switch_shutter.json`; `{0: 'off', …}[Attr.val]` | an `if`, or a `switch` |
| `null` as a result becomes the text `"null"` | `fireangel/co_alarm.json` | a value the write path expects |
| An `R.item()` used as a number, without `.val`: NaN, so the bit read is always 0 | `(R.item('config/hostflags') >> 3) & 0x01` in `eurotronic/eurotronic_spzb0001_trv.json` | `R.item('config/hostflags').val` |
| `padStart` is deCONZ v2's polyfill: a missing fill is a TypeError (the polyfill hands `Utils.padStart` an undefined one), a length over 32 too | every DDF gives a fill and pads to at most 4 (`unit.js` has the edges) | none needed; `padStart` is ES2017 once the engine has it |

Defects outside the JavaScript, which deCONZ v2 meets by leaving a report out, and p4
leaves out the same way:

| What the DDF says | Where | The fix in the DDF |
| --- | --- | --- |
| A report's `max` of 84600, past ZCL's 16-bit interval: the report is left out | `third_reality/3RSB22BZ_smart_button.json` | at most 65535 |
| A report's `change` as a JSON number: deCONZ v2 reads it as text, finds none, and leaves the report out | 8 reports in `mli/zbt-extendedcolor.json` | the change as a hex string, as every other DDF writes it |

Script logic that is wrong in deCONZ v2 too, which p4 reproduces as it runs the script:

| What the DDF says | Where | The fix in the DDF |
| --- | --- | --- |
| `state/power_divisor`'s eval divides `state/power` again each time the divisor is read or reported, so once the divisor is known, a Read Attributes Response with power and divisor leaves the power at a tenth of what `state/power`'s own eval made of it (40 → 4 → 0 W on the plug of `sim.model`) | `ledvance/ledvance_plug_eu_em_t.json`, `ikea/inspelning_smart_plug.json` | the divisor's eval sets the divisor only; the power's eval divides |

Ranges that hold only by how deCONZ v2 reads them:

| What the DDF says | Where | The fix in the DDF |
| --- | --- | --- |
| A generic item's `range` as JSON numbers, which deCONZ v2 reads with `range.at(0).toString().toDouble()`: a number's `toString()` is empty, so no generic item's range is ever checked; the ranges that are come from `resource.cpp`'s descriptor table (32, battery 0 to 100 among them) | the 22 generic items with a `range` | none in the DDF: deCONZ v2's reader is what is wrong. p4's own item files carry the table's ranges and are read as numbers (`item-definitions.md` §4); the 12 ranges deCONZ v2 never checked are checked |

Script names and keywords that hold only by how deCONZ v2 loads a DDF:

| What the DDF says | Where | The fix in the DDF |
| --- | --- | --- |
| A generic item's `script` is relative to the DDF that takes the item, not to the item's own file, since deCONZ v2 reads scripts after the merge (`DDF_LoadScripts`) | `generic/items/cap_group_item.json` (`../generic/touchlink_commissioning_cluster/…`), right only for DDFs one directory below `devices/` | a path relative to the item's file, read that way |
| `let`, which Duktape does not know, works because deCONZ v2 rewrites it to `var` after a failed compile (`DDF_TryCompileAndFixJavascript`) | 49 inline evals and 24 sources (`ddf-js-survey.md` §2) | `var`, or keep `let` once the interpreter takes it, as p4's does |
