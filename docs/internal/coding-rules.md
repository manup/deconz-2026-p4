# Coding rules

Binding for every C source in `src/` and `test/`. The shape follows phoscon_zbstack's
`docs/internal/coding-rules.md`; where this tree differs, the rule says so.
**After reading** you can write code here that the audits and a review accept.

`test/audit/source_audit.py` checks what a machine can: the includes, the calls,
the conditional operator, the license block and the layer order. The rest is
review.

## 1. Language and build

- **C99**, `-Wall -Wextra -pedantic -Wshadow -Wstrict-prototypes -Wmissing-prototypes`,
  warnings are errors (`DECONZ_WERROR`, on by default). No GNU extensions, no VLAs.
- **The platform layer is the only code that calls the operating system or the C
  library** (`src/platform/`, G9). Everywhere else the only system header is
  `<stdint.h>`; byte and text primitives are `src/base/dc_mem.h`'s.
- **`vendor/` is used as it is**: the owner's u_* libraries and the actor service,
  byte-identical to the revisions `vendor/MANIFEST` pins, compiled without our
  warning flags, never edited; the audit re-hashes them. A u_* library is extended
  in an `_ex` module here (`src/platform/u_threads_ex.h`), which includes the
  upstream header and adds to it, as legacy's `u_sstream_ex` does; only what that
  cannot do goes to a feature branch of the library, the last resort (the owner,
  2026-11-15). What phoscon_zbstack lacks is asked of that project, as what the
  Zigbee specification asks of a stack (`docs/internal/plan.md` §1). Open needs are
  `docs/internal/status.md` §3.
  - **Known deviation:** `u_threads.h` includes `<pthread.h>` (or Win32 types) in a
    public header, so a module that includes it sees platform types. Only the
    log, the runtime and `main.c` include it.
- **The vendored libraries** (the owner, 2026-11-15): the u_* libraries, the actor
  service and CJ are the owner's, general and not coupled to deCONZ, so the rule
  above holds for each. JSON is read with CJ (`git.sr.ht/~cryo/cj`, vendored from
  v0.9.2; legacy carries an older copy); the actor service is improved on a branch of
  `actor_model`, meant for upstream (`docs/internal/status.md` §3). SQLite is the
  release current when vendored, 3.54.1, not legacy's 3.42.0: the file format is
  the same, and the releases between carry security fixes; it is fetched from
  sqlite.org and checked against the published hash.
- **A vendored library with a seam is reached only through it**: SQLite through
  `src/store/sql.h`, whose `sql.c` is the only file that includes `sqlite3.h`. The
  audit checks it.
- **No `bool`**: booleans are `int`, named as a question (`isReady`, `hasFailed`).
- **No `NULL`**: test with `if (!p)`, write a null pointer as `0`.
- **Counts, lengths and offsets are `uint32_t`**, never `size_t`; a vendored
  interface that wants another width is met with a cast at the call.
- **CMake only.** Build directories are `build/` and `build-*/`.
- **A platform is chosen by the file the build links** (`pl_posix.c` or
  `pl_win32.c`), never by a conditional above the platform layer.
- **An unimplemented platform is a stub** that answers `DC_ERR_UNSUPPORTED`, and
  `docs/internal/status.md` says so.

## 2. Naming

| Thing | Case | Example |
| --- | --- | --- |
| Public function | `Module_Operation` | `Arena_Alloc`, `Timer_Start`, `Sup_Handle` |
| Static function | `moduleOperation` | `arenaValidAlignment`, `supStopBelow` |
| Type | UpperCamel, named for its job | `Arena`, `TimerTable`, `SupAction` |
| Enum constant, macro | UPPER_SNAKE with the module's prefix | `SUP_STATE_RUNNING`, `TIMER_MAX` |
| File-scope variable | `s_` prefix | `s_rt`, `s_timer` |
| File | snake_case, one module per `.c`/`.h` pair | `timer_table.c` |

