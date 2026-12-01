# JS

## Overview

The js module runs the JavaScript in DDFs, the files that describe how to read and drive each kind of device. It is a small interpreter for just the part of the language the DDFs use. It gives the same answers as Duktape, the engine deCONZ v2 uses, so a DDF works the same in both.

![Two paths side by side. On the left, the DDF loader compiles each script once into the highlighted compiled program, a tree that stays read-only once made. On the right, the device layer starts a run; js_run walks that same tree and asks js_native for built-ins and host objects, and js_native calls back up into the device layer for every Item, Attr or ZclFrame access. What a run makes goes into the caller's scratch arena. js_value sits under both paths.](../images/js-overview.png)

The module has no thread, no timer and no memory of its own, and keeps nothing from one run to the next.

## Parts

**js_lex** and **js_parse** turn a script into a tree. They accept only what the DDFs write, so a script using other syntax is refused when its DDF loads. A missing built-in is different. The script compiles, and only a call of it fails, when the script runs.

**js_run** executes the tree. A script's result is the value of the last statement it ran, as in Duktape. The caller depends on this: a write script's result is the value sent to the device, and a match expression's result decides whether a DDF fits. js_run also ends a script that runs too long or nests too deep.

**js_native** answers everything a script reaches that isn't one of its own variables. It works out built-ins such as Math and the string methods itself. Host objects such as Item and Attr hold no data. Each access to one is a call to the device layer.

**js_value** holds the values and the language's rules for converting and comparing them. Much of the work of matching Duktape is here, for example how a number becomes text or how `==` compares a string with a number.

## Interface

The **DDF loader** compiles a DDF's scripts when it compiles the DDF, the first time a device asks for it, and keeps the programs with the DDF. A script that doesn't compile leaves its DDF without that program.

The **device layer** runs a program whenever a device needs a value, and answers the host objects. It decides which host objects a run has, depending on what the script is for. It gets back a result, or an error saying what went wrong.

## How it works

### Compiled once

A script is compiled once, when its DDF is, into a tree that every run walks.

![Three rows. At the top, the source of an item's parse eval, Item.val = Math.round(Attr.val / 10). Below it, js_lex's tokens in a row, each with its type: names, punctuators, the number 10 and the end. At the bottom, js_parse's program, highlighted, a tree of 12 nodes kept in the DDF arena, made once and read-only from then on; an arrow marked each run leads to Js_Run, which walks it, and on to the scratch arena that holds the run's values.](../images/js-pipeline.png)

The language is the part of JavaScript the DDFs use, and no more. A script that uses more fails in one of two ways, at two different times.

![The keywords of the language as chips in two groups. Taken: var, let, const, if, else, for, while, switch, case, default, break, throw, new, true, false, null and in. Refused, drawn dashed: do, continue, function, return, try, catch, finally, typeof, instanceof, delete, void, this, with, class and debugger. Below, when each kind of failure shows: a function is refused by Js_Compile, once, when the DDF is compiled, and the DDF loads without that program; a call of a built-in the interpreter lacks, such as toLowerCase, compiles and fails with a TypeError at each run that reaches it.](../images/js-keywords.png)

### A run

The figure follows one run of an item's parse script, from the device layer's call to the result.

![A sequence with three lifelines: device layer on the left, js_native in the middle, js_run on the right, for the parse script Item.val = Math.round(Attr.val / 10) and a report of 2700. The device layer calls Js_Run with the program, the host and the scratch arena. js_run asks js_native for Attr.val, and js_native calls attrGet in the device layer, highlighted, which answers 2700. js_run divides by 10 itself, then calls Math.round, which js_native answers without leaving the module. js_run sets Item.val to 270, and js_native calls itemSet in the device layer, highlighted, which takes the value. js_run returns the result 270 to the device layer, which reads the result and the error and then rewinds the scratch arena.](../images/js-run.png)

The interpreter keeps no copy of device data. `Attr.val` and `Item.val` are calls into the device layer at the moment the script reaches them. Setting `Item.val` changes the item right away, so a script that fails later has still changed it.

### What a run has

Which host objects a script sees depends on what it is for. What the caller does with its result depends on that too.

![A table: six kinds of run down the side, the globals R, Item, Attr, ZclFrame and Param across, and what each run's result is taken as. A matchexpr has R alone, and its result says whether the DDF fits. An item's parse has R, Item, ZclFrame and, for an attribute, Attr; its result is not used. An item's write has R and a copy of its Item; its result is the value written. A command's values have R, Item and Param; the result is a target's value or a payload. A function file's parse has R, an Attr it sets, ZclFrame with length and value, and Param. Its read or write frame has R and Param, and its result is the payload as text. R is every run's, as are the built-ins.](../images/js-hosts.png)

### A run's memory

A run has no memory of its own. It borrows the caller's scratch arena, and points into the compiled program for names and constant strings.

![Two strips of memory, not to scale. Above, the DDF arena with the program, highlighted. Below, the caller's scratch arena. After what was there before comes Arena_Mark, then what the run makes: its variables, a string, an object and the result. An arrow from the run's variables up into the program: a name or a constant string is pointed at, not copied. An arrow back along the strip to the mark: Arena_Rewind, once the caller has what it needs.](../images/js-scratch.png)

## Rules

- Copy out a run's result or error before the caller rewinds the scratch arena. Nothing from a run survives the rewind.
- A run's strings can point into the compiled program, so the program must outlive every run.
- Anything new that loops must count steps, and anything new that nests must count depth. The limits keep a bad DDF from stalling the core queue or overflowing its stack. Raising the depth limit means checking that stack again.
- The expected answers in `test/fixtures/js/` come from Duktape. When p4 disagrees, p4 is wrong; the files are never edited to match p4.

## Testing

```sh
cd build
ctest -R '^(unit\.js|unit\.js_corpus|fuzz\.js)$'
```

`unit.js` runs short cases, and `unit.js_corpus` runs every script from deCONZ v2's DDFs. Both compare the results with Duktape's. `fuzz.js` feeds the compiler and the interpreter random and broken scripts, the same ones on every run. Configured with `-DDECONZ_FUZZ=ON` and LLVM clang, the same target builds for libFuzzer.

## Related docs

- [Architecture](../architecture.md): where the module sits among the layers.
- [ddf](ddf.md): how the DDFs load and where their scripts are compiled.
- [device](device.md): what each run is for and how it answers the host objects.
- `test/fixtures/js/README.md`: where the expected answers come from, and how to make them again.
- `src/js/js_run.h`: the host callbacks and what each error means.
