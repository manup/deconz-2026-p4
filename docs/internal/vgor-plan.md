# vgor: the graphic tools in C

vgor, a vector graphics object renderer, is the program an agent uses to make a graphic: a
floor plan or a device's picture, in the format that `docs/formats/graphics.md` specifies.
It checks a file, compiles the text form to a file and back, and renders a picture of a
file. It has no networking: an agent uploads a file with `curl` (§1).

The owner, 2026-12-03: the tools that needed Node are "build in C using the platform layer
but as separate tools", with "proper documentation"; in a directory of their own, "to not
be mixed too much with the other p4 code, except reuse of platform abstraction", with a
"professionell architecture to be maintainable"; named vgor, "vector graphics object
renderer", for the tools alone, the format and `grph.js` keeping their names; their copyright
"dresden elektronik", the parts taken from the owner's `../vg` rewritten to this tree's rules;
the font Inter ("either Inter or Satoshi is good"), its licence shipped beside it.

**After reading** you know vgor's parts and what each may use, where its memory comes from,
how it is held to the browser's reader and painter, what its font is, how it is tested, and the order it is
built in.

## 1. The program

vgor is one program with subcommands. The owner agreed to that with "ok" on 2026-12-03.

| Command | What it does |
| --- | --- |
| `vgor check <file>...` | Checks each file's structure and references, and reports every problem on a line of its own. |
| `vgor compile <text> <file>` | Compiles the text form into a file. |
| `vgor decompile <file> <text>` | Writes a file as text, with every id, so that compiling the text again gives the same file. |
| `vgor render <file> <png> [options]` | Renders a still picture. |

`render` takes the options the Node renderer before it took:
- `--size WxH`, 480 by 480 unless given, 2048 a side at most;
- `--input name=value` for the drawn symbol, or `--input <chain>:name=value` for one instance, such as `17/4:state/on=1`, with `xy:`, `ct:` and `hs:` colour values;
- `--time ms`, `--symbol name`, and `--dark`;
- `--root dir`, which may be given more than once, for the folders searched for the files an instance names. `graphics/` is searched unless one is given.

A file that no root holds is said, and its instances are left undrawn, as the browser leaves
them; the picture is still written. The picture fits what is drawn into the size, with a
margin of 16 pixels, on the theme's page colour, and is written beside its path and moved
there.

The exit status is 0 when vgor did what it was asked, 1 when a file is refused, one past
1 MiB among them, and 2 when the command was wrong or names a file that cannot be read.
Messages go to the standard error stream. What vgor makes goes to the file it is given, so
nothing goes to the standard output.

The owner, 2026-12-03: "put get can be done better via curl, since an agent is supposed to
create/edit upload graphics there is no need to have networking in vgor". So an agent
checks a file with vgor and uploads it to p4's `/graphics` with `curl`, as the guide shows:

```sh
vgor check plan.grph
curl -X PUT --data-binary @plan.grph http://<gateway>/api/<key>/graphics/plan/ground
```

## 2. What it may use

The owner, 2026-12-03: "the only thing that the tool will reuse is some platform
abstraction files no need for tight coupling".

- **Linked from p4:** `deconz_platform`, and the `deconz_base` and `u_threads` that it
  brings. `deconz_base` brings the vendored `u_sstream` and `u_bstream`.
- **Vendored, built by vgor itself:** CJ, from `vendor/cj/cj.c` alone. p4's `cj` target also
  compiles `src/json/cj_ex.c`, so vgor doesn't link it.
- **Not linked:** any other part of `src/`, and `test/harness`. The gateway's
  `graphics_check` stays separate from vgor's reader (the owner, 2026-12-03: "I don't think
  we need to make it dependend, the only thing that the tool will reuse is some platform
  abstraction files").
- **Shared as data:** the library's files in `graphics/`, and the format's conformance
  cases (§5), which the browser's suites read too.

## 3. The parts

Each part is a directory under `tools/vgor/src/`, named for the prefix its symbols carry. A
part of several files has one header for its users and an `_inner.h` for its files.

