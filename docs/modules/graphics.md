# Graphics module

## Overview

The graphics module keeps the graphic files: floor plans and device pictures that the web app draws and moves with the devices' state. It checks each file's structure and keeps the library of them, the files the program comes with and those uploaded. It never draws a file and never reads what one shows: the web app's `grph.js` does.

![Four columns: the browser, the io thread, the core thread, and the files on disk. In the browser, the web app, whose grph.js draws a file and refuses the same files as the check. It talks HTTP to the http actor on the io thread, which passes /graphics on as messages to the REST actor on the core thread. The REST actor calls graphics_files, the library of names, sizes and SHA-1s, which feeds each file it reads in pieces to graphics_check, highlighted. The library scans, puts and removes files on disk: the shipped files under --graphics-root, which are never written, the uploads under the app data's graphics folder, and an upload's part file while its body comes, which the http actor writes once the REST actor took the request.](../images/graphics-overview.png)

The REST actor keeps the library and calls it on the core thread, for `/graphics` ([the calls](../api/graphics.md)). `--graphics-root` names the files the program comes with, by default `graphics/` where an install puts them, beside the web app.

## Parts

**graphics_check** checks a file's structure from its octets fed in pieces, with no buffer of the file, and takes its SHA-1 beside it. It keeps nothing and sends nothing.

**graphics_files** is the library: an index of every file, its size and SHA-1, made by a scan at start, each file checked and a bad one left out. It indexes each drawing style's files beside the library's, and says which file a name asked in a style is served from. It says whether an upload may come, puts one in place once it is checked, and removes one.

## How it works

### A file checked

A file is checked as its octets come, in pieces, so the module never holds a whole file in memory.

![A small graphic file laid out as a strip of fields, its offsets above, not to scale: the RIFF head, then chunks HEAD, STRS with one text, PNTS with two records, and one not known. The check gathers the fixed fields one at a time and skips what a chunk's head says it may: a text's octets, the records, a chunk not known. Under each part are the verdicts it can give; the first wrong field ends the check.](../images/graphics-check.png)

The check refuses the same files as `grph.js`'s `checkStructure`, so a file the library keeps is one the web app can read.

### An upload

An upload comes as a part file. The REST actor first takes the request's API key, name and length, and only then does the http actor write the body to the part file as it arrives. The library checks the part file and renames it into place, or removes it.

![Five steps left to right: the client's PUT of a graphic; Take on the core thread, which checks its name, its length and the uploads' total; the part file, which the http actor on the io thread writes as the body comes; Put on the core thread, which reads it back and checks it; and the file renamed into its place, highlighted. Under the PUT, 413 for a body past 1 MiB, which the http actor refuses before Take sees it. Under Take, a refusal before a byte is written: 400 for a bad name, 507 when the uploads are full. Under Put, a refusal once all is in: 400 with the check's verdict, the part file removed. Under the file in place, its event, added or changed with its hash.](../images/graphics-upload.png)

The part file is `<appdata>/graphics/.part/in-<tag>.part`; the file in place is `<appdata>/graphics/<kind>/<name>.grph`, or `<appdata>/graphics/styles/<style>/<kind>/<name>.grph` for a style's file.

### Which file a name serves

An upload may take the name of a file the program comes with. The shipped file is never written. The upload is served in its place, and the shipped file comes back once the upload is deleted.

![Four small panels. Shipped only: the shipped plan/house.grph is served and there is no upload; a GET gives the shipped file, a DELETE answers 403. Uploaded over it: the shipped file is hidden and the upload of the same name is served. The upload deleted: the shipped file is served again, told as changed with the shipped hash. The scan at start: a good file is indexed with its SHA-1, a file the check refuses is left out, and a part file a run left is removed.](../images/graphics-library.png)

A drawing style is a folder, `styles/<style>/`, under either root, holding only the files it draws its own way. A name asked in a style is served from the user's style file, else the shipped style file, else the user's library file, else the shipped library file. The style's files are indexed under their style, so an upload or a deletion of one leaves the library's file of its name as it is.

## Rules

- A name is two parts of `a-z`, `0-9` and `-`, joined by one `/`. With no `.` and no other `/`, a name never leaves its directory. `styles` is not a kind: it is the styles' folder.
- A style's name is one such part, 32 octets at most.
- A file is 1 MiB at most, the uploads 32 MiB together.
- The index holds 1024 files, the library's and the styles', shipped and uploaded: 148 octets each, 148 KiB of static memory in all.
- A part file and its place are in one directory tree, so the rename is one step on one file system.
- A change to the format changes both checks, this module's and `grph.js`'s, and [its specification](../formats/graphics.md).

## Testing

```sh
cd build
ctest -R 'graphics|pl_file'
```

The unit tests check every file of the library good, fed whole and an octet at a time, each fault the web app's reader refuses, and the library's index on files the test makes: the styles' files beside the library's, the order a name asked in a style is served in, and the index full. The fuzz target feeds a file in pieces of every size and holds the verdict and the SHA-1 the same. integration.rest_actor uploads, reads, lists and deletes a file and a style's file through the http actor, with their events.

## Related docs

- [/graphics](../api/graphics.md): the calls a client makes.
- [Architecture](../architecture.md): the whole process, its threads and how its actors talk.
