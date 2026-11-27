# DDF

## Overview

ddf reads the device description files (DDFs) that say what a device is and how to talk to it. It reads them once at start and turns each one into C structs that the device layer follows for the rest of the run. It also answers which DDF fits a device.

![Three rows from top to bottom. At the top are the three sources: legacy deCONZ's DDF directory, hatched as never edited; the user's DDFs; and this tree's devices/generic/, built into the program. In the middle, a band for start-up, before any actor runs, holds the parts of src/ddf/. ddf_scan walks the two directories, and ddf_items and ddf_commands load the built-in files. ddf_scan hands each file first to ddf_index for its identity, then to ddf_compile for the whole DDF. ddf_compile also takes the generic items and commands, and has js turn the DDF's scripts into programs. Index and compile both feed the highlighted loaded DDFs: the index, the generic items and commands, and the compiled DDFs, in one arena that is never written again. At the bottom, on the core thread, the device layer, the REST API and the stats page read them.](../images/ddf-overview.png)

Everything ddf makes is finished before the first actor starts, and nobody writes to it after that. So the core thread reads it without copies or locks, and the device layer can keep pointers into it for the whole run.

## Parts

**ddf_scan** walks a DDF directory and hands each file to the index and then the compiler. It reads the files in name order, so the order is the same on every system. That matters, because the first DDF read wins a match.

**ddf_index** records which devices each DDF is for, without compiling it. Matching a device only needs the index.

**ddf_compile** turns one DDF into the structs the device layer follows. Whatever a DDF's item leaves out comes from the generic item of the same name. The generic items and commands are compiled here too.

**ddf_items** and **ddf_commands** load the generic items and commands built into the program from devices/generic/. They are this program's own, not read from legacy's directory. A user's generic file with the same id replaces a built-in one. ddf_items also loads the items every device carries, such as its address and manufacturer name.

**ddf_functions** loads the function files built in from devices/generic/functions/: each is a DDF function, such as `xiaomi:special`, done by a script rather than by C. A function name that is not native compiles as a scripted function, and the device layer runs its file's script. A user's file of the same function replaces a built-in one.

**ddf_quirks** loads the vendor quirks built in from devices/quirks/: what the coordinator answers a device unlike every other. zcl_server finds a device's quirk by its names or its manufacturer code, so the C code names no vendor.

The parts read a DDF's JSON with the json module's parser, which the REST API uses for request bodies too.

## Interface

The app runs the loading and hands the result to the core actor. The device layer asks which DDF fits a device, and ddf asks it back to run each candidate's matchexpr on the device. The REST API and the stats page only read.

## How it works

### Loading

![Two parts. At the top, five steps from left to right: built-in items and the device's own resource; built-in commands; the user's commands; legacy's DDFs; and the user's DDFs, after the user's own generic items. Below is the path of each DDF file from steps four and five. The file goes to ddf_index, which records which devices it is for, then to ddf_compile, and comes out as the compiled DDF kept with its index entry. The highlighted generic item of each item's name flows into the compile, as loaded so far, and fills in whatever the DDF's item leaves out. Below the compile, js turns each script into a program.](../images/ddf-loading.png)

A DDF copies its generic items when it is compiled. So legacy's DDFs get the built-in generic items, and only the user's DDFs also see the user's.

### Matching

![A row of four boxes: a device with its manufacturer and model, then three tests a DDF must pass. First, it names the device: the model exactly, the manufacturer but for ASCII case. Second, its status is enabled, and the program enables only Gold. Third, its matchexpr holds, which the device layer is asked to run on the device. Below, an example of three DDFs that pass, in the order their files were read: a legacy one read first and chosen so far, a second legacy one passed over, and the user's own, highlighted, which takes the first one's place.](../images/ddf-match.png)

The first candidate read wins. A later one takes its place only when it is the user's and the first is legacy's. This is the choice legacy deCONZ makes, so a device gets the same DDF under both programs.

## Rules

- Keep the load order. Moving a step quietly changes which generic items the DDFs after it copy.
- The index, the generic items and the model share one atom table. Names are compared by atom, so a second table would quietly match nothing.
- An index entry can lack a compiled DDF, because the compile refused it. Matching can still choose that entry, so whoever reads the result must check for a missing DDF.
- Legacy deCONZ's DDFs are read unchanged, so ddf must treat them as legacy does: the same choice of DDF, the same fill-in from generic items, and a script that doesn't compile costs only its own function, never the whole DDF.

## Testing

```sh
cd build
ctest -R ddf     # the index, the compiler and the scan, and their fuzz replays
test/ddfscan <directory> [<manufacturer> <model> [gold|all]]
```

ddfscan reads a DDF directory the way the program does. Given a manufacturer and a model, it also shows which DDF they match.

## Related docs

- [Architecture](../architecture.md): where ddf sits among the modules.
- [js](js.md): the interpreter that runs the DDFs' scripts.
- [model](model.md): the resources and items a compiled DDF becomes.
- [device](device.md): how a device follows its DDF once it is matched.
- `devices/generic/`: the built-in generic items and commands.
