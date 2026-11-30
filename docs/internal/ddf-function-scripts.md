# DDF functions as scripts

A DDF item's `parse`, `read` and `write` name a function (`"fn"`). deCONZ v2 has each
in C++ (`device_access_fn.cpp`), the vendors' among them: `xiaomi:special` decodes a
Xiaomi special report, `tuya` a Tuya datapoint. This plan moves every vendor's function
out of the C code into JavaScript that comes with the program, so that a vendor's format
is data, a new one needs no C, and the C code is guarded against a device's changes.
**After reading** you know which functions stay native, what a function script is
given and gives back, and the order it is built in.

The owner, 2026-11-27, asked whether the special functions could be "outsourced" to
JavaScript, "because that would be quite nice if we ever need to cover more vendors,
and bundled DDFs gain an extra power to be self constistent. the c code would also be
guarded against device specific changes"; then: "ok that sounds too good not to have,
lets do this", and "the js file names for this should be a bit more descriptive since
tuya.js doesn't tell much."

## 1. Native and scripted

**Native**, vendor-neutral, as the ZCL and the DDF format define them: `zcl:attr`,
`zcl:cmd`, `ias:zonestatus`, `numtostr`, `time`. **Scripted**, every other: a file of
this tree in `devices/generic/functions/`, built into the program as the generic
commands are, a user's of the same name in `<appdata>/devices/generic/functions/` taking
its place. The C code knows no scripted function by name: a DDF's `fn` that is no
native one is looked up among the files.

```json
{
  "fn": "tuya",
  "parse": { "script": "tuya_datapoint_from_report.js" },
  "read":  { "cl": "0xef00", "cmd": "0x03", "fc": "0x11", "ep": 1 },
  "write": { "cl": "0xef00", "cmd": "0x00", "fc": "0x11", "ep": 1, "script": "tuya_datapoint_to_request.js" }
}
```

A file is named for its function, `<name>_function.json` as the tree names its command
and item files (`tuya_function.json`, `xiaomi_special_function.json`); a script's name says
what it turns into what: `xiaomi_special_report_tag.js`, `tuya_datapoint_from_report.js`,
`tuya_datapoint_to_request.js`. A function no file has, neither native, leaves its item
unparsed, unread and unwritten, as deCONZ v2 leaves an item whose function it does not know;
the start's log counts them. deCONZ v2's deprecated `zcl` is `zcl:attr`, as it is there.

## 2. What a script is given, and gives

- **parse**: run for each frame of the device, before the item's own `eval`. It has
  `ZclFrame` (its payload, `cmd`, `payloadSize`, `isClCmd`, and p4's `mf`,
  `length(offset, type)` and `value(offset, type)`, the last as deCONZ v2's `Attr.val` gives
  a value of that ZCL type), `ClusterId`, `SrcEp`, and `Param`: the fields of the item's
  function as its DDF writes them (`idx`, `dpid`, `at`, …), `ep` resolved as every
  function's is. When the frame carries the item's value it sets `Attr.id` and
  `Attr.val`, which only a function script may, and its result is true; the item's
  `eval` then runs on that `Attr`, as deCONZ v2's `evalZclAttribute`.
- **write**: the item's own `eval` runs first, as deCONZ v2's; the script then has its
  value as `Param.value`, beside the function's fields, and gives the payload as hex
  text, as a `zcl:cmd` write's `eval` does. The frame's other fields are the file's.
- **read**: the frame the file names, its payload a script's when it has one.

The interpreter's step limit holds for a script as for any `eval`, and an error is told
once for the item, as a script's is.

## 3. Steps

1. **`zcl:cmd` for items**, as deCONZ v2's: parse (deCONZ v2's `parseZclAttribute`, which p4
   skips for `zcl:cmd` today), read and write (`sendZclCommand`, `writeZclCommand`): the
   frame the function names, its payload the `eval`'s hex text. A write is a request's
   send, as a command's frame is.
2. **Function scripts**: the files, their loading, `Param`, the writable `Attr`,
   `ZclFrame`'s `mf`, `length` and `value`; a scripted function's read and write through
   step 1's sends.
3. **`xiaomi:special`** as `xiaomi_special_report_tag.js`, held by the golden cases of
   `ZclCodec_XiaomiTag`, which then goes (done: the walk is the script's alone).
4. **`tuya`** as `tuya_datapoint_from_report.js` and `tuya_datapoint_to_request.js`, with
   deCONZ v2's walk as it is: a raw datapoint's value not skipped, a bitmap of another length
   keeping the type before it, a string ending the frame.

**Built**: steps 1 to 3, 2026-11-27. `zcl:cmd` for items (`unit.model` zcl:cmd parse,
read and write); the function files, `DdfFunctions_Load`, `DdfScan_Functions`,
`DdfGeneric_AddFunctionFile`, a scripted function's fields (`unit.ddf_compile`); its parse
in the device layer (`sim.model`'s Xiaomi sensors); `xiaomi:special` as
`xiaomi_special_report_tag.js`, its golden cases (`unit.function_scripts`). Step 4 the
same day: `tuya_function.json`, its parse and request scripts held to deCONZ v2's walk and encoding
case by case (`unit.function_scripts`); a scripted function's read and write in the device
layer, its file's frames, a write acknowledged as deCONZ v2's writes but `zcl:cmd`'s are, its
payload the write script's of the item's `eval` with `Param.value` and `Param.sequence`
(`unit.model` Tuya plug).

**Not as deCONZ v2**: of a datapoint that comes twice in one frame, the item's `eval` runs
once, on the last, where deCONZ v2 runs it on each, the last setting the item as here. A raw
datapoint's `Attr.val` is `""`: deCONZ v2's is its library's text of a character string set to
a number, which is **unverified**. A written value's rounding, a half away from 0, is
Qt's `QVariant` as far as known, **unverified** for a fraction.

**Open**: deCONZ v2 throttles Tuya's read, across every device, to one in 15 s. Tuya's time
sync (command 0x24), which deCONZ v2 answers outside the DDFs (`tuya.cpp`), is the coordinator
answering a device: a quirk of the frame since 2026-11-27 (`ddf-quirks.md`).
