# vgor

## Overview

vgor makes graphic files, the `.grph` files that hold a floor plan or a device's picture. You write a graphic as JSON, its text form, and compile it into a file. vgor then checks the file, renders it to a PNG, or decompiles it back to text.

![Five columns, read left to right. On the left is the text form, the JSON you write. The compile command turns it into the graphic file in the middle, which is highlighted; the decompile command turns the file back into text. To the right of the file, render draws it into a picture and takes the files its instances name from a library root above it, check reports each file good or lists its problems, and curl, which is not part of vgor, uploads the file to the gateway.](../images/vgor-commands.png)

`compile` doesn't run `check`'s tests, so run `check` on every file you compile.

The program is built at `build/tools/vgor/vgor`. The examples call it `vgor` and run from the top of the tree.

## Commands

vgor writes every message to standard error and nothing to standard output. When all goes well, only `check` prints anything.

### Compile a text form

`vgor compile <text> <file>`

Compiles a text form into a graphic file, replacing any file at that path.

**Arguments**

| Name | Meaning |
| --- | --- |
| `<text>` | the text form, JSON, 2 MiB at most |
| `<file>` | the graphic file to write |

**Example**

`docs/formats/graphics/example/storeys.json` is two storeys of one building: it places the file `example/flat` twice, the first floor above the ground floor, and names each storey beside its stairwell. Laid out more compactly, it reads:

```json
{
  "grph": 0,
  "points": {
    "first": [0, 0],
    "ground": [0, 8400]
  },
  "textStyles": {
    "storey": {"size": 200, "colour": 1, "weight": 600, "align": "centre"}
  },
  "texts": {
    "first": {"style": "storey", "at": [8200, 5900], "text": "FIRST FLOOR"},
    "ground": {"style": "storey", "at": [8200, 14300], "text": "GROUND FLOOR"}
  },
  "instances": {
    "ground": {"id": 1, "file": "example/flat", "at": "ground"},
    "first": {"id": 2, "file": "example/flat", "at": "first"}
  }
}
```

The point, the text and the instance named `first` share a name. That is allowed, because each kind has its own names.

```sh
vgor compile docs/formats/graphics/example/storeys.json storeys.grph
```

**Prints** nothing when the file is written.

**Exit status**

