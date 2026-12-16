# Coding rules

Binding for every C source of this tree, modelled on phoscon_zbstack's rules.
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
  co-processor is the RCP; the Cluster Library's identifiers
  live once, in `zcl/zcl_spec.h`, the device profile's in `zdp/zdp_spec.h`, under their
  names, never a raw number.
- The deCONZ this tree follows is deCONZ v2 in names and comments, never "legacy".
- A name says what the code does, it makes sense in the context and scope a reader observes it. This is also beneficial when searching for names.
  Consider two names for the same thing: *_Store() vs. *_DatabaseStore() the latter is more explicit and doesn't leave room for interpretation.
- A module of several files has one header for its users and `<module>_inner.h` for its
  files.

## 3. State machines and structure

- A component of more than two modes is a state machine: an enum of what it is doing,
  one entry point taking an event, its transitions a `switch`. Its core is pure (no
  message, clock or log); its actor turns messages into events. A late answer is an
  expected event, ignored and counted.
- Layers go one way (`test/audit/source_audit.py` holds the order); peers of one rank
  include none of each other's headers.
- A module's state is one struct, the caller's for a pure module, one `s_` struct.
- A pool refuses rather than overwrites and counts the refusal where it can be read.
- A module without a suite is not finished.

## 4. Memory

- No allocation from the system: memory is static, as tables, rings and arenas. The actor
  service and SQLite allocate from static memory of their own; OpenSSL's heap is the one
  exception, bounded by a fixed number of TLS connections.
- An arena is marked where its lifetime begins and rewound where it ends.
- Running out is a status (`DC_ERR_NO_SPACE`) and a counter, never a crash.
- A size or a limit is one named constant.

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

The golden rules shall be followed.

Code tells what it does, in naming, scope and context. Good code can be understand just from reading it.
A comment is the exception, where the code alone within its scope and context doesn't meet the expectation when reading it.
If unsure if a comment is needed, ask a blind sub agent to tell what does this code do (giving a limited scope). If the sub agent
expectations are right, we don't need a comment, if they are wrong, we should ask our self is the code clear and self describing, and only if so we should consider a comment. Code that can't be understood without comments usually is an indicator for naming, structural or even architecture problems.

Comments are:
- Lean: no restatement of the code, no number a constant holds, no claim the code does
  not keep.
- no history, status or owner's quote, and no deCONZ v2 behaviour a parity document records.
- No document of this tree or its sections named, nor decisions
- A specification's section, an RFC's or a FIPS's, may be named.

## 7. Diagnostics

- The log is the only output; a line is built with `U_SStream` on the caller's stack, and
  a full ring drops and counts.
- Every refusal, timeout and give-up that changes what the program does is logged once,
  where it happens.

## 8. Text

- Text is UTF-8. A ZCL string becomes text only through `ZclCodec_StringText`.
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
