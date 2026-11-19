# devices

What this tree adds to legacy deCONZ's DDFs, which it never edits
(`docs/internals/ddf-commands.md`): the generic commands, `generic/commands/`, one file
each, built into the program (`cmake/embed_files.cmake`). A user's file of the same id
in `<appdata>/devices/generic/commands/` takes its place.
