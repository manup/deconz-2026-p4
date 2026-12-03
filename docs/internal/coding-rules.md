# Coding rules

Binding for every C source in `src/`, `test/` and `tools/vgor/`, modelled on phoscon_zbstack's rules.
`test/audit/source_audit.py` checks what a machine can and lists it; the rest is a
reader's review.

## 1. Language and build

- C99, `-Wall -Wextra -pedantic -Wshadow -Wstrict-prototypes -Wmissing-prototypes`,
  warnings are errors. No GNU extensions, no VLAs. CMake only; builds in `build*/`.
- Only the platform layer (`src/platform/`) calls the system or the C library; elsewhere
  the one system header is `<stdint.h>`. A platform is chosen by the file the build
  links; one not built is a stub answering `DC_ERR_UNSUPPORTED`.
- `vendor/` is used as it is, never edited (2026-11-15). A u_* library is
  extended in an `_ex` module here; a feature branch of it is the last resort. What
  phoscon_zbstack lacks is asked of that project. Known deviation: `u_threads.h` gives
  its includers the platform's thread types; only the log, the runtime and `main.c`
  include it.
- A vendored library with a seam is reached only through it: SQLite through
  `src/store/sql.h`. JSON is read with CJ.
- No `bool`: an `int` named as a question (`isReady`). No `NULL`: `0`, and `if (!p)`.
- Counts, lengths and offsets are `uint32_t`, never `size_t`.

## 2. Naming

| Thing | Case | Example |
| --- | --- | --- |
| Public function | `Module_Operation` | `Arena_Alloc` |
| Static function | `moduleOperation` | `arenaValidAlignment` |
| Type | UpperCamel, named for its job | `TimerTable` |
| Enum constant, macro | UPPER_SNAKE, the module's prefix | `TIMER_MAX` |
| File-scope variable | `s_` prefix | `s_timer` |
| File | snake_case; a module a `.c`/`.h` pair, or several files under one header | `timer_table.c` |

- Every public symbol carries its module's prefix. `U_` and `AM_` are the vendored
  libraries', the stack's prefixes the stack's; the tree's substrate is `Dc_`, the
  platform `Pl_`. No name of `src/` copies one of `vendor/`.
- A thing of a specification or of deCONZ v2 is named as they name it: the radio
  co-processor is the RCP (2026-11-16); the Cluster Library's identifiers
  live once, in `zcl/zcl_spec.h`, the device profile's in `zdp/zdp_spec.h`, under their
  names, never a raw number (2026-11-28).
- The deCONZ this tree follows is deCONZ v2 in names and comments, never "legacy": the
  name says which major version (2026-11-30, `docs-plan.md` §2).
- A name says what the code does now: one a module, a type or a function has outgrown is
  changed, an earlier choice of it no reason to keep it (2026-11-28).
- A module of several files has one header for its users and `<module>_inner.h` for its
  files; a function one file gives the others carries that file's name.

## 3. State machines and structure

- A component of more than two modes is a state machine: an enum of what it is doing,
  one entry point taking an event, its transitions a `switch`. Its core is pure (no
  message, clock or log); its actor turns messages into events. A late answer is an
  expected event, ignored and counted.
- Layers go one way (`test/audit/source_audit.py` holds the order); peers of one rank
  include none of each other's headers.
- A module's state is one struct, the caller's for a pure module, one `s_` struct for a
  module one per process by nature.
- A pool refuses rather than overwrites and counts the refusal where it can be read.
- A module without a suite is not finished.

## 4. Memory

- No allocation from the system: memory is static, as tables, rings and arenas. The actor
  service and SQLite allocate from static memory of their own; OpenSSL's heap is the one
  exception, bounded by a fixed number of TLS connections and by the 1 MiB an alarm code's
  scrypt takes while it runs, one at a time (the owner, 2026-12-01: "implement as you
  suggest", `alarm-plan.md`).
- An arena is marked where its lifetime begins and rewound where it ends.
- Running out is a status (`DC_ERR_NO_SPACE`) and a counter, never a crash.
- The whole application takes 32 MiB, 64 at most (2026-11-15); a small target takes sizes
  of its own (2026-11-25), so a size or a limit is one named constant.

## 5. Style

Clean, rather boring code (2026-11-15).

- Allman braces, 4 spaces, lines kept short enough to read whole.
- A single statement takes no braces, on its own line; an `if` chain where one branch
  needs braces gives them all.
- A blank line before and after a conditional, a loop or a `switch`, except at the start
  or the end of a block.
- No conditional operator. Declarations at a function's top, early returns, no `goto`.
- One expression does one thing: no assignment in a condition; a `++` or `--` a statement
  of its own or a for loop's step, never inside an index, an argument or a condition, nor
  a return or an assignment, as the audit holds it (kept that wide, 2026-11-29).
- Errors are `DcStatus` returns, checked by the caller.

## 6. Comments

Code says what it does; a comment is the exception, where the code cannot say it, a
module's header aside. It is judged by a reader, never counted (2026-11-28).

- A module's header says what it is for and who owns what; a fuzz target's, the
  invariants it holds. It stays required (2026-11-29): the review of that day found its
  claims the ones worth checking.
- A function's comment, the promise its name cannot carry; a message id's, the fields its
  message carries; a field's or a constant's, what its name in its context does not tell
  (2026-11-28).
- Lean: no restatement of the code, no number a constant holds, no claim the code does
  not keep.
- No document of this tree or its sections named, nor a number the plan once gave a
  decision, a goal, an actor, an open need or a milestone: the reason in words
  (2026-11-18). A specification's section, an RFC's or a FIPS's, may be named, for now
  (2026-11-28).

## 7. Diagnostics

- The log is the only output; a line is built with `U_SStream` on the caller's stack, and
  a full ring drops and counts.
- Every refusal, timeout and give-up that changes what the program does is logged once,
  where it happens.
- vgor, a program of commands, has no log: what it says is built with `U_SStream` and
  written with `Pl_ConsoleWrite`, to the standard error stream (2026-12-03).

## 8. Text

Settled 2026-11-16 and 2026-11-17.

- Text is UTF-8. A ZCL string becomes text only through `ZclCodec_StringText`, as
  deCONZ v2's reader makes it.
- Text is passed as a view, `DcStr`. No loop walks text to its terminator outside
  `src/base/` and `src/platform/`.
- Text that never changes once made is an atom of the process's table; text from outside
  is looked up, never added. An atom id holds for one run only.
- Text that changes is a `DcText` field, its octets never taken for a C string.
- Too long is refused and counted, never cut, but for the log.
- Text is built with `U_SStream` and its additions, frames with `U_BStream`; digits,
  numbers and hex are read and written there.
- `Dc_streq` takes a literal as one operand; two texts from outside are compared as
  views.
