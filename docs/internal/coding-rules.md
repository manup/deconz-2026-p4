# Coding rules

Binding for every C source in `src/` and `test/`, phoscon_zbstack's rules the model.
`test/audit/source_audit.py` checks the includes, the calls, the conditional operator,
the license block, the layer order and the walk of text. The rest is a reader's review.
Made lean by the owner's word, 2026-11-28: "overall I like our code style and
architecture gets in better shape. so coding rules could be made lean."

## 1. Language and build

- C99, `-Wall -Wextra -pedantic -Wshadow -Wstrict-prototypes -Wmissing-prototypes`,
  warnings are errors. No GNU extensions, no VLAs. CMake only; builds in `build*/`.
- Only the platform layer (`src/platform/`) calls the system or the C library; elsewhere
  the one system header is `<stdint.h>`. A platform is chosen by the file the build
  links; one not built is a stub answering `DC_ERR_UNSUPPORTED`.
- `vendor/` is used as it is, never edited (the owner, 2026-11-15). A u_* library is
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
- A thing of a specification or of legacy is named as they name it: the radio
  co-processor is the RCP (the owner, 2026-11-16); the Cluster Library's identifiers
  live once, in `zcl/zcl_spec.h`, under its names, never a raw number.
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

- No allocation from the system: memory is static, sized by named constants, as tables,
  rings and arenas. The actor service and SQLite allocate from static memory of their own;
  OpenSSL's heap is the one exception, bounded by a fixed number of TLS connections.
- An arena is marked where its lifetime begins and rewound where it ends.
- Running out is a status (`DC_ERR_NO_SPACE`) and a counter, never a crash.
- The whole application takes 32 MiB, 64 at most (the owner, 2026-11-15); a small target
  takes sizes of its own (the owner, 2026-11-25), so a size stays one named constant.

## 5. Style

Clean, rather boring code (the owner, 2026-11-15).

- Allman braces, 4 spaces, lines kept short enough to read whole.
- A single statement takes no braces, on its own line; an `if` chain where one branch
  needs braces gives them all.
- A blank line before and after a conditional, a loop or a `switch`, except at the start
  or the end of a block.
- No conditional operator. Declarations at a function's top, early returns, no `goto`.
- One expression does one thing: no assignment in a condition, no `++` in an index or an
  argument.
- Errors are `DcStatus` returns, checked by the caller.
- Sizes and limits are named constants.

## 6. Comments

Code says what it does; a comment is the exception, where the code cannot say it (the
owner's golden rules). A comment is judged by a reader, not counted (the owner, 2026-11-28:
"this should be more a general way for a llm to check, like is this a comment as we want
it or is is long or misleading").

- The exceptions: a header saying what a module is for and who owns what, and a
  function's promise its name cannot carry. Lean, no restatement of the code, no number a
  constant holds, nothing it does not know.
- No document, section or plan index named (the owner, 2026-11-18 and 2026-11-28: "In
  code reference comments like (`docs/x.md §4`, `coding rules §7`) are not allowed.").
  The reason, in words.

## 7. Diagnostics

- The log is the only output; a line is built with `U_SStream` on the caller's stack, and
  a full ring drops and counts.
- Every refusal, timeout and give-up that changes what the program does is logged once,
  where it happens.

## 8. Text

Settled by the owner, 2026-11-16 and 2026-11-17.

- Text is UTF-8. A ZCL string becomes text only through `ZclCodec_StringText`, as
  legacy's reader makes it.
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
