# Compiling a DDF when a device needs it

The owner, 2026-11-30: "since you mentioned earlier we can trim the memory usage for DDFs
by only loading for actually present devices, I'd like to explore this. please make a
plan". A plan, not built yet.

## 1. Today

At the start every DDF of both directories is indexed and compiled into the DDF arena,
`MAIN_DDF_ARENA_BYTES`, 32 MiB of static storage. That reservation is what the budget
counts (`coding-rules.md` §4). Measured on legacy's corpus, 2026-11-30:

| What | Bytes |
| --- | --- |
| generic items, commands and functions | 220 430 |
| 484 DDFs compiled | 12 226 256 |
| one DDF: median, p90, the largest (frient's and develco's moszb-140) | 18 704, 49 968, 121 008 |
| the bench's 9 models | 230 304 |
| the DDFs' text, their scripts | 2 325 551, 25 891 |

Compiling all 484 takes 87 ms. No suite compiles the corpus: `unit.ddf_scan` and
`sim.model` read 8 fixture DDFs, so the start is the only place where a DDF of legacy's
that no longer compiles shows.

## 2. Legacy

`DeviceDescriptions::prepare` reads the manufacturer and model pairs of the devices in
zll.db (`DB_LoadIdentifierPairs`) as load records. `readAllRawJson` reads both locations'
constants first, then every file, and keeps a DDF only when one of its pairs has a record.
`get` adds a record for a pair it does not find and reads the directories again
(`loadDDFAndBundlesFromDisc`), once per pair. Every DDF kept is merged with the generic
items after both locations are read (`DDF_MergeGenericItems`), so the user's generic
items reach the system's DDFs too. Nothing is unloaded; a DDF read again is known by its
SHA-256.

## 3. p4

1. **The start reads, indexes and compiles nothing of a DDF beyond its identity.**
   - Both locations' `constants.json` are read before either is indexed.
   - The generic items, commands, functions, quirks and the device's resource file load
     as today, the user's included, before any DDF is compiled.
   - Every DDF is indexed: its pairs, status, location, matchexpr text, sleeper flag and
     path.
   - Every DDF is therefore merged with the generic items whole and resolves the user's
     constants, as legacy does. Today a system DDF is compiled before the user's generic
     items and constants are read.
2. **The index becomes an identity table, read-only after the start.** `DdfEntry.device`
   and the index's token scratch leave it.
3. **Reading a DDF with its scripts leaves the directory walk.**
   - A reader of its own holds the file and script buffers. Its script reader takes the
     root on each call; today it takes the scan's hidden `root`.
   - The scan uses it at the start, and `ddf_load` keeps it.
   - `DdfScan_Directory` indexes only (index, root, location). The user's generic items
     get a `DdfScan_Items`, beside `DdfScan_Commands` and `DdfScan_Functions`.
4. **A module `ddf_load`** (`src/ddf/`) is the caller's struct, initialised by
   `DdfLoad_Init` with the index, the generic items, the arena, the reader and both roots.
   - It keeps a table beside the index: per entry, the compiled DDF or why it was refused.
   - It keeps its own token scratch, and the compile counts the scan keeps today
     (compiled, refused, scripts, unknown functions).
   - `DcStatus DdfLoad_Device(load, entry, &device)` gives an entry's compiled DDF,
     compiling it the first time it is asked for: the file is read from its location's
     root and its identity is indexed again into scratch. When it still equals the
     entry's, the text is compiled with its scripts (`DdfLoad_Compile`, which the suites
     also call with text of their own).
   - `DdfLoad_Compiled(load, entry)` gives what is compiled, never compiling.
   - The refusals, each kept on the entry, counted and not tried again:
     - **unreadable**: the file is gone;
     - **changed**: its identity is no longer the index's;
     - **invalid**: the compile refused it;
     - **full** (`DC_ERR_NO_SPACE`): the arena is full.
5. **The match compiles, `device.c` reads.**
   - `DeviceMatch_Reads` and the matchexpr test compile the candidates that have a
     matchexpr; `DeviceMatch_Match` compiles the one it chooses.
   - A refused candidate drops out as a false matchexpr does, and the choice is made
     again. A user's DDF deleted mid-run thus gives way to the system's.
   - A restored device, a joining one and a rematch take the same path; nothing like
     `prepare` is needed.
   - `Device_MakeResources` and `core_log` read with `DdfLoad_Compiled`.
   - `core_log` logs a refusal once per entry, with its kind and path. It also logs the
     start's reports that move to the compile: unknown functions and scripts that do not
     compile. Nothing below `core` logs.
