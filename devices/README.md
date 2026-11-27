# devices

What this tree adds to legacy deCONZ's DDFs, which it never edits
(`docs/internal/ddf-commands.md`), each built into the program
(`cmake/embed_files.cmake`):
- the generic commands, `generic/commands/`, one file each. A user's file of the same id
  in `<appdata>/devices/generic/commands/` takes its place.
- the function files, `generic/functions/`: each a DDF function done by a script rather
  than by C, `xiaomi:special` and `tuya` among them, with its scripts
  (`docs/internal/ddf-function-scripts.md`). A user's file of the same function in
  `<appdata>/devices/generic/functions/` takes its place.
- the vendor quirks, `quirks/`, one file each: what the coordinator answers a device
  unlike every other, so that the C code names no vendor (`docs/internal/ddf-quirks.md`).
- the generic items, `generic/items/`: p4's own copy of legacy's, taken from deCONZ commit
  d35ca41c35b50fef17766b0335b6978dc21815e8 unchanged, then fixed and grown here
  (`docs/internal/item-definitions.md`). `git log` of the directory shows each change
  against legacy's.