| Part | What it holds | What it may include |
| --- | --- | --- |
| `grph` | The format: one table of every chunk's record, with its fields' names, types and offsets, and the enumerations, flags and properties. It also holds the document, with each chunk's records typed; the reader from octets to a document; the writer back to octets; and the check of structure and references. | `base` |
| `raster` | Shapes painted as a canvas paints them. A path is flattened in the frame it is drawn in, and a stroke is outlined there, as a canvas strokes in its transform: dashed from an offset, a dash of no length the dot of a round cap, joined mitered up to a limit, beveled or rounded, and capped. A shape moved to pixels is filled by the nonzero rule, each pixel covered by its area inside, in bands of 16 rows, so a fill's room does not grow with the canvas. Clips are multiplied in; a colour, a radial gradient with alpha stops or a repeated tile is blended over in premultiplied RGBA. The owner's vg was its inspiration. | `base`, `platform`'s maths |
| `font` | Inter's regular, medium and semi-bold (§11): each glyph's outline and advance and each pair's kerning, a text's width as Chrome measures it, the face a CSS weight picks, UTF-8 read. | `base` |
| `png` | An image written as PNG row by row to the caller's sink, compressed with fixed-Huffman deflate, so neither zlib, the image nor the file is held: some 240 KiB for a row of 2048. | `base` |
| `jsjson` | JSON as JavaScript reads and writes it: a text held to JSON's grammar and walked over CJ's tokens, its strings and numbers read, numbers and strings written as JavaScript writes them. | `base`, CJ, `platform`'s number conversions |
| `grph_text` | The text form, JSON in millimetres, degrees and names, read into a document and written from one. Its members are taken in the order the text gives them, a name that looks like a number too: text.mjs, the Node compiler before vgor, took those first, as JavaScript lists an object's, and no file relies on that. | `grph`, `jsjson` |
| `library` | Graphics by name: a name checked, and the documents that a drawing and its instances name, held by name for the parts that resolve them; a name looked for and not found held as such. | `grph` |
| `pose` | A symbol's runner (inputs, timelines, state machines and drives at a given time), and a document's draw ops in their frames, with each instance's document resolved through `library`. An input given on the command line is parsed here, and a label's number written as JavaScript's `toFixed` writes it. | `grph`, `library`, `jsjson`'s numbers, `platform`'s maths |
| `paint` | A pose's draw ops painted on a `raster` canvas in a theme. A colour's number becomes a colour, ramps mixed in OKLab, and a fill's or a line's kind becomes pixels. A label is laid out as the format says: broken at its width and at line feeds, each line 1.25 of its size below the last, its `{}` filled with its input's value, in `font`. The two themes are the browser's, held to `grph-paint.js` by a suite. | `pose`, `raster`, `font`, `platform`'s maths |
| `place` | Where a plan's marks sit: each posed at its reach, every input at its most, and what it then meets, past its room's floor or over another instance at rest, unless it lies wholly over it; `check` says each as a warning. | `pose`, `paint`'s boxes, `library` |
| `vgor` | The program: its arguments, the files read and written, each command, and its messages. | every part, and `platform` |

Every part except `vgor` takes buffers and gives buffers. None opens a file,
reads a clock or writes a message, so each is tested alone. `pose` takes its time as a
parameter. `source_audit.py` holds what each part may include.

`grph` names what it holds as the format names it: a chunk by its tag, a field by its name,
`GrphPath`, `GrphSegment`. `pose` and `paint` follow `grph-pose.js` and `grph-paint.js`. The
picture vgor renders comes close to the browser's, but never matches it to the pixel.