6. **The core thread owns `ddf_load` and the arena after the start.** Every reader is on
   it already: the core actor, the REST actor and the stats actor (`architecture.md` §2).
   There is no lock and no message.
7. **The arena shrinks** (§6.1). It holds the generic part, the quirks and the DDFs
   compiled.
   - That is the chosen DDFs plus the candidates whose matchexpr was false, which stay.
     Of the corpus's 484 DDFs, 25 have a matchexpr, and at most 3 share a pair.
   - A full arena is a new failure: first come, first compiled, so the restored devices
     win and a model that joins later is refused.
   - The stats page shows the arena and the counts of item 4.
8. **What waits for the reload** of `release-plan.md` §2:
   - Unloading. A compiled DDF stays until the stop, as legacy keeps it. Rewinding one
     means first releasing every pointer into it (items, bind rounds, parse states).
   - A DDF added to a directory after the start, which legacy finds by reading the
     directories again on a miss.

## 4. Tests

- `unit.ddf_load`, new. It copies a fixture directory into the build directory (CMake
  passes it) and changes it there through `pl.h`, so production code has no test path.
  - an entry is indexed and not compiled until it is asked for;
  - asked twice, it gives the same DDF and is compiled once;
  - each refusal: unreadable (a file removed after the index), changed (its pairs
    edited), invalid, full;
  - a refused entry is asked twice and tried once;
  - a file edited without changing its identity is compiled from its new text;
  - a user's entry is compiled from the user's root, with a script relative to it;
  - a user's generic item and constant reach a system DDF.
- `unit.model`: a refused chosen candidate gives way to the next.
- `unit.ddf_scan` indexes only.
- `unit.model` and `fuzz_device_parse` give their DDFs through `DdfLoad_Compile` where
  they set `entries[i].device` today.
- `sim.model`'s devices compile through the device layer, never ahead in a loop: one that
  joins and one that is restored.
- `ddfscan` prints each DDF's compiled bytes, so §1's numbers come from the tree.

## 5. What else changes

- The signatures:
  - `Devices` holds `const DdfIndex *` for the match and `DdfLoad *` for the DDFs;
    `Device_SetDdf` and `CoreActor_Init` take both;
  - `StatsActorConfig.ddfArena` loses "read-only once the actors run", and its report's
    thread becomes `core`.
- The documents:
  - `status.md`'s DDF rows (lines 25 and 26 give 6.2 and 10.8 MB; 12.3 MB and 2294
    scripts are today's);
  - `webapp-plan.md`'s memory row;
  - `release-plan.md` §1.4 and §6.3;
  - `interview-parity.md`'s match rows: a DDF compiled when its pair is first asked for,
    as legacy loads it;
  - `architecture.md`'s ddf row and `docs/architecture.md`;
  - the `ddf-loading` and `memory-map` figures and their page;
  - the headers of `ddf_scan.h` and `ddf_index.h`, and `main.c`'s `mainLoadDdf`.

## 6. For the owner

1. **The arena's size: 8 MiB** (recommended), or 18 MiB.
   - 8 MiB holds the generic part plus 150 DDFs at the p90 size (7.7 MB), or about 320 at
     the mean. The static total falls from about 52 to 28 MiB today, and from about 58 to
     34 MiB at 150 devices (`release-plan.md` §6.3).
   - 18 MiB holds 150 of the largest.
2. **A DDF edited after the start**, among three choices:
   - **compiled from its new text while its identity holds**, refused as changed when it
     does not (recommended);
   - refused whenever its text changed, which leaves a DDF author's device without
     resources until a restart;
   - every DDF's text kept from the start and compiled from memory. Nothing changes under
     it and nothing is read on the core thread, but it costs 2.3 MB, which grows with the
     corpus.
3. **Where a DDF of legacy's that does not compile shows**, now that the start no longer
   compiles them all:
   - **a suite, `corpus.ddf`**, registered when CMake is given the corpus's directory. It
     compiles every entry through `DdfLoad_Device` and fails on any refusal (recommended);
   - an option that compiles everything at the start;
   - a manual `ddfscan` run.
4. **The matchexprs compiled at the start, apart from their DDFs.** The match then
   compiles no candidate it does not choose, and only the chosen DDF is compiled. It moves
   the matchexpr out of `Ddf_Compile`, for 25 DDFs and a few KB saved. Not now
   (recommended).
