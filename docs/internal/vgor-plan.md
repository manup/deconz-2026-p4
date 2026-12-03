# vgor: the graphic tools in C

vgor, a vector graphics object renderer, is the program an agent uses to make a graphic: a
floor plan or a device's picture, in the format that `docs/formats/graphics.md` specifies.
It checks a file, compiles the text form to a file and back, renders a picture of a file,
and uploads a file to a p4 gateway. What the owner decided about it, and why, is in
`graphics-plan.md` §20.

**After reading** you know vgor's parts and what each may use, where its memory comes from,
how it is held to the browser's reader and painter, how it is tested, and the order it is
built in.

## 1. The program

vgor is one program with subcommands. The owner agreed to that with "ok" on 2026-12-03.

| Command | What it does |
| --- | --- |
| `vgor check <file>...` | Checks each file's structure and references, and reports every problem on a line of its own. |
| `vgor compile <text> <file>` | Compiles the text form into a file. |
| `vgor decompile <file> <text>` | Writes a file as text, with every id, so that compiling the text again gives the same file. |
| `vgor render <file> <png> [options]` | Renders a still picture. |
| `vgor put <file> <name> --host <host:port> --key-file <path>` | Checks a file, then uploads it under a name. |
| `vgor get <name> <file> --host <host:port> --key-file <path>` | Downloads a file. |

`render` takes the options of `tools/grph/grph.mjs`:
- `--size WxH`, 480 by 480 unless given;
- `--input name=value` for the drawn symbol, or `--input <chain>:name=value` for one instance, such as `17/4:state/on=1`, with `xy:`, `ct:` and `hs:` colour values;
- `--time ms`, `--symbol name`, and `--dark`;
- `--root dir`, which may be given more than once, for the folders searched for the files an instance names. `graphics/` is searched unless one is given.

The exit status is 0 when vgor did what it was asked, 1 when a file or a gateway refused,
a file past 1 MiB among them, and 2 when the command was wrong or names a file that cannot
be read. Messages go to the standard error stream. What vgor makes
goes to the file it is given, so nothing goes to the standard output.

## 2. What it may use

The owner, 2026-12-03: "the only thing that the tool will reuse is some platform
abstraction files no need for tight coupling".

- **Linked from p4:** `deconz_platform`, and the `deconz_base` and `u_threads` that it
  brings. `deconz_base` brings the vendored `u_sstream` and `u_bstream`.
- **Vendored, built by vgor itself:** CJ, from `vendor/cj/cj.c` alone. p4's `cj` target also
  compiles `src/json/cj_ex.c`, so vgor doesn't link it.
- **Not linked:** any other part of `src/`, and `test/harness`. The gateway's
  `graphics_check` stays separate from vgor's reader (`graphics-plan.md` §20).
- **Shared as data:** the library's files in `graphics/`, and the format's conformance
  cases (§5), which the browser's suites read too.

## 3. The parts

Each part is a directory under `tools/vgor/src/`, named for the prefix its symbols carry. A
part of several files has one header for its users and an `_inner.h` for its files.

| Part | What it holds | What it may include |
| --- | --- | --- |
| `grph` | The format: one table of every chunk's record, with its fields' names, types and offsets, and the enumerations, flags and properties. It also holds the document, with each chunk's records typed; the reader from octets to a document; the writer back to octets; and the check of structure and references. | `base` |
| `raster` | Drawing into pixels: paths flattened, then stroked with miter, round and bevel joins, round and square caps, and dashes. Paths are filled by their winding and anti-aliased. A canvas of premultiplied colour, with a clip, an opacity, a radial gradient whose stops carry alpha, and a hatch pattern. Runs of glyphs come from a font of outlines, measured and drawn. Taken from the owner's vg, rewritten to these rules. | `base`, `platform`'s maths |
| `png` | An image written as PNG, compressed with fixed-Huffman deflate, so neither zlib nor a large file. | `base` |
| `http_message` | HTTP/1.1 messages: a request written, and an answer parsed from its octets. | `base` |
| `jsjson` | JSON as JavaScript reads and writes it: a text held to JSON's grammar and walked over CJ's tokens, its strings and numbers read, numbers and strings written as JavaScript writes them. | `base`, CJ, `platform`'s number conversions |
| `grph_text` | The text form, JSON in millimetres, degrees and names, read into a document and written from one. Its members are taken in the order the text gives them, a name that looks like a number too: text.mjs, the Node compiler before vgor, took those first, as JavaScript lists an object's, and no file relies on that. | `grph`, `jsjson` |
| `library` | Graphics by name: a name checked, and the documents that a drawing and its instances name, held by name for the parts that resolve them. | `grph` |
| `pose` | A symbol's runner (inputs, timelines, state machines and drives at a given time), and a document's draw ops in their frames, with each instance's document resolved through `library`. | `grph`, `library`, `platform`'s maths |
| `paint` | A pose's draw ops painted on a `raster` canvas in a theme. A colour's number becomes a colour, and a fill's or a line's kind becomes pixels. A label is laid out as the format says: broken at its width and at line feeds, each line 1.25 of its size below the last, its `{}` filled with its input's value. The two themes are the browser's, held to `grph-paint.js` by a suite. | `grph`, `pose`, `raster`, `platform`'s maths |
| `vgor` | The program: its arguments, the files and the key file read and written, the socket to a gateway, each command, and its messages. | every part, and `platform` |

Every part except `vgor` takes buffers and gives buffers. None opens a file or a socket,
reads a clock or writes a message, so each is tested alone. `pose` takes its time as a
parameter. `source_audit.py` holds what each part may include.