- Every public symbol carries its module's prefix, so headers include in any order.
- **The radio co-processor is the RCP** in every name (`net_rcp.c`, `NetRcp`, the log,
  `--help`), as phoscon_zbstack names it (the owner, 2026-11-16: "we should also rename
  stick to rcp to be more true and consistent"); "stick" only where a sentence means
  the USB device itself.
- **`U_` and `AM_` are the vendored libraries'**, and an `_ex` module adds to a
  u_* library under its `U_` names. `Zb_`, `Log_`, `Port_` and the other prefixes of
  phoscon_zbstack are the stack's. The tree's own substrate is `Dc_` with the C
  library's names (`Dc_memcpy`) and `DcStatus`, its log `DcLog_`, the platform
  layer `Pl_`, every other module its own name. The source audit fails on a header
  or a function of `src/` named like one in `vendor/`.
- **The Cluster Library's identifiers have one home and its names**, `zcl/zcl_spec.h`,
  named as R8 names them: `ZCL_CLUSTER_<cluster>`, `ZCL_ATTR_<cluster>_<attribute>`,
  `ZCL_CMD_<command>` (a cluster's `ZCL_CMD_<cluster>_<command>`), `ZCL_TYPE_`,
  `ZCL_STATUS_`, `ZCL_FC_`; the device profile's id is in `zcl/zdp_codec.h`. A module
  defines no copy of its own and writes none as a raw number; what is a module's own
  choice (legacy's zone id, a vendor's code) stays its own. From the review of
  2026-11-27, the owner: "Sounds good let's do 1 2 3 4 in sequence".
- A state machine's core (pure) and its actor (messages) are two modules: `sup.c`
  and `supervisor.c`.
- **A module of several files** has one header for its users and one,
  `<module>_inner.h`, that its files share, which no file of `src/` outside its layer
  includes (the source audit). A function one file gives the others carries that
  file's name (`DeviceRequest_Turn` in `device_request.c`), the module's main file's
  `<Module>Inner_`. The model is the first, split along its concerns at the owner's ask
  after the review of 2026-11-23 ("lets get 1. and 4. first right").

## 3. State machines

Any component with more than two meaningful modes is an explicit state machine (G7):

- a named enum of what it *is doing* (`SUP_STATE_STARTING`);
- one entry point that takes an event and returns what to do (`Sup_Handle`), with
  the transitions as a `switch` over the state, never scattered flags;
- **the core is pure**: no message, no clock, no log. Time and events are
  parameters, so a unit suite drives every transition and a fuzz target any
  sequence of them. The actor around it turns messages into events and actions
  into messages.
- A late answer is an expected event, not an error: a timeout carries the step it
  was armed for, and a stale one is ignored and counted.

## 4. Structure

- **Layers in one direction** (`docs/internal/architecture.md` §1): base,
  platform, log, runtime, app. A layer includes its own headers and those below;
  the audit fails on an include from a layer above. Layers of one rank are peers
  (`layers-plan.md`): none includes another's headers, they meet in the model's events.
- **State is owned.** A module's state is one struct. A pure module's is the
  caller's (`Arena`, `TimerTable`, `Sup`), so two can coexist and a test can make
  a fresh one. A module that is one per process by nature (the log, the runtime,
  an actor) keeps it in one file-scope `s_` struct and says so in its header.
- **Every pool states its full policy**, refuses rather than overwrites, and
  counts the refusal where it can be read (`Arena.refused`, `LogRing.refused`,
  `RtStats`).
- **A module without a suite is not finished** (`docs/internal/testing.md`).

## 5. Memory

- **No allocation from the heap**, anywhere (G11). Memory is static and sized by a
  named constant: tables, rings, and arenas over `ARENA_STORAGE`.
- An arena has a lifetime: a mark taken where it begins, a rewind where it ends.
- Running out is a status (`DC_ERR_NO_SPACE`) and a counter, never a crash.
- The actor service's allocator (`AM_Alloc`) is an arena in `src/runtime/rt.c`, and
  SQLite's is its memsys5 on a static heap of `SQL_HEAP_BYTES` (`src/store/sql.c`).
- **The budget** (the owner, 2026-11-15): the whole application may take 32 MiB,
  even 64 MiB. A pool is sized against it as the parts that fill it arrive, not
  tuned before. OpenSSL's own heap is the one stated exception, bounded by a fixed
  number of TLS connections (`docs/internal/architecture.md` §6).
- **Small targets** (the owner, 2026-11-25, of an ESP32-P4: "should still be possible
  but not with the desktop parameters but we can adapt memory sizes to fit"): the
  sizes are the desktop's today, about 52 MiB of static memory, the DDF arena 32 MiB of it and the rules', schedules' and scenes' tables with their kept copies some 2.5 MiB;
  a small target takes sizes of its own, so a size stays a named constant, never a
  number spread through the code.

## 6. Style

**Clean, rather boring code**, phoscon_zbstack's style the model (the owner,
2026-11-15); the conditional operator not overused, here not used at all. Applied by hand.

- Allman braces; 4 spaces; no tabs.
- **A single-statement body takes no braces and goes on its own line**; anything
  longer, and every branch of an `if` chain where one branch needs braces, keeps
  them.
- **A blank line before and after** a conditional, a loop or a `switch`, except
  at the start or end of a block.
- **No conditional operator** (`?:`): an `if` says it. The audit checks it.
- Declarations at the top of a function; early returns for errors; no `goto`.
- One expression does one thing: no assignment inside a condition, no `++` inside
  an index or an argument.
- Errors are `DcStatus` returns, checked by the caller; a vendored function's own
  convention (u_threads returns 1 on success) is translated at the call.
- Sizes and limits are named constants.
- **Comments say why**: one line, three at most. A header says what a module is for
  and who owns what; a function's comment says what it promises when the name does
  not. No restatement of the code.
- **No reference to a document in a comment** (the owner's golden rules, 2026-11-28:
  "In code reference comments like (`docs/x.md §4`, `coding rules §7`) are not
  allowed. A reader or reviewer that has read the related documents has this
  "connection" in his mind/context.").
- **No index of the plan in a comment** (the owner, 2026-11-18: "code comments also
  shouldn't carry any decision references, since its hard to follow with no
  benefit"): no decision, goal, layout, open-need or milestone number; the reason in
  words, or a document named.

## 7. Diagnostics

- The log (`src/log/dc_log.h`) is the only output. Lines are built with `U_SStream`
  on the caller's stack, so formatting holds no lock, and a full ring drops lines
  and counts them rather than blocking a thread (A12).
- Every refusal, timeout and give-up that changes what the program does is logged
  once, where it happens.

## 8. Text

The owner, 2026-11-16: "why not use atom Ids for them? at least for any text that
doesn't change at all, for dynamic text fields we could use the char array, zero
terminated with leb128 length at the beginning", and "all text is 99.9% utf8 encoded";
on the atom table: "a general thing not just for DDFs I wouldn't freeze it". Confirmed
on 2026-11-17 with the choices below. `test/audit/source_audit.py` checks the walk.

- **Text is UTF-8.** A ZCL character string becomes text only through
  `ZclCodec_StringText`, as legacy's `ZclAttribute::readFromStream` makes it
  (`zcl.cpp`): trailing NULs dropped; UTF-8 kept; else, when every octet is a printable
  Latin-1 one, turned into UTF-8, a no-break space made a space and a soft hyphen a
  minus (an IKEA device sends its modelid in Latin-1); else kept as octets.
- **Text is passed as a view**, `DcStr` (`src/base/dc_str.h`): a pointer and a length.
  A literal is `DC_STR("…")`; a terminated string of outside text is taken with
  `DcStr_Bounded` and a bound. **No loop walks text to its terminator** outside
  `src/base/` and `src/platform/`: the audit fails on one.
- **Text that never changes once made is an atom** (`src/base/dc_atom.h`) of the
  process's table, which `main` makes: a DDF's names, a device's manufacturer and
  model. Only text the program keeps is added; a name from outside, a script's
  `R.item()` or a request's, is looked up with `DcAtoms_Find` and never added, so the
  table cannot be grown from outside. An id is good for one run: never written to
  zll.db, never compared across tables. The table is the process's, never frozen: any
  module adds at any time, from any thread; an atom is never removed; the table is
  static, refuses when full and counts it. The names the model looks up are ids it
  adds at its init, not compile-time constants; a kept device's names are `DcText` in
  the store's job and atoms in the model.
- **Text that changes is a `DcText` field**: a `uint8_t` array of `DC_TEXT_SIZE(n)`,
  written by `DC_TEXT_SET` and read by `DC_TEXT_GET`, its octets never taken for a C
  string: a group's name and its uniqueid, which is rewritten, an item's value. A
  path, set once and read only by the platform, is a `char` array written by
  `Pl_PathJoin`. A DDF's static string values, `numtostr` texts and the index's
  constants stay in the DDF arena and its pool.
- **Too long is refused and counted, never cut.** The one cut is a value's text for
  the log (`ModelItem_Text`); a log line is cut at 160 characters (§7).
- **Text is built with `U_SStream`** and its additions (`src/base/u_sstream_ex.h`,
  which take the names legacy's own `u_sstream_ex.h` gives them), and
  frames with `U_BStream`; digits, numbers and hex are read and written there, not by
  a module's own loop. A reading that answers as legacy's Qt or Duktape does is a thin
  function over them, in the module that needs it (`modelGroupNumber`, `jsHexText`).
- **`Dc_streq` takes a literal**, or an entry of a table of them, as one operand, which
  bounds it; two texts from outside are compared as views (`DcStr_Equal`).
