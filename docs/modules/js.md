# JS

## Overview

The js module runs the JavaScript in DDFs, the files that describe how to read and drive each kind of device. It is a small interpreter for just the part of the language the DDFs use. It gives the same answers as Duktape, the engine legacy deCONZ uses, so a DDF works the same in both.

![Two paths side by side. On the left, the DDF loader compiles each script once into the highlighted compiled program, a tree that stays read-only once made. On the right, the device layer starts a run; js_run walks that same tree and asks js_native for built-ins and host objects, and js_native calls back up into the device layer for every Item, Attr or ZclFrame access. What a run makes goes into the caller's scratch arena. js_value sits under both paths.](../images/js-overview.png)

The module has no thread, no timer and no memory of its own, and keeps nothing from one run to the next.

## Parts

**js_parse** turns a script into a tree. It accepts only what the DDFs write, so a script using other syntax is refused when its DDF loads. A missing built-in is different: the script compiles, and only calling it fails, when the script runs.

**js_run** executes the tree. A script's result is the value of the last statement it ran, as in Duktape. The caller depends on this: a write script's result is the value sent to the device, and a match expression's result decides whether a DDF fits. js_run also ends a script that runs too long or nests too deep.

**js_native** answers everything a script reaches that isn't one of its own variables. It works out built-ins such as Math and the string methods itself. Host objects such as Item and Attr hold no data; each access is a call to the device layer. A DDF function's own script also gets `ZclFrame.length`, `ZclFrame.value` and an `Attr` it can set, which no other script sees.

**js_value** holds the values and the language's rules for converting and comparing them. Much of the work of matching Duktape is here, for example how a number becomes text or how `==` compares a string with a number.

## Interface

The **DDF loader** compiles a DDF's scripts when it compiles the DDF, the first time a device asks for it, and keeps the programs with the DDF. A script that doesn't compile leaves its DDF without that program.

The **device layer** runs a program whenever a device needs a value, and answers the host objects. It decides which host objects a run has, depending on what the script is for. It gets back a result, or an error saying what went wrong.

## How it works

![A sequence with three lifelines: device layer on the left, js_native in the middle, js_run on the right, for the parse script Item.val = Math.round(Attr.val / 10) and a report of 2700. The device layer calls Js_Run with the program, the host and the scratch arena. js_run asks js_native for Attr.val, and js_native calls attrGet in the device layer, highlighted, which answers 2700. js_run divides by 10 itself, then calls Math.round, which js_native answers without leaving the module. js_run sets Item.val to 270, and js_native calls itemSet in the device layer, highlighted, which takes the value. js_run returns the result 270 to the device layer, which reads the result and the error and then rewinds the scratch arena.](../images/js-run.png)

The interpreter keeps no copy of device data. `Attr.val` and `Item.val` are calls into the device layer at the moment the script reaches them. Setting `Item.val` changes the item right away, so a script that fails later has still changed it.

## Rules

- Nothing from a run survives the caller's rewind, not even the result or the error message. A caller that needs them later copies them out first.
- A run's strings can point into the compiled program, so the program must outlive every run.
- Anything new that loops must count steps, and anything new that nests must count depth. The limits keep a bad DDF from stalling the core queue or overflowing its stack. Raising the depth limit means checking that stack again.
- The expected answers in `test/fixtures/js/` come from Duktape. When p4 disagrees, p4 is wrong; the files are never edited to match p4.

## Testing

```sh
cd build
ctest -R '^(unit\.js|unit\.js_corpus|fuzz\.js)$'
```

`unit.js` runs short cases, and `unit.js_corpus` runs every script from legacy deCONZ's DDFs. Both compare the results with Duktape's. `fuzz.js` feeds the compiler and the interpreter random and broken scripts, the same ones on every run. Configured with `-DDECONZ_FUZZ=ON` and LLVM clang, the same target builds for libFuzzer.

## Related docs

- [Architecture](../architecture.md): where the module sits among the layers.
- [ddf](ddf.md): how the DDFs load and where their scripts are compiled.
- [device](device.md): what each run is for and how it answers the host objects.
- `test/fixtures/js/README.md`: where the expected answers come from, and how to make them again.
- `src/js/js_run.h`: the host callbacks and what each error means.
