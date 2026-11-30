# Compiling a DDF when a device needs it

The owner, 2026-11-30: "since you mentioned earlier we can trim the memory usage for DDFs
by only loading for actually present devices, I'd like to explore this. please make a
plan". A plan, not built yet.

## 1. Today

At the start every DDF of both directories is indexed and compiled into the DDF arena,
`MAIN_DDF_ARENA_BYTES`, 32 MiB of static storage. That reservation is what the budget
counts (`coding-rules.md` §4). Measured on legacy's corpus, 2026-11-30, debug build:

| What | Bytes |
| --- | --- |
| generic items, commands and functions | 220 430 |
| 484 DDFs compiled | 12 226 256 |
| one DDF: median, p90, the largest (frient's and develco's moszb-140) | 18 704, 49 968, 121 008 |
| the bench's 9 models | 230 304 |
| the DDFs' text, their scripts | 2 325 551, 25 891 |

The arena is 12.4 MB used after the scan. `status.md` and `main.c` still say 10.8 MB.
Compiling all 484 takes 87 ms.

## 2. Legacy

`DeviceDescriptions::prepare` reads the manufacturer and model pairs of the devices in
zll.db (`DB_LoadIdentifierPairs`) as load records. `readAllRawJson` reads every file of
both locations and keeps a DDF only when one of its pairs has a record. `get` adds a
record for a pair it does not find and reads the directories again
(`loadDDFAndBundlesFromDisc`), once per pair. Every DDF kept is merged with the generic
items after both locations are read (`DDF_MergeGenericItems`), so the user's generic
items reach the system's DDFs too. Nothing is unloaded; a DDF read again is known by its
SHA-256.

## 3. p4

1. **The start indexes and compiles nothing.** Every DDF is indexed as today: its pairs,
   status, location, matchexpr text and path. The index also keeps each file's length and
   FNV-1a hash. The generic items, commands, functions, quirks and the device's resource
   file load as today, all of them before any DDF is compiled.
2. **A module `ddf_load`** (`src/ddf/`) owns the index, the scan's workspace, both roots
   and the arena once the start is over. `DdfLoad_Device(load, entry)` gives an entry's
   compiled DDF, compiling it the first time it is asked for: the file is read again from
   its location's root, its length and hash are checked against the index, and it is
   compiled with its scripts. A refusal is marked on the entry, counted by kind and logged
   once with the path; the entry is not tried again. The kinds: changed, unreadable, not
   compiled, arena full. Files are read through `pl.h`.
3. **The device layer asks `ddf_load`, never the index's `device` field.** Three places
   read that field today, and all three go through `DdfLoad_Device`:
   - `DeviceMatch_Reads`, for the candidates whose entry has a matchexpr, since it needs
     their `matchItems`;
   - the matchexpr test of `DeviceMatch_Match`;
   - `device.c`'s use of the chosen DDF.

   A restored device and a joining one take the same path, so nothing like `prepare` is
   needed. `core_log` reads what is compiled and does not compile.
4. **Every DDF is merged with the generic items whole**, the user's included, as legacy
   merges it. Today a system DDF is compiled before the user's generic items load and does
   not get them.
5. **The core thread owns the DDFs after the start.** Every reader is on it already: the
   core actor, the REST actor and the stats actor (`architecture.md` §2). The arena and
   the index stop being read-only once the actors run and become the core thread's; there
   is no lock and no message. The comments and the `webapp-plan.md` row that say
   read-only change with them.
6. **The arena shrinks to 8 MiB.** That holds the generic part plus 150 distinct models at
   the p90 size (7.5 MB), or about 300 at the mean. The static total falls from about 52 to
   28 MiB today and from about 58 to 34 MiB at 150 devices (`release-plan.md` §6.3).
   - A full arena is a new failure: the device stays without a DDF, counted and logged.
     Today every DDF is compiled or refused before the first device arrives.
   - The stats page shows the arena and the counts of item 2.
7. **A compiled DDF stays until the stop**, as legacy keeps it. A deleted device leaves its
   DDF; a run that meets more models than fit refuses the rest until a restart. Rewinding
   one DDF means first releasing every pointer into it (items, bind rounds, parse states),
   which is the reload work of `release-plan.md` §2.
8. **A DDF added to a directory after the start** is not seen until a restart, as today.
   Legacy reads the directories again on a miss. That also waits for the reload.

The alternative to item 2's reading again is to keep every DDF's text from the start and
compile from memory: no file read on the core thread and no hash. It costs 2.3 MB, which
grows with the corpus, against at most 22 KB read once per model per run. Legacy reads on
its main thread too, so reading again is the choice.

## 4. Tests

- `unit.ddf_load`, new, over a fixture directory:
  - an entry is indexed and not compiled until it is asked for;
  - asked twice, it gives the same DDF and is compiled once;
  - a file changed after the index is refused as changed;
  - an arena too small is refused as full, counted and not tried again;
  - a user's generic item reaches a system DDF.
- `unit.ddf_scan` indexes only. Legacy's corpus whole (484 compiled, none refused, 2396
  evals, scripts and matchexprs) goes through `DdfLoad_Device` for every entry.
- `unit.js_corpus`, `sim.model` and the suites that compile DDFs eagerly use that same
  loop. `sim.model` gains a device whose DDF is compiled when it joins, the arena growing
  by it.
- `ddfscan` prints each DDF's compiled bytes, so §1's numbers come from the tree.

## 5. Documents

These change with the code:
- `status.md`'s DDF row: identities at the start, the corpus compiled in the suite;
- `webapp-plan.md`'s memory row;
- `release-plan.md` §1.4 and §6.3;
- `interview-parity.md`'s match rows: a DDF compiled when its pair is first asked for, as
  legacy loads it;
- the `ddf-loading` and `memory-map` figures and their page;
- the headers of `ddf_scan.h` and `ddf_index.h`, and `main.c`'s `mainLoadDdf`.

## 6. For the owner

1. **The arena's size: 8 MiB** (recommended), or 18 MiB for 150 models of the largest size.
2. **A file changed after the start is refused** (recommended). The other way is to
   compile its new text when its pairs still hold.
3. **The start no longer reports a DDF that does not compile.** It shows when a device asks
   for it; legacy's corpus is held by the suite. No option to compile everything at the
   start (recommended).
