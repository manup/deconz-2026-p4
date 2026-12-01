# Graphics module

## Overview

The graphics module keeps the graphic files: floor plans and device pictures that the web app draws and moves with the devices' state. It checks each file's structure and keeps the library of them, the files the program comes with and those uploaded. It never draws a file and never reads what one shows: the web app's `grph.js` does.

## Parts

**graphics_check** checks a file's structure from its octets fed in pieces, with no buffer of the file, and takes its SHA-1 beside it. It refuses what the web app's reader refuses. It keeps nothing and sends nothing.

**graphics_files** is the library: an index of every file, its size and SHA-1, made by a scan at start, each file checked and a bad one left out. It says whether an upload may come, puts one in place once it is checked, and removes one.

## Interface

The REST actor keeps the library and calls it on the core thread, for `/graphics` ([the calls](../api/graphics.md)). `--graphics-root` names the files the program comes with, none by default; uploads go to `<appdata>/graphics/<kind>/<name>.grph`, before a shipped file of the same name.

An upload comes as a part file, `<appdata>/graphics/.part/in-<tag>.part`, which the http actor writes as the body arrives once the REST actor has taken the request's key, name and length. The library checks it and renames it into place, or removes it. A scan at start removes the part files a run left.

## Rules

- A name is two parts of `a-z`, `0-9` and `-`, joined by one `/`. With no `.` and no other `/`, a name never leaves its directory.
- A file is 1 MiB at most, the uploads 32 MiB and 256 files together.
- A part file and its place are in one directory tree, so the rename is one step on one file system.
- The check refuses the same files as `grph.js`'s `checkStructure`; a change to the format changes both, and [its specification](../formats/graphics.md).

## Testing

```sh
cd build
ctest -R 'graphics|pl_file'
```

The unit tests check every file of the library good, fed whole and an octet at a time, each fault the web app's reader refuses, and the library's index on files the test makes. The fuzz target feeds a file in pieces of every size and holds the verdict and the SHA-1 the same. integration.rest_actor uploads, reads and deletes a file through the http actor.

## Related docs

- [/graphics](../api/graphics.md): the calls a client makes.
- [Architecture](../architecture.md): the whole process, its threads and how its actors talk.