```
tools/vgor/
  CMakeLists.txt     added by the tree's own
  src/<part>/        one directory per part above
  font/              Inter's data, its licence, and the maker of the data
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
| A picture | 2048 pixels a side; its canvas 16 MiB of the run's 32 |
| The whole program | 64 MiB at most, of which a render takes most |

A render's canvas is the arena's; a fill takes a few hundred KiB of scratch, given back
after each op, whatever its count of clips, and the PNG is written row by row, so no file
is held. Where the browser would go on, vgor stops and says so: groups and instances nested
deeper than 64 are left out, a walk ends at a million members, as a file placed whole many
times in many would walk for hours, and a drawing's files past 32 are left out. A contour
of more than a million dashes is stroked solid, as Skia strokes it.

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
- **The pictures.** Chrome's picture of each library file, some at inputs and times, and
  of the feature sheet `conformance/features.grph`, light and dark, painted by
  `grph-paint.js` with Inter, were made once and are kept in
  `tools/vgor/test/data/pictures/` with the arguments each was made at. vgor's render of
  each stays within a mean distance of 3 of 255 and 1.5 % of pixels more than a quarter
  apart, a pixel as far as its farthest channel. The two anti-alias apart, and macOS draws
  its glyphs a little heavier; the farthest today are 2.1 and 0.7 %.

`spec.mjs` makes the format page's tables and stills and stays in Node, as a tool of this
tree. It compiles with `vgor compile` and renders with `vgor render`, through
`tools/grph/vgor.mjs`; `tools/grph/` holds nothing else, and the `tools.grph` suite tests
it alone.

What vgor does not do as the browser does: it parses a given value strictly, a number in
decimal and a colour of its count of numbers, where `Number()` takes more; it clamps a
light's colour of a saturation past 254 to its octets, where the browser's canvas ignores
the colour; it draws a character Inter lacks as Inter's box, where the browser would fall
back to another font; and it draws a label of a size below 0 mirrored and of a weight past
1000 semi-bold, where CSS refuses the font and the canvas keeps the last one it had.

## 6. Testing

- vgor has its own harness, on the platform layer: a check and its message, a suite's count
  and its exit status, written with `Pl_ConsoleWrite`.
- Each part has a unit suite:
  - `grph`'s refuses every fault the Validity section lists, for every chunk it applies to.
  - `raster`'s measures the coverage of shapes whose area is known.
  - `png`'s reads its own output back with the suites' reader, `test/harness/png_decode.c`,
    written from the specifications; the reader inflates a browser's pictures too.
  - `pose`'s holds `toFixed`, a given value, eased tracks, a light's colours and a length;
    `font`'s a text's width to Chrome's at 100 px, kerning in it; `paint`'s the themes, the
    ramps and the fit.
- Each command has an integration suite, described in lean prose.
- The reader and the text form's reader are fuzzed.
- Every suite runs in ctest under `vgor.`, in the plain build and in the sanitizer builds,
  as p4's suites do.

## 7. Rules

- The coding rules bind vgor as they bind all of the tree's C.
- vgor is a program of commands and has no log. Its messages are built with `U_SStream` and
  written with `Pl_ConsoleWrite`, to the standard error stream.
- `source_audit.py` holds each part's includes, as listed in §3, and checks that nothing of
  `src/` is included except `base` and `platform`.

## 8. What the platform gains

In `src/platform/`, the one part p4 and vgor share, with their suite, built with step 3:
`Pl_Atan2` for the pose's arcs, `Pl_Cbrt` for the ramps' OKLab, `Pl_Log` for a light's
black body, and `Pl_Hypot` for lengths measured as JavaScript measures them.

## 9. Documentation

- This plan is internal.
- With step 4, two pages go into the published site: vgor's reference, and a guide for an
  agent that makes a user's floor plan and for that user, its upload with `curl` among it.

## 10. Steps

1. **The format and `check`** (built 2026-12-03). `tools/vgor/` is built by the tree, with its harness and its
   audit. `grph` gets the spec table, the document, the reader, the writer and the check, and
   `vgor check` comes with them. The suites for them cover every fault refused, every
   library file read, checked and written back to its octets, the specification's tables
   found, and the reader fuzzed. The conformance cases for refused files are written, and
   the browser's suite reads them too.
2. **The text form** (built 2026-12-03). `compile` and `decompile`, to the library's octets. `spec.mjs` compiles
   with vgor, and `text.mjs` goes.
3. **The picture** (built 2026-12-03). `library`, `pose`, `raster`, `font`, `paint` and
   `png`, then `render`, held to the conformance poses and Chrome's pictures, made first.
   `spec.mjs` renders the stills with vgor, and `grph.mjs` goes.
4. **The documents** (written 2026-12-03, for the owner's read). `docs/tools/vgor.md`, the
   reference, and `docs/guides/floor-plan.md`, the guide, each written and revised by fresh
   agents, then tried by an agent that had only them: it made an L-shaped flat's plan, and
   what it had to guess was written in, render's two silent cases among it.

## 11. The font

vgor's labels are Inter 4.1, which the owner named beside Satoshi on 2026-12-03, under the
SIL Open Font License. The web page draws its labels in the system's font; vgor's pictures
draw them in Inter, and the reference pictures were made with Inter so the two compare.

- **What is carried.** The regular, medium and semi-bold faces, which a CSS weight picks as a
  browser does: up to 400 the regular, to 500 the medium, past it the semi-bold. Each holds
  ASCII, Latin-1 and Windows-1252's others, the dashes, quotes, thin spaces, arrows and the
  minus: 225 glyphs, their outlines in quadratic curves and their advances in the font's
  units, and each pair's kerning, some 5,500 pairs a face.
- **Kerning.** Chrome applies the font's kerning, so a pair's is what HarfBuzz gives when it
  shapes the two; ligatures and contextual forms are not applied. A text's width is
  Chrome's to the unit.
- **Where it lies.** The data is generated C, `tools/vgor/font/inter.c`, beside the font's
  licence, `OFL.txt`, outside vgor's parts: it is Inter's, under Inter's copyright, not the
  tree's. `font_maker.c` makes it, `vgor_font_maker`, a target where `pkg-config` finds
  HarfBuzz; it is run by hand when the font changes:

  ```sh
  build/tools/vgor/vgor_font_maker tools/vgor/font/inter.c 400=Inter-Regular.ttf 500=Inter-Medium.ttf 600=Inter-SemiBold.ttf
  ```
- **The baseline.** A label's top is a canvas's top baseline: its baseline lies the font's
  typographic ascent, of an em its ascent and descent fill, below.
