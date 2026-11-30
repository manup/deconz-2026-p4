# DDF

## Overview

ddf reads the device description files (DDFs) that say what a device is and how to talk to it. At start it indexes every DDF and answers from the index which DDF fits a device. The first time a device's match asks for a DDF, ddf turns it into C structs that the device layer follows for the rest of the run.

![Three rows from top to bottom. At the top are the three sources: legacy deCONZ's DDF directory, hatched as never edited; the user's DDFs; and this tree's devices/ generic and quirks files, built into the program. In a band for start-up, before any actor runs, ddf_scan reads constants, the user's generic files and every DDF in name order, and ddf_items, ddf_commands, ddf_functions and ddf_quirks load the built-in files. The scan hands each DDF's identity to ddf_index; the generic files make the generic part of items, commands and quirks. Both are read-only from then on. In the core thread's band below, the index serves the device layer's match. The device layer asks ddf_load for a DDF the first time it needs one: ddf_load reads the file again, refuses it when it changed, and compiles it with the generic part, js turning its scripts into programs. It compiles once into the highlighted compiled DDFs, kept until the program stops. The REST API and the stats page sit beside the device layer.](../images/ddf-overview.png)

The index and the generic part are finished before the first actor starts, and nobody writes to them after that. A compiled DDF is made on the core thread and never written again. So the core thread reads it without copies or locks, and the device layer can keep pointers into it for the whole run.

## Parts

**ddf_scan** walks a DDF directory at start and hands each file to the index. It reads the files in name order, so the order is the same on every system. That matters, because the first DDF read wins a match. It also reads each directory's constants and the user's generic items, commands and function files.

**ddf_load** compiles a DDF the first time a device's match asks for it. It reads the file again and compiles it only when its length and hash are still the index's. A DDF it cannot compile, because its file is gone or changed, the compiler refuses it or the arena is full, is kept as refused, never tried again, and left out of the match. It keeps what it compiles until the program stops.

**ddf_reader** reads a DDF's file and its scripts through the platform's file calls, and holds the tokens to parse one. The scan uses it at start, ddf_load after.

**ddf_index** records which devices each DDF is for, without compiling it, and its file's length and hash. Matching a device only needs the index.

**ddf_compile** turns one DDF into the structs the device layer follows. Whatever a DDF's item leaves out comes from the generic item of the same name. The generic items and commands are compiled here too.

**ddf_items** and **ddf_commands** load the generic items and commands built into the program from devices/generic/. They are this program's own, not read from legacy's directory. A user's generic file with the same id replaces a built-in one. ddf_items also loads the items every device carries, such as its address and manufacturer name.

**ddf_functions** loads the function files built in from devices/generic/functions/: each is a DDF function, such as `xiaomi:special`, done by a script rather than by C. A function name that is not native compiles as a scripted function, and the device layer runs its file's script. A user's file of the same function replaces a built-in one.

**ddf_quirks** loads the vendor quirks built in from devices/quirks/: what the coordinator answers a device unlike every other. zcl_server finds a device's quirk by its names or its manufacturer code, so the C code names no vendor.

The parts read a DDF's JSON with the json module's parser, which the REST API uses for request bodies too.

## Interface

The app runs the start's loading and hands ddf_load to the core actor. The device layer asks which DDF fits a device, and ddf asks it back to run each candidate's matchexpr on the device; the device layer compiles that candidate through ddf_load first. The REST API and the stats page only read.

## How it works

### Loading

![Two parts. At the top, five steps of the start from left to right: the constants, legacy's then the user's; the generic items, built in then the user's; the commands and functions, built in then the user's; the quirks, built in; and the DDFs indexed, legacy's then the user's. Below, a DDF the first time a device's match asks for it: the index's entry, its path, length and hash, leads to its .json, read again; ddf_load refuses it when its text changed; ddf_compile turns it into the compiled DDF, kept until the stop. The highlighted generic item of each item's name, all of them and the user's too, flows into the compile and fills in whatever the DDF's item leaves out. Below the compile, js turns each script into a program.](../images/ddf-loading.png)

Every generic item is loaded before any DDF is compiled, so every DDF, legacy's too, sees the user's generic items and constants, as legacy merges them.

### Matching

![A row of four boxes: a device with its manufacturer and model, then three tests a DDF must pass. First, it names the device: the model exactly, the manufacturer but for ASCII case. Second, its status is enabled, and the program enables only Gold. Third, its matchexpr holds, which the device layer is asked to run on the device. Below, an example of three DDFs that pass, in the order their files were read: a legacy one read first and chosen so far, a second legacy one passed over, and the user's own, highlighted, which takes the first one's place.](../images/ddf-match.png)

The first candidate read wins. A later one takes its place only when it is the user's and the first is legacy's. This is the choice legacy deCONZ makes, so a device gets the same DDF under both programs.

## Rules

- Load the whole generic part before any DDF is compiled. A compile copies the generic items there are, so one compiled earlier would lack the later ones.
- The index, the generic items and the model share one atom table. Names are compared by atom, so a second table would quietly match nothing.
- Compile through ddf_load on the core thread only: it writes the arena and its table without a lock. A match's chosen entry is always compiled; anything else asks ddf_load whether it is.
- Legacy deCONZ's DDFs are read unchanged, so ddf must treat them as legacy does: the same choice of DDF, the same fill-in from generic items, and a script that doesn't compile costs only its own function, never the whole DDF.

## Testing

```sh
cd build
ctest -R ddf     # the index, the compiler, the scan and the load, and their fuzz replays
test/ddfscan <directory> [<manufacturer> <model> [gold|all]]
```

ddfscan indexes a DDF directory the way the program does, then compiles every DDF in it and prints what one takes. Given a manufacturer and a model, it also shows which DDF they match.

## Related docs

- [Architecture](../architecture.md): where ddf sits among the modules.
- [js](js.md): the interpreter that runs the DDFs' scripts.
- [model](model.md): the resources and items a compiled DDF becomes.
- [device](device.md): how a device follows its DDF once it is matched.
- `devices/generic/`: the built-in generic items and commands.