`grph` names what it holds as the format names it: a chunk by its tag, a field by its name,
`GrphPath`, `GrphSegment`. `pose` and `paint` follow `grph-pose.js` and `grph-paint.js`. The
picture vgor renders comes close to the browser's, but never matches it to the pixel.

```
tools/vgor/
  CMakeLists.txt     added by the tree's own
  src/<part>/        one directory per part above
  font/              the font's outlines, its licence, and the maker of the font file
  test/              harness/, unit/, integration/, fuzz/, the reference pictures
```

## 4. Memory

vgor takes no memory from the system. `vgor` holds one arena for a run and hands each part
what it uses. Each limit is one named constant:

| Limit | Size |
| --- | --- |
| A file | 1 MiB, the gateway's limit |
| A text form, read or written | 2 MiB, so a text decompile writes compiles again |
| The documents of a command, a text's tokens and their scratch | 32 MiB together |
| The documents one render loads, the drawing and the files its instances name | 32 |
| A picture | 2048 pixels a side; its canvas 16 MiB |
| The whole program | 64 MiB at most, of which a render takes most |

Running out is a status and a message, never a crash. A file whose runs repeat, many
parents naming one long run, can need more than these limits to check; vgor then refuses
it as too large, where the browser's reader would list its problems.

## 5. How vgor is held to the browser

`grph.js` holds the format's tables for the browser, and `grph_spec.c` holds them for vgor.
`grph-pose.js` and `grph-paint.js` are the browser's pose and painter. The following
suites hold the two sides together. None of them runs Node on vgor's side.

- **The specification's tables.** `spec.mjs` writes `grph.js`'s tables into the format's
  page. A vgor suite reads those tables and finds each chunk's fields, their types and
  offsets, and each enumeration and flag in `grph_spec.c`, and nothing more.
- **The library.** Every file in `graphics/` reads and checks clean in vgor and is written
  back to the same octets. Its `.json` compiles to those octets. A file decompiled and
  compiled again gives the same octets.
- **The conformance cases.** These live in `docs/formats/graphics/conformance/`.
  - Files the format refuses, each with the verdict it is refused with, taken from the
    specification's Validity section.
  - Poses: a file, its inputs and a time, and the draw ops `grph-pose.js` gives for them.

  vgor's suites and the browser's suites read the same cases, so the two readers refuse
  alike and the two poses agree, and neither side links the other.
- **The themes.** A vgor suite reads `THEME_LIGHT` and `THEME_DARK` in `grph-paint.js`
  and finds the same colours in `paint`.
- **The pictures.** Before `grph.mjs render` goes, the library's pictures are rendered once
  in Chrome and kept. vgor's render of each must stay within a tolerance of its picture,
  named in its suite.

`spec.mjs` makes the format page's tables and stills and stays in Node, as a tool of this
tree. After step 2 it compiles with `vgor compile`, and after step 4 it renders with
`vgor render`. `tools/grph/` then holds `spec.mjs` alone, and the `tools.grph` suite tests
it alone.

## 6. Testing

- vgor has its own harness, on the platform layer: a check and its message, a suite's count
  and its exit status, written with `Pl_ConsoleWrite`.
- Each part has a unit suite:
  - `grph`'s refuses every fault the Validity section lists, for every chunk it applies to.
  - `raster`'s measures the coverage of shapes whose area is known.
  - `png`'s decodes its own output.
  - `http_message`'s parses answers p4 gives, such as a 200, a 400 with its error, a 413 and a 507.
- Each command has an integration suite, described in lean prose. `put` and `get` run
  against a server the suite starts on a local socket, which answers as p4's `/graphics`
  does. At step 3 they are also tried once against the bench's p4.
- The reader, the text form's reader and the HTTP answer's parser are fuzzed.
- Every suite runs in ctest under `vgor.`, in the plain build and in the sanitizer builds,
  as p4's suites do.

## 7. Rules

- The coding rules bind vgor as they bind all of the tree's C.
- vgor is a program of commands and has no log. Its messages are built with `U_SStream` and
  written with `Pl_ConsoleWrite`, to the standard error stream.
- `source_audit.py` holds each part's includes, as listed in §3, and checks that nothing of
  `src/` is included except `base` and `platform`.

## 8. What the platform gains

These go in `src/platform/`, the one part p4 and vgor share, each with its suite:

- with step 3, a host's name resolved to an address for `put` and `get`, and whether a file
  can be read by its owner alone, for the key file;
- with step 4, `Pl_Cbrt` and `Pl_Atan2`, for the colour ramps and the pose.

## 9. Documentation

- This plan is internal.
- With step 5, two pages go into the published site: vgor's reference, and a guide for an
  agent that makes a user's floor plan and for that user.

## 10. Steps

1. **The format and `check`** (built 2026-12-03). `tools/vgor/` is built by the tree, with its harness and its
   audit. `grph` gets the spec table, the document, the reader, the writer and the check, and
   `vgor check` comes with them. The suites for them cover every fault refused, every
   library file read, checked and written back to its octets, the specification's tables
   found, and the reader fuzzed. The conformance cases for refused files are written, and
   the browser's suite reads them too.
2. **The text form** (built 2026-12-03). `compile` and `decompile`, to the library's octets. `spec.mjs` compiles
   with vgor, and `text.mjs` goes.
3. **The gateway** (built 2026-12-03). `put` and `get`, `http_message`, and the platform's two additions;
   tried on the bench's p4, a file put, got back the same and deleted.
4. **The picture.** `library`, `pose`, `raster`, `paint`, `png` and the font, then `render`.
   The reference pictures and the conformance poses are made before `grph.mjs` goes.
5. **The documents.** The reference and the guide, tried by an agent that has only them.
