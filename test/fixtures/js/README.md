# JavaScript fixtures

`cases.txt` holds one-line programs for p4's DDF interpreter:
each with the `Attr.val` it runs with and the `Item.val` it starts from. Its lines
cover what the DDFs use (`docs/internal/ddf-js-survey.md`), the quirks they depend on
(`docs/internal/ddf-fixes.md`), and where an interpreter commonly goes wrong.

`expected.txt` holds, line for line, what deCONZ v2's own engine gives for them:
Duktape 2.7.0 (`DUK_VERSION` 20700), from deCONZ commit d35ca41c35b50fef17766b0335b6978dc21815e8,
`src/plugins/de_web/device_js/duktape.c` with its `duk_config.h`, compiled outside this
tree as a throwaway program: on the bench, `~/src/deconz/tmp/js-oracle/build.sh cases.txt >
expected.txt` rebuilds it from deCONZ v2's tree and answers again, for a case added. Each case ran in a fresh heap with `duk_peval_string`, as
deCONZ v2's `DeviceJs::evaluate` runs a DDF's script, after deCONZ v2's own rewrite of `let`
to `var` (`DDF_TryCompileAndFixJavascript`) when it did not compile. `Item.val` had a
setter that takes a bool, number or string and throws `TypeError` for anything else,
and `Attr.val` a getter only, as deCONZ v2's host objects have.

Each expected line is the result, then a tab, then `Item.val` afterwards, each as
`type:value`: `number:` with JavaScript's own number to string, `string:` and
`object:` as JSON, `boolean:`, `undefined`, `null`, or `error:` and the error's name.
The heap had deCONZ v2's `Utils.padStart`, its `String.prototype.padStart` polyfill and
`Utils.log10`, as `DJS_InitDuktape` installs them; the C function is deCONZ v2's, with its
`std::string` made a buffer. `R.item()` gave a new `RItem` each call, with `val` on the
prototype and an own `ridx`, as deCONZ v2's does, and refused a name that is no string. The
resource had no item but `Item`, so every name fell back to `Item`, as deCONZ v2's
`DJS_GetItemIndexHelper` takes `ridx` -1 for the current item.

## The corpus

`corpus.txt` holds every distinct JavaScript source of deCONZ v2's DDFs at the same commit,
408 of them: each inline `eval` of a parse, read or write, each `.js` file a DDF names
(resolved from the DDF's directory, then from `devices/`), and each `matchexpr`, one a
line as its kind (`parse`, `read`, `write`, `match`; a `.js` file takes the kind of the
first function that names it), a tab and the source, with `\\`, `\n`, `\t` and `\r`
escaped. `~/src/deconz/tmp/js-oracle/extract.py` wrote it from
`src/plugins/de_web/devices/`.

`corpus-expected.txt` holds what the same Duktape gives for each source against each of
18 scripted hosts, a line a run: `<source>/<host>`, the result, `Item.val` afterwards
(`-` for a matchexpr, which has `R` only, as in deCONZ v2) and the `R.item()` values the run
wrote, as `name=value;`. A host is a row of fixed tables: `Attr.val`, `Attr.id`, the
starting `Item.val`, what `R.item(name).val` reads (a date for `state/lastupdated`, a
version for `attr/swversion`, numbers for the other `attr/*` items, the row's value for
the rest; a value written is read back), the frame's octets, `ZclFrame.cmd`,
`payloadSize` and `isClCmd`, `SrcEp`, `R.endpoints`, `R.hasCluster` and the clock. The
tables are in `~/src/deconz/tmp/js-oracle/corpus.c` and, alike, in
`test/unit/js_corpus_test.c`, which runs p4 against them as `unit.js_corpus`; a table
changed is changed in both, and the answers made again: `corpus corpus.txt >
corpus-expected.txt`. The hosts are not deCONZ v2's C++ ones: what is held is that both
engines, given the same host, give the same answers.