| Status | Line | When |
| ---: | --- | --- |
| 0 | | the file is written |
| 1 | `typo.json:4:26: a key of no meaning here` | the text form is refused, at its line and column ([Text form faults](#text-form-faults)) |
| 1 | `huge.json: larger than 2 MiB, the most vgor compiles` | the text form is too large |
| 1 | `big.json: its file would pass 1 MiB, the most a gateway takes` | the compiled file would be too large |
| 1 | `<text>: too large for vgor's memory` | vgor cannot hold what it compiles |
| 2 | `missing.json: cannot be read` | the text form is missing or unreadable |
| 2 | `/nonexistent/x.grph: cannot be written` | the file cannot be written there |
| 2 | `usage: vgor compile <text> <file>` | not two arguments |

### Check a file

`vgor check <file>... [--root <dir>]...`

Checks that each file can be read, that every id is unique, that every reference names an object of the right kind, that no group or symbol contains itself, and that every file and symbol its instances name is in the library.

**Arguments**

| Name | Meaning |
| --- | --- |
| `<file>...` | one or more graphic files |
| `--root <dir>` | a folder the files an instance names are found in, as `render` takes it; give it more than once, and the first that holds a file wins. Without one, `graphics/` in the current folder |

**Example**

The flat it places is one of the format page's examples, not the library's, so its folder is a root too:

```sh
vgor check storeys.grph --root graphics --root docs/formats/graphics
```

```text
storeys.grph: good
```

**Prints** `<file>: good` for each good file. For any other file it prints why: one line when the file cannot be read, or one line for each problem. A problem's line gives the chunk, the record counted from 0, the field and its value, then the problem with its name in brackets.

**Warns** of a device mark placed where it meets something, in a good file that draws a plan. Each mark, an instance of a `mark/` file, is posed at its reach, every input at its most, so a light is drawn lit with its rays at full brightness and a motion sensor with its waves. A mark is warned of when its box then reaches past the box of its room's floor, a path tagged `room`, which means over a wall, or when it meets the box of another instance the plan places, drawn at rest, unless it lies wholly over that instance, as a light over its table does. Two marks that meet are warned of once. Boxes are square to the plan, and a mark's is taken at the scale its instance gives it. A warning changes nothing of the exit status:

```text
furnished.grph: warning: mark 52 at its reach meets instance 12 [mark-overlap]
furnished.grph: warning: mark 43 at its reach meets a wall [mark-wall]
furnished.grph: good
```

The check does not see everything the Plan page shows. The page draws a mark at a size of its own and puts its name and state under it; leave room for those words, about three times the mark's reach below it and as wide as the name. A door or a window is taken shut, as the page draws one bound to nothing, so give a door's swing its room yourself. A round piece, such as a plant, is taken as its square box.

**Exit status**: the worst status of any file.

| Status | Line | When |
| ---: | --- | --- |
| 0 | `storeys.grph: good` | the file is good |
| 1 | `bad.grph: not a RIFF of form GRPH, at octet 0 [not-riff]` | the file is not a graphic file ([Faults](#faults)) |
| 1 | `cycle.grph: GRUP record 0, parent 1: a group whose parents go round [group-cycle]` | the file has a problem ([Problems](#problems)) |
| 1 | `flat.grph: instance 20: mark/lamp is in no root [library-file]` | an instance names a file or a symbol the library lacks ([Problems](#problems)) |
| 1 | `big.grph: larger than 1 MiB, the most a gateway takes` | the file is too large |
| 1 | `<file>: too large for vgor's memory` | vgor cannot hold the file |
| 2 | `missing.grph: cannot be read` | the file is missing or unreadable |
| 2 | `usage: vgor check <file>... [--root <dir>]...` | no file was given, or `--root` without its folder |

### Render a picture

`vgor render <file> <picture.png> [--symbol <name>] [--input [<chain>:]<name>=<value>]... [--time <ms>] [--size <w>x<h>] [--dark] [--root <dir>]...`

Draws a graphic file into a PNG, with the inputs given and at the time asked. The drawing is fitted into the picture with a margin of 16 pixels, its proportions kept.

**Arguments and options**

| Name | Meaning |
| --- | --- |
| `<file>` | the graphic file to draw |
| `<picture.png>` | the PNG to write |
| `--symbol <name>` | the symbol to draw. Default: the file's drawing if it draws anything outside its symbols, else its first symbol. |
| `--input <name>=<value>` | a value for every instance that has an input of that name, and for the symbol drawn. Give up to 64 inputs. |
| `--input <chain>:<name>=<value>` | a value for one instance. The chain is the ids of the instances down to it, joined by `/`, such as `20` or `1/20`. An empty chain, `:name=value`, means the symbol drawn. |
| `--time <ms>` | the time to draw, in milliseconds after the inputs are given; default 0 |
| `--size <w>x<h>` | the picture's width and height in pixels, each 1 to 2048; default `480x480` |
| `--dark` | the dark theme's colours; default the light theme's |
| `--root <dir>` | a folder that holds the files the instances name: the file `kind/name` is `<dir>/kind/name.grph`. Give up to 8; the first that holds a file is used. Default: `graphics` in the current directory. |

An input's value is one of these:

| Value | Written |
| --- | --- |
| a number | `650`, `0.5` |
| a bool | `true`, `false` |
| a colour as x and y | `xy:<x>,<y>` |
| a colour temperature | `ct:<mired>` |
| a colour as hue and saturation | `hs:<hue>,<sat>`, hue 0 to 65535, saturation 0 to 254 |

Each instance starts its machines in their initial states. The inputs are given at time 0, and time then jumps to `--time` in one step. A state that plays its timeline once, or in a loop, shows where it is at that time; a state that scrubs follows its input and looks the same at any time. vgor sets a value at once; it doesn't ease towards it as the web app does.

**Example**

The storeys compiled above, with the library and the format page's examples as roots. Each storey is the whole of `example/flat`: four rooms and a stairwell, the kitchen's and the bath's fittings, furniture from `example/furniture`, and the library's doors, windows and marks. An input reaches one storey's device by its chain, the ids of the instances down to it. The living room's light is instance 41 of `example/flat`, and the ground floor is instance 1 of the storeys, so the ground floor's living room light is `1/41`; the first floor's hall light is `2/44`. Here the ground floor's living room and dining table are lit, and on the first floor the front door is open, the hall's light is on and its motion sensor sees someone:

```sh
vgor render storeys.grph storeys.png --root graphics --root docs/formats/graphics --size 960x1646 \
    --input 1/41:state/on=1 --input 1/42:state/on=1 --input 2/23:state/open=1 --input 2/44:state/on=1 --input 2/50:state/presence=1
```

![Two storeys of one building, one above the other, each the same L-shaped flat seen from above: a bedroom with a double bed and a wardrobe; a living room with a kitchen counter along one wall, a dining table with six chairs, two armchairs and a sofa; a bath with a toilet, a basin and a tub; a hall; and a stairwell with its stairs. Beside each stairwell is the storey's name, FIRST FLOOR above and GROUND FLOOR below. On the first floor the front door into the hall is open, the hall's light is lit in amber and the motion mark in the hall shows waves. On the ground floor the dining table's light and the living room's light are lit; its front door is shut and its hall is dark.](vgor/vgor-storeys.png)

**Prints** nothing when everything is drawn. When vgor has to leave something out, it prints a line and still writes the picture. Without the roots, no file `example/flat` is found:

```sh
vgor render storeys.grph storeys.png
```

```text
vgor: example/flat is in no root, its instances not drawn
```

| Line | When |
| --- | --- |
| `vgor: example/flat is in no root, its instances not drawn` | no root holds the file |
| `vgor: Lamp is no library name, of two parts of a-z, 0-9 and -; its instances not drawn` | an instance's `file` is not a library name |
| `badroot/mark/light.grph: not a RIFF of form GRPH, at octet 0 [not-riff]` | a root holds the file, but it is not a graphic file |
| `vgor: a drawing names more than 32 files; the rest are not drawn` | the drawing and the files it names name more than 32 files |
| `vgor: groups and instances nested deeper than 64 are not drawn` | groups and instances inside each other more than 64 deep |
| `vgor: the drawing walked a million members; the rest are not drawn` | the drawing places more than a million objects |
| `vgor: mark/light has no symbol named lamp; its instances not drawn` | an instance's `symbol` is not in its `file` |
| `vgor: an input given set no input of a symbol drawn: 20:state/open=1` | an `--input` names an input no symbol drawn has, or a chain that is no instance's |

**Exit status**

| Status | Line | When |
| ---: | --- | --- |
| 0 | none, or the lines above | the picture is written |
| 1 | `bad.grph: not a RIFF of form GRPH, at octet 0 [not-riff]` | the file is not a graphic file ([Faults](#faults)) |
| 1 | `big.grph: larger than 1 MiB, the most a gateway takes` | the file is too large |
| 1 | `vgor: the file is past the run's memory` | vgor cannot hold the file |
| 1 | `vgor: the files the drawing names are past the run's memory` | vgor cannot hold the files it names |
| 1 | `vgor: the drawing is past the run's memory` | vgor cannot hold what it draws |
| 1 | `vgor: the picture is past the run's memory` | vgor cannot hold the picture |
| 2 | `missing.grph: cannot be read` | the file is missing or unreadable |
| 2 | `vgor: drives.grph has no symbol named knob` | `--symbol` names no symbol of the file |
| 2 | `vgor: the picture is not written: /nonexistent/d.png` | the picture cannot be written there |
| 2 | `vgor: no option --zoom` | an option render does not have, then the usage line |
| 2 | `vgor: no value given to --time` | an option without its value, then the usage line |
| 2 | `vgor: no input of [<chain>:]<name>=<value>, a value a number, true, false, xy:, ct: or hs: level` | an input not written as shown, or a 65th, then the usage line |
| 2 | `vgor: no time in milliseconds: -5` | a time not a number, or below 0, then the usage line |
| 2 | `vgor: no size of <width>x<height>, each 1 to 2048: 4000x10` | a size not written as shown, then the usage line |
| 2 | `vgor: more roots than 8` | a ninth `--root`, then the usage line |
| 2 | the usage line below | not one file and one picture |

The usage line:

```text
usage: vgor render <file> <picture.png> [--symbol <name>] [--input [<chain>:]<name>=<value>]... [--time <ms>] [--size <w>x<h>] [--dark] [--root <dir>]...
```

### Decompile a file

`vgor decompile <file> <text>`

Writes a graphic file as its text form, which compiles back to the same file.

**Arguments**

| Name | Meaning |
| --- | --- |
| `<file>` | the graphic file to read |
| `<text>` | the text form to write |

A file keeps only the names of its symbols and their inputs. `decompile` names every other object by its kind and id, so `p3` is point 3:

| Prefix | Kind |
| --- | --- |
| `p` | point |
| `st` | style |
| `ts` | text style |
| `pa` | path |
| `g` | group |
| `t` | text |
| `i` | instance |
| `tl` | timeline |
| `m` | machine |
| `s` | state |

**Example**

```sh
vgor decompile storeys.grph storeys-back.json
```

`storeys-back.json`:

```json
{
  "grph": 0,
  "points": {
    "p3": {
      "id": 3,
      "at": [
        0,
        0
      ]
    },
    "p4": {
      "id": 4,
      "at": [
        0,
        8400
      ]
    },
    "p8": {
      "id": 8,
      "at": [
        8200,
        5900
      ]
    },
    "p9": {
      "id": 9,
      "at": [
        8200,
        14300
      ]
    }
  },
  "styles": {},
  "textStyles": {
    "ts5": {
      "id": 5,
      "size": 200,
      "colour": 1,
      "weight": 600,
      "align": "centre"
    }
  },
  "groups": {},
  "paths": {},
  "texts": {
    "t6": {
      "id": 6,
      "style": "ts5",
      "at": "p8",
      "text": "FIRST FLOOR"
    },
    "t7": {
      "id": 7,
      "style": "ts5",
      "at": "p9",
      "text": "GROUND FLOOR"
    }
  },
  "instances": {
    "i1": {
      "id": 1,
      "file": "example/flat",
      "at": "p4"
    },
    "i2": {
      "id": 2,
      "file": "example/flat",
      "at": "p3"
    }
  },
  "tags": [],
  "symbols": {}
}
```

**Prints** nothing when the text is written.

**Exit status**

| Status | Line | When |
| ---: | --- | --- |
| 0 | | the text is written |
| 1 | `bad.grph: not a RIFF of form GRPH, at octet 0 [not-riff]` | the file is not a graphic file ([Faults](#faults)) |
| 1 | `big.grph: larger than 1 MiB, the most a gateway takes` | the file is too large |
| 1 | `<file>: its text would pass 2 MiB, the most vgor compiles, or vgor's memory` | the text would be too large |
| 2 | `missing.grph: cannot be read` | the file is missing or unreadable |
| 2 | `/nonexistent/x.json: cannot be written` | the text cannot be written there |
| 2 | `usage: vgor decompile <file> <text>` | not two arguments |

## Exit status

| Status | Means |
| ---: | --- |
| 0 | done: the files are good, or the file, text or picture is written |
| 1 | refused: a file or text form is not right, too large, or past vgor's memory |
| 2 | the command was wrong, or a file it names cannot be read or written |

Without a command, or with one it does not know, vgor prints its usage and exits with 2:

```text
usage:
vgor check <file>... [--root <dir>]...
vgor compile <text> <file>
vgor decompile <file> <text>
vgor render <file> <picture.png> [--symbol <name>] [--input [<chain>:]<name>=<value>]... [--time <ms>] [--size <w>x<h>] [--dark] [--root <dir>]...
```

## Text form

The text form is one JSON object. It has no comments.

![Four rows. On top is the groups section. Below it, highlighted, are the three sections of what is drawn: paths, texts and instances. Each names the group it sits in by the key group, with an arrow up. Below each is the section it names: a path names a style by style, a text a text style by style, an instance a symbol by symbol, and a symbol names its root group, with an arrow back up to groups. At the bottom is the points section: paths name their points by start and segments, texts and instances by at.](../images/vgor-text-form.png)

Objects refer to each other by name. What is drawn sits in a group and uses points and styles; an instance places a symbol, whose root is a group.

### Sections

| Key | Value | Holds |
| --- | --- | --- |
| `grph` | `0` | the version; required |
| `points` | object | [points](#points) by name |
| `styles` | object | [styles](#styles), how paths are drawn, by name |
| `textStyles` | object | [text styles](#text-styles), how texts are drawn, by name |
| `groups` | object | [groups](#groups) by name |
| `paths` | object | [paths](#paths) by name |
| `texts` | object | [texts](#texts), the labels, by name |
| `instances` | object | [instances](#instances) by name |
| `tags` | array | [tags](#tags) |
| `symbols` | object | [symbols](#symbols) by name, each with its inputs and behaviour |

Every section may be left out. `compile` refuses a key it does not know, in any object, so a misspelt key is never lost.

### Units

| Of | Written in | Kept as |
| --- | --- | --- |
| a coordinate, a length, a width, a size | millimetres, x to the right and y down | tenths of a millimetre, rounded |
| an angle | degrees, clockwise | thousandths of a degree |
| an opacity, a trim, a place, an easing's parameter | a fraction, 1 the whole | thousandths |
| a scale, a speed | a factor, 1 as drawn or at the timeline's own pace | thousandths |
| a time | milliseconds | milliseconds |
| a colour | its number, 0 to 9, which the theme turns into a colour ([Drawing](../formats/graphics.md#drawing)) | the same |
| an input's `min`, `max`, `initial`, a test's `a` and `b`, a `divisor` | the item's own numbers | the same |

A whole number, such as an `order` or a colour, must fit its field: `order` holds −32768 to 32767.

### Names and ids

- **A name** is an object's key in its section. Each kind has its own names, so a point, a path, a text and an instance may share one.
- **A reference** is the name of another object. Some keys may name several kinds, such as a tag's object. `compile` refuses a name there that fits two of them; rename one.
- **Inputs** and **timelines** are named within their symbol, **states** within their machine. Two symbols may each have an input `state/on`.
- **A point** can be written in place, as `[x, y]`, wherever a point is named. Such a point has no name.
- **An id** is a whole number from 1 to 4294967295, unique in the file across every kind. Give one with `"id"`. An object without one gets the lowest free id, in the order the objects come.
- **Give an instance an id** when anything outside the file addresses it, such as a resource link or a chain of `--input`. An id vgor gives changes when objects are added before it.

### Defaults

A key left out takes its default. For most keys, `0`, `false`, `""` and `null` mean the default too. `scale` and `opacity` take theirs only when left out or `null`, so an opacity of `0` stays `0`.

A key marked required must be given. `compile` refuses some missing ones. A missing reference, such as a path's `style`, compiles, and `check` reports it as `reference-none`.

### Points

`"name": [x, y]`, `"name": [x, y, z]`, or `"name": {"id": 5, "at": [x, y]}`.

| Key | Value | Default |
| --- | --- | --- |
| `id` | the point's id | the lowest free |
| `at` | `[x, y]` or `[x, y, z]`, millimetres | required in this form; a missing z is 0, which a flat drawing ignores |

### Styles

| Key | Value | Default |
| --- | --- | --- |
| `id` | the style's id | the lowest free |
| `width` | the line's width, millimetres; 0 a hairline of one pixel | 0 |
| `stroke` | the line's colour number | 0 |
| `fill` | the fill's colour number; for a `ramp` fill, the ramp's number | 0 |
| `fillKind` | `none`, `solid`, `hatched`, `ramp`, `glow` | `none` |
| `line` | `solid`, `dashed`, `dotted`, `none` | `solid` |
| `cap` | `butt`, `round`, `square` | `butt` |
| `join` | `miter`, `round`, `bevel` | `miter` |

### Text styles

| Key | Value | Default |
| --- | --- | --- |
| `id` | the text style's id | the lowest free |
| `size` | the letters' height, millimetres | 4 |
| `colour` | a colour number | 0 |
| `weight` | a font weight such as 400 or 600, kept in hundreds | 400 |
| `align` | `left`, `centre`, `right`, to the text's `at` | `left` |

### Groups

| Key | Value | Default |
| --- | --- | --- |
| `id` | the group's id | the lowest free |
| `parent` | the group this one sits in | none: the drawing |
| `origin` | the point the group's frame is placed at, in its parent's frame | (0, 0) |
| `clip` | a path; the group's members are drawn only inside it | none |
| `rotation` | degrees | 0 |
| `scale` | a factor, or `[x, y]` for each axis | 1 |
| `opacity` | a fraction, times the parent's | 1 |
| `order` | its place among its parent's members, the higher drawn over the lower | 0 |
| `symbol` | `true`: a symbol's root, drawn only where an instance places it | `false` |

### Paths

| Key | Value | Default |
| --- | --- | --- |
| `id` | the path's id | the lowest free |
| `group` | the group it is drawn in | none: the drawing |
| `style` | a style | required |
| `start` | the point it starts at | required |
| `segments` | an array of [segments](#segments) | none |
| `closed` | `true`: each outline ends where it began | `false` |
| `order` | its place among its group's members | 0 |

A path is filled by the nonzero rule: outlines wound the same way round add up where they overlap, and an outline inside another, wound the other way, cuts a hole.

### Segments

A segment is an array, its kind first. Each goes on from where the last one ended.

| Segment | Goes |
| --- | --- |
| `["line", p]` | in a line to `p` |
| `["move", p]` | to `p` without drawing, starting another outline of the path: a hole, a second wall |
| `["arc", end, centre]` | in an arc to `end` about `centre`, clockwise; its radius is the distance from where it starts to `centre` |
| `["arc", end, centre, "ccw"]` | the same, counter-clockwise |
| `["circle", centre]` | a whole circle about `centre`, clockwise, from where it begins back to there |
| `["circle", centre, "ccw"]` | the same, counter-clockwise |
| `["cubic", c1, c2, end]` | in a curve to `end`, pulled towards the control points `c1` and `c2` |

Each point is a name or `[x, y]`. `decompile` writes a clockwise arc with `"cw"` as its fourth element, which means the same as none.

### Texts

A text is a label.

| Key | Value | Default |
| --- | --- | --- |
| `id` | the text's id | the lowest free |
| `group` | the group it is drawn in | none: the drawing |
| `style` | a text style | required |
| `at` | its anchor, the top of its first line | required |
| `text` | what it says; a line feed breaks a line | `""` |
| `maxWidth` | millimetres, where its lines break; 0 never | 0 |
| `order` | its place among its group's members | 0 |
| `input` | an input of the symbol the text is drawn in. Its value replaces the first `{}` of the text, or is the whole text when that is `""`. | none |
| `divisor` | what the input's value is divided by before it is shown | 1 |
| `decimals` | digits shown after the point, 6 at most | 0 |

### Instances

An instance draws one of three things: a symbol of this file, by `symbol`; a symbol of another file, by `file` and `symbol`; or another file's whole drawing, by `file` alone. To see a library file's symbols and their inputs, decompile it: `vgor decompile graphics/mark/light.grph light.json`.

| Key | Value | Default |
| --- | --- | --- |
| `id` | the instance's id | the lowest free |
| `group` | the group it is drawn in | none: the drawing |
| `symbol` | without `file`, a symbol of this file; with `file`, the name of a symbol in that file | none |
| `file` | another file's library name, `kind/name`: two parts of a-z, 0-9 and `-` joined by one `/`, such as `mark/light` | none |
| `at` | the point it is placed at | required |
| `rotation` | degrees | 0 |
| `scale` | a factor, or `[x, y]` for each axis | 1 |
| `mirror` | `"x"` negates x, `"y"` negates y, `"xy"` both | none |
| `order` | its place among its group's members | 0 |

### Tags

A tag gives an object a meaning that a page reads, such as a room's name. The renderer draws none.

| Place | Value |
| --- | --- |
| 0 | the object: a point, style, text style, path, group, text or instance; required |
| 1 | the key, a string such as `room`, `button` or `kind`; required |
| 2 | the value, kept as a string: `3` becomes `"3"` |

Example: `["floor", "room", "Study"]`.

### Symbols

A symbol is a group that instances can place, with the inputs that move it and what it does with them.

| Key | Value | Default |
| --- | --- | --- |
| `id` | the symbol's id | the lowest free |
| `root` | its root group; give that group `"symbol": true`, or the drawing draws it too | required |
| `inputs` | [inputs](#inputs) by name | none |
| `hits` | an array of [hits](#hits) | none |
| `drives` | an array of [drives](#drives) | none |
| `timelines` | [timelines](#timelines) by name | none |
| `machines` | [machines](#machines) by name | none |

![A row from left to right. Three sources on the left feed the symbol's input, which is highlighted: a device's item, a gesture on an object, and the --input option of render. From the input, two ways lead to a property of an object on the right. In the top way, a transition whose test holds leads to a state, the state plays its timeline, and the timeline's tracks set the property. In the bottom way, a drive sets the property at once. A dashed line runs from the input to the state, for a scrub or loop state that follows the input's value. Above, a transition taken and a state entered each send an event to the page.](../images/vgor-symbol.png)

An input moves the drawing in two ways. A drive sets a property at once; a machine's state plays a timeline that sets it over time.

This fader, `example/drives` of the format page, has three inputs and a drive for each:

```json
{
  "grph": 0,
  "styles": {
    "track": {"width": 3, "stroke": 3, "cap": "round"},
    "bar": {"width": 3, "stroke": 5, "cap": "round"}
  },
  "textStyles": {
    "level": {"size": 2.4, "colour": 1, "weight": 600},
    "muted": {"size": 2, "colour": 8, "weight": 600, "align": "centre"}
  },
  "groups": {
    "fader": {"symbol": true},
    "muted-g": {"parent": "fader", "order": 2}
  },
  "paths": {
    "track": {"group": "fader", "style": "track", "start": [0, 0], "segments": [["line", [50, 0]]]},
    "bar": {"group": "fader", "style": "bar", "order": 1, "start": [0, 0], "segments": [["line", [50, 0]]]}
  },
  "texts": {
    "level": {"group": "fader", "style": "level", "at": [55, -1.3], "text": "{} %", "input": "level", "divisor": 10},
    "muted": {"group": "muted-g", "style": "muted", "at": [25, 3], "text": "MUTED"}
  },
  "symbols": {
    "fader": {
      "root": "fader",
      "inputs": {
        "level": {"kind": "number", "min": 0, "max": 1000, "initial": 650},
        "colour": {"kind": "number", "min": 0, "max": 9, "initial": 5},
        "muted": {"kind": "bool", "initial": 0}
      },
      "drives": [["level", "bar", "trimEnd"], ["colour", "bar", "stroke"], ["muted", "muted-g", "visible"]]
    }
  }
}
```

The first drive's `bar` is the path, since `trimEnd` is a path's property. The second's is the style, since `stroke` is a style's.

### Inputs

An input named after an item, such as `state/on` or `state/bri`, takes that item's value from the device the instance follows. Any other input takes its value from a hit or from the page.

| Key | Value | Default |
| --- | --- | --- |
| `id` | the input's id | the lowest free |
| `kind` | `bool`, `number`, `trigger`, `colour` | `number` |
| `min` | its least value | 0 |
| `max` | its greatest value | 1 |
| `initial` | its value before any is given | 0 |

A scrub or loop state reads where the value lies between `min` and `max`.

### Hits

A hit turns a gesture on an object into a trigger.

| Place | Value |
| --- | --- |
| 0 | the object: a path, group or text; required. An instance is accepted but takes no gesture. |
| 1 | the gesture: `press`, `release`, `click`, `enter`, `leave`; required |
| 2 | the input it gives a trigger to; required |

Example: `["key1", "click", "press1"]`.

### Drives

A drive sets an input's value into one property of one object, at once.

| Place | Value |
| --- | --- |
| 0 | the input; required |
| 1 | the object, of a kind the property is of; required |
| 2 | the [property](#properties); required |

A drive sets the value as it is, in the file's own units: tenths of a millimetre, thousandths of a degree, thousandths. An input of 0 to 1000 drives `trimEnd` from nothing to whole, as the fader's `level` does.

### Timelines

| Key | Value | Default |
| --- | --- | --- |
| `id` | the timeline's id | the lowest free |
| `length` | milliseconds | 0 |
| `tracks` | an array of tracks | none |

A track sets one property of one object over time: `[object, property, keys]`.

| Place | Value |
| --- | --- |
| 0 | the object, of a kind the property is of; required |
| 1 | the [property](#properties); required |
| 2 | an array of keys |

A key is the property's value at a time: `[time, value]`, `[time, value, easing]`, or `[time, value, "cubic", [e1, e2, e3, e4]]`.

| Place | Value | Default |
| --- | --- | --- |
| 0 | milliseconds | 0 |
| 1 | the value, in the property's unit of the text form | 0 |
| 2 | how it goes to the next key: `step`, `linear`, `cubic` | `linear` |
| 3 | a cubic's four parameters, fractions, as CSS's `cubic-bezier` | `[0, 0, 1, 1]` |

Example, from the switch of the format page: `["lit1", "opacity", [[0, 1], [150, 1], [700, 0]]]`.

### Machines

| Key | Value | Default |
| --- | --- | --- |
| `id` | the machine's id | the lowest free |
| `initial` | the state it starts in | required |
| `states` | states by name | none |
| `transitions` | an array of transitions | none |

A state:

| Key | Value | Default |
| --- | --- | --- |
| `id` | the state's id | the lowest free |
| `timeline` | a timeline of the symbol, which the state plays | none |
| `mode` | `once`: plays the timeline, then goes to `next`; `loop`: plays it over and over; `scrub`: shows it at the input's place | `once` |
| `input` | the input a `scrub` follows, or that sets a `loop`'s pace | none |
| `speed` | a `loop`'s pace, a factor of the timeline's own; 0 means 1 | 0 |
| `next` | the state a `once` state goes to; none stays | none |
| `event` | the [event](#events) it sends when entered | none |

A transition:

| Key | Value | Default |
| --- | --- | --- |
| `from` | the state it leaves; `"*"` any | any |
| `to` | the state it enters | required |
| `input` | the input whose values it tests | required |
| `test` | `equal` to `a`, `unequal` to `a`, `below` `a`, `above` `a`, `within` `a` to `b` both included, or `any` value | `any` |
| `a` | the test's number | 0 |
| `b` | `within`'s second number | 0 |
| `crossfade` | milliseconds; kept, not played | 0 |
| `event` | the [event](#events) it sends when taken | none |

Example, from the switch of the format page: `{"from": "*", "to": "flash3", "input": "state/buttonevent", "test": "within", "a": 3000, "b": 3999}`.

### Events

An event is what a state or a transition sends to the page: `[name, value]` or `[name, value, id]`.

| Place | Value | Default |
| --- | --- | --- |
| 0 | the name: `toggle`, `on`, `off`, or one the page reads | required |
| 1 | a whole number | 0 |
| 2 | its id | the lowest free |

Events of the same name and value are one event in the file. Example: `["button", 3002]`.

### Properties

What a track keys and a drive sets.

| Property | Of | In a key | Set by a drive |
| --- | --- | --- | --- |
| `x`, `y`, `z` | a point | millimetres | tenths of a millimetre |
| `rotation` | a group or an instance | degrees | thousandths of a degree |
| `scaleX`, `scaleY` | a group or an instance | a factor | thousandths |
| `opacity` | a group | a fraction | thousandths |
| `trimStart`, `trimEnd` | a path | a fraction of its length | thousandths |
| `style` | a path | a style's name | a style's id |
| `textStyle` | a text | a text style's name | a text style's id |
| `visible` | a path, a group, a text or an instance | `true` or `false` | 1 or 0 |
| `stroke`, `fill` | a style | a colour number | a colour number |
| `width` | a style | millimetres | tenths of a millimetre |
| `place` | a style | a fraction along its ramp | thousandths |

## Messages

### Text form faults

`compile` refuses a text form at the first fault it finds, with exit status 1. The line is `<text>:<line>:<column>: <fault>`.

| Fault | Example |
| --- | --- |
| not JSON | `json.json:1:1: not JSON` |
| `grph` missing or not 0 | `version.json:1:1: "grph" is not 0` |
| a key the form does not know there | `typo.json:4:26: a key of no meaning here` |
| a key twice in one object | `key-twice.json:1:44: a key given twice` |
| a value of the wrong JSON type | `type.json:1:23: a value of the wrong type` |
| a number outside its field | `range.json:1:42: a number its field cannot hold` |
| an id not a whole number from 1 | `id.json:1:36: an id no whole number from 1 to 2^32 - 1` |
| one id on two objects | `id-twice.json:1:81: an id given twice` |
| one name on two objects of a kind | `name-twice.json:1:37: a name given to two objects of its kind` |
| a name of no object | `name-unknown.json:1:42: names no object of a kind it may name` |
| a name of two objects it could mean | `name-ambiguous.json:1:74: names objects of two kinds it may name; rename one` |
| a value no enumeration has | `enum.json:1:45: no value of its enumeration` |
| a segment of no known kind | `segment.json:1:64: a segment not line, move, arc, circle or cubic` |
| a property of no known name | `property.json:1:138: no property of that name` |
| an input the symbol does not have | `input.json:1:91: no input of that name in its symbol` |
| a state the machine does not have | `state.json:1:164: no state of that name in its machine` |
| a timeline the symbol does not have | `timeline.json:1:149: no timeline of that name in its symbol` |
| a machine without `initial` | `no-initial.json:1:97: a machine without its initial state` |
| more than vgor can hold | `<text>:1:1: too large for vgor's memory` |

A fault about a key that was left out is reported where its object, or the text, starts.

### Problems

`check` reports each problem a file has. A file vgor compiled can have only the first four and the library's three; the others come from a file another tool wrote.

| Problem | Example | Means |
| --- | --- | --- |
| `reference-none` | `must.grph: PATH record 0, style: names no object, and must [reference-none]` | a required key is missing |
| `instance-empty` | `cycle.grph: INST record 0: an instance of neither a symbol nor a file [instance-empty]` | an instance has neither `symbol` nor `file` |
| `group-cycle` | `cycle.grph: GRUP record 0, parent 1: a group whose parents go round [group-cycle]` | a group is its own parent, or its parents' |
| `symbol-places-itself` | `self.grph: SYMB record 0 2: a symbol that places itself [symbol-places-itself]` | a symbol's root holds an instance of the symbol |
| `id-zero` | `id-zero.grph: PNTS record 3, id: an object of id 0 [id-zero]` | an object has id 0 |
| `id-twice` | `id-twice.grph: PNTS record 3, id 1: an id given twice [id-twice]` | two objects share an id |
| `reference-wrong-kind` | `reference-wrong-kind.grph: PATH record 0, style 1: names no object of a kind it may name [reference-wrong-kind]` | a reference names an object of the wrong kind |
| `segment-kind` | `segment-kind.grph: SEGS record 0, kind 9: a segment of no kind known [segment-kind]` | a segment of no known kind |
| `property-unknown` | `property-unknown.grph: DRIV record 0, property 999: a property not known [property-unknown]` | a drive or track names no known property |
| `run-past-chunk` | `run-past-chunk.grph: PATH record 0, first: its run past its chunk [run-past-chunk]` | a record's run goes past the end of its chunk |

The library's problems give the instance's id, as `--input` names it:

| Problem | Example | Means |
| --- | --- | --- |
| `library-file` | `flat.grph: instance 21: mark/lamp is in no root [library-file]` | no root holds the file an instance names |
| `library-symbol` | `flat.grph: instance 20: mark/light has no symbol named lamp [library-symbol]` | the file has no symbol of the instance's `symbol` |
| `library-name` | `flat.grph: instance 22: Bad is no library name [library-name]` | the instance's `file` is not `kind/name` of a-z, 0-9 and `-` |

A library file a root holds but the format refuses is said as a [fault](#faults) of that file, and counts as a problem of the file checked.

### Faults

A file that is not a graphic file is refused at the first fault, with exit status 1. The line is `<file>: <fault>, at octet <n> [<name>]`. A file vgor compiled has none; they come from a file that was cut short, damaged, or written by another tool.

| Name | Fault |
| --- | --- |
| `not-riff` | not a RIFF of form GRPH |
| `riff-size` | the RIFF's size is not the file's |
| `chunk-head-past-end` | a chunk's head past the end |
| `chunk-past-end` | a chunk past the end |
| `head-not-first` | HEAD is not first |
| `chunk-twice` | a chunk twice |
| `chunks-too-many` | more than 64 chunks |
| `head-too-short` | HEAD too short |
| `version-unknown` | a version not known |
| `strs-too-short` | STRS too short |
| `strs-past-size` | STRS past its size |
| `strs-not-size` | STRS not its size |
| `chunk-too-short` | a chunk too short for its count and record size |
| `record-too-short` | a record shorter than version 0's |
| `chunk-not-count` | a chunk not its count of records |
| `padding-past-end` | the last chunk's padding past the end |
| `no-head` | no HEAD |
| `text-not-utf8` | a text not UTF-8 |
| `text-past-strs` | a text past STRS |

## Related docs

- [Graphic files](../formats/graphics.md): what a file means, how it is drawn, its colours, and the library's files.
- [The floor plan guide](../guides/floor-plan.md): a plan from the user's floor plan image to the gateway, uploaded with `curl`.
- [/graphics](../api/graphics.md): uploading and serving graphic files.
