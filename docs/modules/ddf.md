# DDF

## Overview

ddf reads the device description files (DDFs) that say what a device is and how to talk to it. At start it indexes every DDF and answers from the index which DDF fits a device. The first time a device's match asks for a DDF, ddf turns it into C structs that the device layer follows for the rest of the run.

![Three rows from top to bottom. At the top are the three sources: deCONZ v2's DDF directory, hatched as never edited; the user's DDFs; and this tree's devices/ generic and quirks files, built into the program. In a band for start-up, before any actor runs, ddf_scan reads constants, the user's generic files and every DDF in name order, and ddf_items, ddf_commands, ddf_functions and ddf_quirks load the built-in files. The scan hands each DDF's identity to ddf_index; the generic files make the generic part of items, commands and quirks. Both are read-only from then on. In the core thread's band below, the index serves the device layer's match. The device layer asks ddf_load for a DDF the first time it needs one: ddf_load reads the file again, refuses it when it changed, and compiles it with the generic part, js turning its scripts into programs. It compiles once into the highlighted compiled DDFs, kept until the program stops. The REST API and the stats page sit beside the device layer.](../images/ddf-overview.png)

The index and the generic part are finished before the first actor starts, and nobody writes to them after that. A compiled DDF is made on the core thread and never written again. So the core thread reads it without copies or locks, and the device layer can keep pointers into it for the whole run.

## Parts

**ddf_scan** walks a DDF directory at start and hands each file to the index. It reads the files in name order, so the order is the same on every system. That matters, because the first DDF read wins a match. It also reads each directory's constants and the user's generic items, commands and function files.

**ddf_load** compiles a DDF the first time a device's match asks for it, and keeps what comes of it until the program stops.

**ddf_reader** reads a DDF's file and its scripts through the platform's file calls, and holds the tokens to parse one. The scan uses it at start, ddf_load after.

**ddf_index** records which devices each DDF is for, without compiling it, and its file's length and hash. Matching a device only needs the index.

**ddf_compile** turns one DDF into the structs the device layer follows. The generic items and commands are compiled here too.

**ddf_items** and **ddf_commands** load the generic items and commands built into the program from devices/generic/. They are this program's own, not read from deCONZ v2's directory. A user's generic file with the same id replaces a built-in one. ddf_items also loads the items every device carries, such as its address and manufacturer name.

**ddf_functions** loads the function files built in from devices/generic/functions/: each is a DDF function, such as `xiaomi:special`, done by a script rather than by C. A function name that is not native compiles as a scripted function, and the device layer runs its file's script. A user's file of the same function replaces a built-in one.

**ddf_quirks** loads the vendor quirks built in from devices/quirks/: what the coordinator answers a device unlike every other. zcl_server finds a device's quirk by its names or its manufacturer code, so the C code names no vendor.

The parts read a DDF's JSON with the json module's parser, which the REST API uses for request bodies too.

## Interface

The app runs the start's loading and hands ddf_load to the core actor. The device layer asks which DDF fits a device, and ddf asks it back to run each candidate's matchexpr on the device; the device layer compiles that candidate through ddf_load first. The REST API and the stats page only read.

## How it works

### Loading

![Two parts. At the top, five steps of the start from left to right: the constants, deCONZ v2's then the user's; the generic items, built in then the user's; the commands and functions, built in then the user's; the quirks, built in; and the DDFs indexed, deCONZ v2's then the user's. Below, a DDF the first time a device's match asks for it: the index's entry, its path, length and hash, leads to its .json, read again; ddf_load refuses it when its text changed; ddf_compile turns it into the compiled DDF, kept until the stop. The highlighted generic item of each item's name, all of them and the user's too, flows into the compile and fills in whatever the DDF's item leaves out. Below the compile, js turns each script into a program.](../images/ddf-loading.png)

Every generic item is loaded before any DDF is compiled, so every DDF sees the user's generic items and constants, as deCONZ v2 merges them.

### Matching

![A row of four boxes: a device with its manufacturer and model, then three tests a DDF must pass. First, it names the device: the model exactly, the manufacturer but for ASCII case. Second, its status is enabled, and the program enables only Gold. Third, its matchexpr holds, which the device layer is asked to run on the device. Below, an example of three DDFs that pass, in the order their files were read: a deCONZ v2 one read first and chosen so far, a second deCONZ v2 one passed over, and the user's own, highlighted, which takes the first one's place. On the site the three pass the tests in turn, and the choice moves from the first to the user's.](../images/ddf-match.png)

A later candidate takes the first one's place only when it is the user's and the first is deCONZ v2's. This is the choice deCONZ v2 makes, so a device gets the same DDF under both programs.

### A first ask

![A DDF's way the first time a match asks for it. From NOT_TRIED, three checks in a row: its file read again, its length and hash compared with the index's, and the compile into the arena. Each check that fails ends in an outcome below it: UNREADABLE when the file is gone, CHANGED when it was edited since the start, INVALID when the compiler refuses it, FULL when the arena has no room. A compile that succeeds ends above in COMPILED, highlighted, kept until the stop. On the site a plug's DDF is compiled, a sensor's edited DDF is refused as changed, and a second plug is answered from what was kept.](../images/ddf-load-states.png)

Every outcome is kept, so no file is read twice, and only a COMPILED DDF takes part in the match.

![The DDF arena as one long strip, not to scale. At its start the generic part, made before any actor runs; then the DDFs compiled on the core thread, each appended the first time a device asks for it: a plug's, a sensor's, a light's; the rest is free. Below, a refused compile: it took bytes past the last DDF and is rewound, so the next DDF starts where it began. On the site the strip fills DDF by DDF, a refused one growing and given back.](../images/ddf-arena.png)

Nothing in the arena is ever freed or moved, which is why the device layer may keep pointers into a compiled DDF for the whole run.

### An item

![Three columns of an item's fields, row by row: the DDF's item state/temperature as written, the generic item of the same name, and the compiled item. The DDF states a read function and a refresh interval of 300; the generic item states the parse function, access R, public true, default 0 and the datatype Int16. In the compiled item each of these the DDF left out is taken from the generic item, marked in amber, while what the DDF states stands; the write function is in neither and stays none. Below, the rules: the functions, the interval and the default are taken only for an item that is not static; access and public whenever left out; the datatype, the implicit and managed flags and whether it is kept always come from the generic item. On the site the taken fields fill in one by one.](../images/ddf-merge.png)

![An item's three functions in three lanes, for a thermostat's heat setpoint. Parse: a Report Attributes of the setpoint goes through the parse function, a zcl:attr whose eval sets Item.val, and the item is set to 2150. Read: the item, not heard within its interval, goes through the read function, and a Read Attributes goes out; its answer comes back through parse. Write: a REST request of 2200 goes through the write function, whose eval gives the value written as an int16, and a Write Attributes goes out. Below, the kinds a function may be: zcl:attr, zcl:cmd, ias:zonestatus, numtostr, time, none, or the name of a function file, run as its script. On the site a value travels each lane in turn.](../images/ddf-item-functions.png)

## Rules

- Load the whole generic part before any DDF is compiled. A compile copies the generic items there are, so one compiled earlier would lack the later ones.
- The index, the generic items and the model share one atom table. Names are compared by atom, so a second table would quietly match nothing.
- Compile through ddf_load on the core thread only: it writes the arena and its table without a lock. A match's chosen entry is always compiled; anything else asks ddf_load whether it is.
- deCONZ v2's DDFs are read unchanged, so ddf must treat them as deCONZ v2 does: the same choice of DDF, the same fill-in from generic items, and a script that doesn't compile costs only its own function, never the whole DDF.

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
