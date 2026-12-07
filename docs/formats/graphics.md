# Graphic files

## Overview

A graphic file holds a picture that moves with the devices' state: a floor plan, a door that opens with its contact, a light that shows its colour while it is on, a switch whose key lights when it is pressed. It is a RIFF file of form `GRPH`, named `.grph`. It holds geometry, how it is drawn, symbols placed as instances, and the timelines and state machines that move them; it holds no address of a device and no look of its own.

This page is the format's specification, version 0, frozen: a reader, a writer or a renderer can be written from it alone. The web app's `grph.js` is the reference reader and writer, its `grph-pose.js` and `grph-paint.js` the reference renderer, and the pictures on this page are played by them: where the page runs its script each picture is live, its inputs under it.

![A study: its walls, a door, a window, two lights and a thermometer](graphics/room.png)

The study above is [`example/room`](graphics/example/room.json). It places five instances of four files of the library: [`opening/door`](../../graphics/opening/door.json), [`opening/window`](../../graphics/opening/window.json), [`mark/light`](../../graphics/mark/light.json) twice and [`mark/climate`](../../graphics/mark/climate.json). A click on a light toggles it.

**What a file leaves to the page.** A colour is a number the page's theme maps, a fill or a line a kind, so one file looks at home in a light and a dark theme. Which device an instance follows is a resource link's, outside the file, so a plan moves between gateways unchanged.

## Conventions

**Octets.** Little-endian, as RIFF is. A field is one of these types:

| Type | Octets | Holds |
| --- | ---: | --- |
| `u8`, `u16`, `u32` | 1, 2, 4 | an unsigned integer |
| `i16`, `i32` | 2, 4 | a signed integer, two's complement |
| a text | 4 | a `u32` index into `STRS`, from 1; 0 none |

**Units.** Every number is an integer:

| Of | Unit |
| --- | --- |
| a coordinate, a length, a width, a size | tenths of a millimetre, x to the right and y down |
| an angle | millidegrees, clockwise on the screen |
| a scale, an opacity, a trim, a ramp's place, a speed, an easing's parameter | thousandths, 1000 whole |
| a time | milliseconds |

A scale and an opacity of 0 are 0: a writer writes 1000 for an object drawn as it is.

**Ids.** Every record that can be referenced starts with its `u32` id, unique within the file across every kind: a point, a style, a text style, a path, a group, a label, a symbol, an input, an instance, an event, a timeline, a machine, a state. 0 is none. An id holds within its file; another file is named by its name.

**Runs.** A record that owns records of another chunk names them as a run: `first`, the place of the first in its chunk counted from 0, and `count`. A path's segments, a symbol's inputs, a timeline's tracks, a track's keys, a machine's states and its transitions are runs. A run past the end of its chunk is read as empty.

**Order.** An object's `order` (`i16`) places it among the members of its group: the higher drawn later, over the lower; equal ones by id.

![A disc of order 1 between cards of order 0 and order 2](graphics/order.png)

[`example/order`](graphics/example/order.json): three members of one group. Drag the disc: drawn in order 1, it passes over the card of order 0 and under the card of order 2, wherever it is.

**Points.** A point has no frame of its own: it is read in the frame of what names it. The origin of a group is read in the frame the group is placed in; the points of a path inside the group in the group's own.

## The file

A RIFF header, then the chunks:

| Offset | Octets | Holds |
| ---: | ---: | --- |
| 0 | 4 | `RIFF` |
| 4 | 4 | the size of what follows, the file's size less 8 |
| 8 | 4 | `GRPH`, the form |
| 12 | | the chunks, each a four-letter tag, a `u32` size and its body, padded to an even size by one octet that its size does not count |

`HEAD` comes first, 4 octets at least: its version, a `u16`, 0, and its flags, a `u16`, 0, which a reader does not read. A chunk comes once at most, 64 chunks at most, `HEAD` and those a reader does not know counted, in any order after `HEAD`. A file ends with its last chunk's padding, when it has one, and holds nothing after it.

`STRS` holds the texts: a `u32` count, then each text a `u16` length and that many octets of UTF-8. The first is index 1.

Every other chunk is a `u32` count, a `u32` record size, then the records, so its size is `8 + count × record size`. A record is at least as long as this version's; a reader takes the fields it knows from its start and skips the rest of each record. A chunk whose tag a reader does not know is skipped whole.

So a later version adds fields at a record's end and chunks of its own, and a reader of version 0 still reads the file; `HEAD`'s version changes only when a field's meaning does. The smallest file is 24 octets, a header and `HEAD` alone, and draws nothing. A line of 10 mm, laid out octet by octet as `grph.js` writes it:

<!-- grph:hex -->

```text
   0  52 49 46 46                         RIFF
   4  b8 00 00 00                         its size, 184: the octets after it
   8  47 52 50 48                         GRPH, the form
  12  48 45 41 44                         HEAD
  16  04 00 00 00                         its size, 4
  20  00 00                               version 0
  22  00 00                               flags, 0
  24  53 54 52 53                         STRS
  28  04 00 00 00                         its size, 4
  32  00 00 00 00                         0 texts
  36  50 4e 54 53                         PNTS
  40  28 00 00 00                         its size, 40
  44  02 00 00 00                         2 records
  48  10 00 00 00                         of 16 octets each
  52  01 00 00 00                         id 1
  56  00 00 00 00                         x 0
  60  00 00 00 00                         y 0
  64  00 00 00 00                         z 0
  68  02 00 00 00                         id 2
  72  64 00 00 00                         x 100
  76  00 00 00 00                         y 0
  80  00 00 00 00                         z 0
  84  53 54 59 4c                         STYL
  88  18 00 00 00                         its size, 24
  92  01 00 00 00                         1 record
  96  10 00 00 00                         of 16 octets each
 100  03 00 00 00                         id 3
 104  00 00 00 00                         width 0
 108  01 00                               stroke 1
 110  00 00                               fill 0
 112  00                                  fillKind 0, none
 113  00                                  line 0, solid
 114  01                                  cap 1, round
 115  01                                  join 1, round
 116  50 41 54 48                         PATH
 120  24 00 00 00                         its size, 36
 124  01 00 00 00                         1 record
 128  1c 00 00 00                         of 28 octets each
 132  04 00 00 00                         id 4
 136  00 00 00 00                         group 0
 140  03 00 00 00                         style 3
 144  01 00 00 00                         start 1
 148  00 00                               flags 0
 150  00 00                               order 0
 152  00 00 00 00                         first 0
 156  01 00 00 00                         count 1
 160  53 45 47 53                         SEGS
 164  18 00 00 00                         its size, 24
 168  01 00 00 00                         1 record
 172  10 00 00 00                         of 16 octets each
 176  01                                  kind 1, line
 177  00                                  flags 0
 178  00 00                               reserved
 180  02 00 00 00                         p1 2
 184  00 00 00 00                         p2 0
 188  00 00 00 00                         p3 0
```

<!-- /grph:hex -->

## The chunks

### Geometry

`PNTS`, the points. `z` is 0 while drawings are flat; a renderer of 2D draws x and y.

<!-- grph:PNTS -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `x` | i32 |
| 8 | `y` | i32 |
| 12 | `z` | i32 |

16 octets.

<!-- /grph:PNTS -->

`PATH`, a path: its `start` point, then each segment of its run to its end point. `group` is the group it is drawn in, 0 the drawing's own; `style` how it is drawn; `flags` whether it is closed.

<!-- grph:PATH -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `group` | u32 |
| 8 | `style` | u32 |
| 12 | `start` | u32 |
| 16 | `flags` | u16 |
| 18 | `order` | i16 |
| 20 | `first` | u32 |
| 24 | `count` | u32 |

28 octets.

<!-- /grph:PATH -->

`SEGS`, the segments, in runs of the paths. A segment goes from where the last ended:

| Kind | Goes |
| --- | --- |
| line | to `p1` |
| move | to `p1` without drawing, starting another outline of the path: a ring's hole, a second wall |
| arc | to `p1` about the centre `p2`, its radius the distance from where it starts to `p2`, clockwise when its flag says so; with the circle flag, a whole circle about `p2` back to where it starts, `p1` that point |
| cubic | to `p3`, by the control points `p1` and `p2` |

A closed path closes each of its outlines. A fill takes the non-zero rule, so a hole winds the other way round its outline.

<!-- grph:SEGS -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `kind` | u8 |
| 1 | `flags` | u8 |
| 2 | *reserved, 0* | u16 |
| 4 | `p1` | u32 |
| 8 | `p2` | u32 |
| 12 | `p3` | u32 |

16 octets.

<!-- /grph:SEGS -->

![A line, an arc, a circle, a cubic and a move, their points marked](graphics/segments.png)

[`example/segments`](graphics/example/segments.json): the points each segment names, marked; the dashed lines are an arc's radius and a cubic's control points. A click draws each path again, its trim growing, so the way each goes is seen.

![A cubic and its two control points, their handles dashed](graphics/cubic.png)

[`example/cubic`](graphics/example/cubic.json): a cubic from its start to `p3`, pulled towards `p1` and `p2`. Drag either control point's y: a drive moves the point, and the curve and the dashed handle that name it both follow.

`STYL`, how a path is drawn. `width` 0 is a hairline, one pixel wide at any scale. `stroke` and `fill` are colour numbers; a ramp fill's `fill` is a ramp's number. A path is filled unless its `fillKind` is none, and stroked unless its `line` is none.

<!-- grph:STYL -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `width` | i32 |
| 8 | `stroke` | u16 |
| 10 | `fill` | u16 |
| 12 | `fillKind` | u8 |
| 13 | `line` | u8 |
| 14 | `cap` | u8 |
| 15 | `join` | u8 |

16 octets.

<!-- /grph:STYL -->

![Three kinds of line, three caps and three joins](graphics/strokes.png)

[`example/strokes`](graphics/example/strokes.json): each kind of `line`, then each `cap` and each `join`. Drag the width: a drive sets it into the `width` of each line's style. The amber ticks are hairlines at the ends of each capped line: a butt cap stops at them, a round or a square cap goes half the width past.

| `fillKind` | Fills with |
| --- | --- |
| solid | its colour |
| hatched | lines of its colour at 45° |
| ramp | the colour at `place` along a ramp of the theme, a property that moves (below) |
| glow | its colour fading from the middle of its box to nothing at its edge |

![The five fill kinds](graphics/fills.png)

[`example/fills`](graphics/example/fills.json): each `fillKind` in a square of 10 mm. Drag the place to move the ramp's colour along its ramp.

### Labels

`TSTY`, how a label is drawn: `size` the height of its letters, `weight` in hundreds, 4 a regular and 6 a semi-bold weight, 0 read as 4; `align` to its anchor.

<!-- grph:TSTY -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `size` | i32 |
| 8 | `colour` | u16 |
| 10 | `weight` | u8 |
| 11 | `align` | u8 |

12 octets.

<!-- /grph:TSTY -->

`TEXT`, a label: its `text` at its `anchor`, the top of its first line, broken into lines at `maxWidth` when it is not 0 and at each line feed; a line 1.25 of its size below the last. With an `input`, one of the symbol it is drawn in, its text is a pattern whose first `{}` is the input's value divided by `divisor` (0 read as 1) and shown with `decimals` digits after the point, 6 at most. An empty text with an input shows the value alone.

<!-- grph:TEXT -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `group` | u32 |
| 8 | `style` | u32 |
| 12 | `anchor` | u32 |
| 16 | `maxWidth` | i32 |
| 20 | `text` | u32, a text |
| 24 | `order` | i16 |
| 26 | `decimals` | u8 |
| 27 | *reserved, 0* | u8 |
| 28 | `input` | u32 |
| 32 | `divisor` | i32 |

36 octets.

<!-- /grph:TEXT -->

![Labels aligned, in two weights and two sizes, and broken at a max width](graphics/labels.png)

[`example/labels`](graphics/example/labels.json): each amber dot is a label's anchor, the top of its first line. On the right, the dashed lines are 26 mm apart, the label's `maxWidth`. Drag the size: a track of each label's `textStyle` steps it to a style of that size. The labels on the left grow from their anchors as each is aligned, and the one on the right breaks into more lines.

![One value shown by four patterns](graphics/patterns.png)

[`example/patterns`](graphics/example/patterns.json): one input shown by four labels, each with its pattern, divisor and decimals written beside it. Drag the value to see how each divides and rounds it.

![An outdoor thermometer at −6.5 °C](graphics/frost.png)

[`example/frost`](graphics/example/frost.json): an outdoor thermometer from −20 to 40 °C, its label's pattern `{} °C`. Drag the temperature below zero: the label shows the value with its minus.

### Structure

`GRUP`, a group: a frame of its own, placed at its `origin` point, at (0, 0) when it names none or one that is not there, in the frame of its `parent` (0 the drawing's), turned by `rotation` and scaled; its members, the paths, labels, groups and instances that name it, are drawn in that frame, at its `opacity` times its parent's. With a `clip`, its members are drawn only inside that path, read in the frame the group is placed in. With the symbol flag it is a symbol's root, drawn only where an instance places it.

<!-- grph:GRUP -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `parent` | u32 |
| 8 | `origin` | u32 |
| 12 | `clip` | u32 |
| 16 | `rotation` | i32 |
| 20 | `scaleX` | i32 |
| 24 | `scaleY` | i32 |
| 28 | `opacity` | i32 |
| 32 | `order` | i16 |
| 34 | `flags` | u16 |

36 octets.

<!-- /grph:GRUP -->

![A group's frame turned, its grid and axes drawn in it](graphics/frames.png)

[`example/frames`](graphics/example/frames.json): a group placed at its origin, with a grid, two axes and the letter F as its members. Turn it, or scale it along either axis: its members are drawn in its frame, while the dashed axes, the drawing's own, stay where they are.

![An arm of two groups, the forearm's inside the upper arm's](graphics/arm.png)

[`example/arm`](graphics/example/arm.json): the forearm's group is a member of the upper arm's, its origin at the elbow. Turn the shoulder and the whole arm turns; turn the elbow and only the forearm does, in its parent's frame. The dashed arc is the hand's farthest reach.

![Two squares, the second in a group inside the first's](graphics/opacity.png)

[`example/opacity`](graphics/example/opacity.json): the child's group is a member of the parent's. Drag either opacity: the square in the child is drawn at the child's opacity times the parent's, so it fades with both.

![A lamp's glow clipped by the wall of its room](graphics/clip.png)

[`example/clip`](graphics/example/clip.json): the lamp's group is inside a group clipped by the outline of the room on the left. Move the lamp towards the wall. The lamp's frame moves with it, but the clip stays with the room, so the glow stops at the wall. The dashed circle, outside the clip, shows how far the glow reaches.

`SYMB`, a symbol: a `name`, its `root` group, and its inputs as a run of `INPT`.

<!-- grph:SYMB -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `name` | u32, a text |
| 8 | `root` | u32 |
| 12 | `first` | u32 |
| 16 | `count` | u32 |

20 octets.

<!-- /grph:SYMB -->

`INST`, an instance: a symbol drawn at its `position`, at (0, 0) when it names none or one that is not there, in the frame of its `group`, turned, scaled and mirrored. It draws one of three:

- a symbol of this file, by `symbol`'s id, `file` empty;
- a symbol of another file, by `file`, the file's name, and `symbolName`;
- another file whole, its drawing, by `file` alone.

Each instance runs its symbol on its own: its inputs, its states, its timelines' places. An instance inside another is addressed by the ids down to it, `17/4`: the instance 4 of the file that instance 17 draws.

<!-- grph:INST -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `group` | u32 |
| 8 | `symbol` | u32 |
| 12 | `file` | u32, a text |
| 16 | `symbolName` | u32, a text |
| 20 | `position` | u32 |
| 24 | `rotation` | i32 |
| 28 | `scaleX` | i32 |
| 32 | `scaleY` | i32 |
| 36 | `flags` | u16 |
| 38 | `order` | i16 |

40 octets.

<!-- /grph:INST -->

![One symbol placed four times, three of them lit](graphics/instances.png)

[`example/instances`](graphics/example/instances.json): one symbol of the file, a desk lamp, placed as drawn, scaled, mirrored and turned. Each instance keeps its own `state/on`, and a click on a lamp switches that lamp alone.

![The same furnished flat on two storeys, one above the other](graphics/storeys.png)

[`example/storeys`](graphics/example/storeys.json): two storeys of one building, the flat [`example/flat`](graphics/example/flat.json) placed whole on each, as a block of flats repeats its plan floor by floor. Each copy's objects are addressed by the ids down to them, so the hall light is `1/44` on the ground floor and `2/44` on the first, and each has a control of its own.

![A living room whose east wall is round, three small windows in it](graphics/round-room.png)

[`example/round-room`](graphics/example/round-room.json): a living room whose east wall is round, as in many older buildings, its furniture placed from [`example/furniture`](graphics/example/furniture.json). Its three windows are one symbol drawn for the curve with its origin at the wall's centre, so each instance is that symbol turned: open one, open the door, or click a light.

`TAGS`, a meaning given to an object, a key and a value, both texts: `room` `Study` of a room's floor, `button` `3` of a switch's key, `kind` `door`. A page reads them; the renderer draws none.

<!-- grph:TAGS -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `object` | u32 |
| 4 | `key` | u32, a text |
| 8 | `value` | u32, a text |

12 octets.

<!-- /grph:TAGS -->

![An L-shaped flat of four rooms beside the stairwell it opens on](graphics/flat.png)

[`example/flat`](graphics/example/flat.json): a flat of four rooms beside its stairwell, each room's floor a path tagged `room` and its name, which a page reads to name the room. Its doors and windows are the library's and its furniture [`example/furniture`](graphics/example/furniture.json)'s; open the front door, or switch a room's light by its control or a click.

### Behaviour

`INPT`, a symbol's input: a `name`, a `kind`, its `min` and `max`, its `initial` value.

- **An item's name**, `state/on`, `state/bri`, `state/open`, `state/buttonevent`, is given the value of that item of the device the instance follows: a bool 0 or 1, a number as the REST API has it.
- **Any other name**, `pressed`, is given by a gesture (`HITS`) or by the page by its name.
- **A trigger** is given 1 each time, its value of no meaning.
- **A colour**, named `state/colormode`, is the light's colour, not a number: the page gives its colour mode and its `xy`, `ct` or `hue` and `sat`. It is never tested; a drive sets a style's stroke or fill to it.

<!-- grph:INPT -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `name` | u32, a text |
| 8 | `kind` | u8 |
| 9 | *reserved, 0* | u8 |
| 10 | *reserved, 0* | u16 |
| 12 | `min` | i32 |
| 16 | `max` | i32 |
| 20 | `initial` | i32 |

24 octets.

<!-- /grph:INPT -->

`DRIV`, a drive: an input's value set straight into one property of one object, with no timeline.

<!-- grph:DRIV -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `input` | u32 |
| 4 | `object` | u32 |
| 8 | `property` | u16 |
| 10 | *reserved, 0* | u16 |

12 octets.

<!-- /grph:DRIV -->

![A fader, its bar trimmed to its level](graphics/drives.png)

[`example/drives`](graphics/example/drives.json): three drives, each setting an input straight into a property. The level goes into the bar's `trimEnd`, the colour number into its style's `stroke`, and the bool into the `visible` of the group that holds the word MUTED. Drag the level or the colour number, or tick Muted.

`TIME`, a timeline of a symbol: its `length` and its tracks. `TRAK`, a track: one property of one object, keyed by its run of `KEYS`. `KEYS`, a key: the `value` at its `time`, eased to the next key's by its `easing`: step holds it, linear goes straight, cubic goes as CSS's `cubic-bezier(e1, e2, e3, e4)` with each parameter in thousandths. Before its first key a track has the first key's value, after its last the last's. A property whose unit is an id, a colour's number or a flag is never eased.

<!-- grph:TIME -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `symbol` | u32 |
| 8 | `length` | u32 |
| 12 | `first` | u32 |
| 16 | `count` | u32 |

20 octets.

<!-- /grph:TIME -->

<!-- grph:TRAK -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `object` | u32 |
| 4 | `property` | u16 |
| 6 | *reserved, 0* | u16 |
| 8 | `first` | u32 |
| 12 | `count` | u32 |

16 octets.

<!-- /grph:TRAK -->

<!-- grph:KEYS -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `time` | u32 |
| 4 | `value` | i32 |
| 8 | `easing` | u8 |
| 9 | *reserved, 0* | u8 |
| 10 | *reserved, 0* | u16 |
| 12 | `e1` | i16 |
| 14 | `e2` | i16 |
| 16 | `e3` | i16 |
| 18 | `e4` | i16 |

20 octets.

<!-- /grph:KEYS -->

![Four dots, each eased its own way, part of the way along](graphics/easing.png)

[`example/easing`](graphics/example/easing.json): one timeline moves four dots, a track of `x` each, keyed with a different easing; the curve at the right of each row is its easing. Play it again, or drag its time: the same timeline is played by a once state or scrubbed by a scrub state.

`STMC`, a state machine of a symbol: its `initial` state, its states and its transitions. `STAT`, a state: it plays its `timeline` as its `mode` says, and sends its `event` when it is entered.

| Mode | The timeline's place |
| --- | --- |
| once | the time since the state was entered, held at the end; then it goes to `next`, 0 to stay; with no timeline it goes on at once |
| loop | turning at `speed` in thousandths of the timeline's own pace, 0 read as 1000; with an `input`, times that input's place between its min and max, so a meter turns with the power |
| scrub | the `input`'s place between its min and max, times the length: a door's angle with its contact |

`TRAN`, a transition: from the state `from` (0 any) to `to`, tested each time its `input` is given a value, a trigger's and a value given again included. `a` and `b` are its test's:

| Test | Holds when the value is |
| --- | --- |
| equal, unequal | `a`, other than `a` |
| below, above | less than `a`, more than `a` |
| within | from `a` to `b`, both included |
| any | anything: a second press of the same button is taken anew |

<!-- grph:STMC -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `symbol` | u32 |
| 8 | `initial` | u32 |
| 12 | `first` | u32 |
| 16 | `count` | u32 |
| 20 | `firstTransition` | u32 |
| 24 | `transitionCount` | u32 |

28 octets.

<!-- /grph:STMC -->

<!-- grph:STAT -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `timeline` | u32 |
| 8 | `mode` | u8 |
| 9 | *reserved, 0* | u8 |
| 10 | *reserved, 0* | u16 |
| 12 | `input` | u32 |
| 16 | `speed` | i32 |
| 20 | `next` | u32 |
| 24 | `event` | u32 |

28 octets.

<!-- /grph:STAT -->

<!-- grph:TRAN -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `from` | u32 |
| 4 | `to` | u32 |
| 8 | `input` | u32 |
| 12 | `test` | u8 |
| 13 | *reserved, 0* | u8 |
| 14 | *reserved, 0* | u16 |
| 16 | `a` | i32 |
| 20 | `b` | i32 |
| 24 | `crossfade` | u32 |
| 28 | `event` | u32 |

32 octets.

<!-- /grph:TRAN -->

`HITS`, a gesture taken: a press, a release, a click, the pointer entering or leaving `object`, given to `input` as a trigger. The object is a path, a label, or a group, which takes a gesture on anything drawn in it.

<!-- grph:HITS -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `object` | u32 |
| 4 | `gesture` | u8 |
| 5 | *reserved, 0* | u8 |
| 6 | *reserved, 0* | u16 |
| 8 | `input` | u32 |

12 octets.

<!-- /grph:HITS -->

`EMIT`, an event a symbol sends out: a `name` and a `value`, named by the states and transitions that send it.

<!-- grph:EMIT -->

| Offset | Field | Type |
| ---: | --- | --- |
| 0 | `id` | u32 |
| 4 | `name` | u32, a text |
| 8 | `value` | i32 |

12 octets.

<!-- /grph:EMIT -->

### Enumerations and flags

<!-- grph:enums -->

| Field | Values |
| --- | --- |
| `STYL` `fillKind` | 0 `none`, 1 `solid`, 2 `hatched`, 3 `ramp`, 4 `glow` |
| `STYL` `line` | 0 `solid`, 1 `dashed`, 2 `dotted`, 3 `none` |
| `STYL` `cap` | 0 `butt`, 1 `round`, 2 `square` |
| `STYL` `join` | 0 `miter`, 1 `round`, 2 `bevel` |
| `TSTY` `align` | 0 `left`, 1 `centre`, 2 `right` |
| `SEGS` `kind` | 1 `line`, 2 `arc`, 3 `cubic`, 4 `move` |
| `INPT` `kind` | 1 `bool`, 2 `number`, 3 `trigger`, 4 `colour` |
| `HITS` `gesture` | 1 `press`, 2 `release`, 3 `click`, 4 `enter`, 5 `leave` |
| `KEYS` `easing` | 0 `step`, 1 `linear`, 2 `cubic` |
| `STAT` `mode` | 0 `once`, 1 `loop`, 2 `scrub` |
| `TRAN` `test` | 1 `equal`, 2 `unequal`, 3 `below`, 4 `above`, 5 `within`, 6 `any` |

<!-- /grph:enums -->

<!-- grph:flags -->

| Field | Bit | Means |
| --- | ---: | --- |
| `PATH` `flags` | 1 | the path is closed: each outline ends where it began |
| `SEGS` `flags` of an arc | 1 | clockwise; counter-clockwise without it |
| `SEGS` `flags` of an arc | 2 | a whole circle about `p2` back to where it starts, `p1` that point |
| `GRUP` `flags` | 1 | a symbol's root: drawn only where an instance places it |
| `INST` `flags` | 1 | mirrored across its y axis, x negated |
| `INST` `flags` | 2 | mirrored across its x axis, y negated |

<!-- /grph:flags -->

## Drawing

A renderer draws a file's drawing, the members of group 0, or one symbol, its root group. Each member in its order:

1. **Not visible**, its `visible` 0: nothing of it is drawn.
2. **A group**: its frame placed, its clip taken, its members drawn. A symbol's root is passed over unless an instance draws it.
3. **A path**: filled, then stroked, in its group's frame and inside every clip around it.
4. **A label**: its lines at its anchor.
5. **An instance**: its symbol or its file drawn in its frame.

A group inside itself and a symbol placed inside itself, at once or through other files, are drawn once and not entered again. What names an object that is not there draws nothing of it: a path without its style or its start, a label without its style or its anchor, an instance without its symbol or its file; a segment whose point is missing ends the path where it is.

**Colours.** A number names a colour as the page's design uses it; each theme, light and dark, says what each looks like:

| Number | Colour |
| ---: | --- |
| 0, 1 | the ink |
| 2 | muted ink |
| 3 | a hairline |
| 4 | the page |
| 5 | the accent, amber: where to look |
| 6 | good |
| 7 | warning |
| 8 | critical |
| 9 | a tint of the page |

![The ten colour numbers](graphics/colours.png)

[`example/colours`](graphics/example/colours.json): a square of each number. Switch the site between light and dark: each number takes the theme's colour.

A ramp, by its number: 1 a temperature's, cold to warm; 2 humidity's, dry to wet; 3 light's, dark to bright. Its colours are mixed in OKLab, so its middle is as clear as its ends.

![The three ramps along their place](graphics/ramps.png)

[`example/ramps`](graphics/example/ramps.json): each ramp at nine places from 0 to 1, set by tracks of `place`, and on the right at the place the slider gives, by drives.

## What moves

The renderer keeps for each instance its own values, laid over the records it draws: what its drives set, then what its states' timelines set, a later machine's over an earlier one's. A track or a drive may set any of these:

<!-- grph:properties -->

| Code | Property | Of | Unit |
| ---: | --- | --- | --- |
| 1 | `x` | a point | tenths of a mm |
| 2 | `y` | a point | tenths of a mm |
| 3 | `z` | a point | tenths of a mm |
| 16 | `rotation` | a group or an instance | millidegrees |
| 17 | `scaleX` | a group or an instance | thousandths |
| 18 | `scaleY` | a group or an instance | thousandths |
| 19 | `opacity` | a group | thousandths |
| 32 | `trimStart` | a path | thousandths |
| 33 | `trimEnd` | a path | thousandths |
| 34 | `style` | a path | a style's id |
| 48 | `textStyle` | a label | a text style's id |
| 64 | `visible` | a path, a group, a label or an instance | 0 or 1 |
| 80 | `stroke` | a style | a colour's number |
| 81 | `fill` | a style | a colour's number |
| 82 | `width` | a style | tenths of a mm |
| 83 | `place` | a style | thousandths |

<!-- /grph:properties -->

A property a record does not hold has its value until a track or a drive sets it: `visible` 1, `trimStart` 0, `trimEnd` 1000, a ramp's `place` 0. A state with no timeline sets nothing.

![Fifteen properties, each keyed in its cell by one timeline](graphics/properties.png)

[`example/properties`](graphics/example/properties.json): one timeline keys each property a track may set but `z`, which a flat drawing does not draw, each in its cell at 0, 500 and 1000 ms. Drag the time: the eased properties move between their keys, and those whose unit is an id, a colour's number or a flag step at each key's time.

**What the reference renderer adds.** When an input that a scrub or a loop reads changes, the renderer eases what it moves over 450 ms, so values that arrive in steps still move smoothly. A transition tests the value as given, a label shows it and a drive sets it, all at once. With reduced motion asked for, nothing eases or turns, and a once state is played to its end. Both are the renderer's, not the file's: another renderer may draw each value as it is given.

![A gauge's needle on its way to a level that the bar and the label show already](graphics/eased.png)

[`example/eased`](graphics/example/eased.json): one input moves three things. Press a level: the needle, turned by a scrub state, eases to it, while the bar, set by a drive, and the label take it at once.

Moving a point moves every segment that names it. A path's trim draws its stroke from `trimStart` to `trimEnd` of its length; its fill is whole.

![A rounded outline stroked over part of its length](graphics/trims.png)

[`example/trims`](graphics/example/trims.json): one closed path, its stroke drawn from `trimStart` to `trimEnd` of its length, counted from its start the way its segments go. Drag either trim: the stroke follows, and the fill stays whole.

![A door, open](graphics/door.png)

[`opening/door`](../../graphics/opening/door.json): the leaf is a group that turns about its hinge, and the swing is a dashed arc whose trim grows as the door opens. One timeline, scrubbed by `state/open`, moves both. Tracks of their styles' `stroke` turn both to the warning colour once the door opens. Drag Open.

![A light, on in a warm white, its disc and rays at most of their size](graphics/light.png)

[`light/light`](../../graphics/light/light.json): a disc that `state/bri` scrubs from small to large, its rays growing with it, filled by a drive of the colour input. `state/on` leads to once states that grow the disc out of a small ring and shrink it back. The input starts at −1, so the first value given is shown at once and only a change after it is played. Change the colour or the brightness, switch it, or click it: a click sends `toggle`.

![Three lights, each lit in a colour given in another mode](graphics/lights.png)

[`example/lights`](graphics/example/lights.json): [`light/light`](../../graphics/light/light.json) three times, each given its colour input in another mode: a warm white as `ct` 454, a green as `xy`, and a violet as hue and saturation. Choose any colour for any light: a file draws a colour in whichever mode it is given.

## State machines

A machine starts in its initial state, which sends nothing, as nothing entered it. When an input is given a value, each machine of its symbol takes the first of its transitions, in their order, whose input it is, whose `from` is 0 or its state, and whose test holds: the transition's event is sent, then the state it leads to is entered and sends its own. A once state goes to its `next` when its timeline has played, as though at that moment.

![The Hue motion sensor's mark, presence seen](graphics/presence.png)

[`sensor/motion`](../../graphics/sensor/motion.json): presence enters a once state, a pulse, which goes on to a loop that breathes until presence ends. A second machine scrubs a ramp's place by the temperature, and a label shows the temperature. Untick Presence and tick it again, or drag the temperature.

![A metering plug, current flowing along its cable](graphics/meter.png)

[`plug/eu-meter`](../../graphics/plug/eu-meter.json): a loop state moves the dashes along the cable by a track of the dashed path's `trimStart`, one dash period a cycle, at seven times its timeline's pace times the place of `state/power` between 0 and 2300 W, so the current stands still at 0 W. A scrub of `state/on` lights the ring and the button and shows the current, eased when it changes. Drag the power, or click the plug: a click sends `toggle`.

![A round thermometer at 21.5 °C](graphics/thermometer.png)

[`sensor/climate-round`](../../graphics/sensor/climate-round.json): `state/temperature` scrubs the place of a ramp fill, and a label shows each input, by the patterns `{}°` and `{} %`. Drag the temperature or the humidity.

![A traffic light, red and amber lit](graphics/traffic.png)

[`example/traffic`](graphics/example/traffic.json): four once states, each going on to its `next` when its timeline has played, and each sending `phase` and its number, 1 to 4, as it is entered. Tick Out of order: a transition leads to a loop that blinks amber and sends `phase` 0. Untick it, and another transition leads back to red.

![Six tests of a transition on one value](graphics/tests.png)

[`example/tests`](graphics/example/tests.json): six machines on one input, each lit while its test holds. Drag the value: the lamp of `any` flashes each time a value is given.

![A door and an alarm panel, armed](graphics/alarm.png)

[`example/alarm`](graphics/example/alarm.json): one machine whose transitions test two inputs: arming leads to the armed state, and only from there does `state/open` lead to the alarm, which blinks in a loop. Open the door while disarmed and nothing happens; tick Armed, open it, then untick Armed to end the alarm.

## Gestures and events

A symbol is interactive by its state machines alone. A gesture is found on what was painted, inside its clips and not transparent: the topmost path or label under the pointer, and the groups around it in its file. Each `HITS` of the symbol of the instance it was drawn through, on that path or label or on one of those groups, gives its input a trigger, and the machines take it as they take an item's value.

What a state entered or a transition taken sends goes to the page, with the instance it came from. The web app applies `toggle`, `on` and `off` to the lights the instance follows, and only when a gesture sent it, so a file cannot switch a device by itself; a library file stays free of any address.

![A switch of four keys, its third lit](graphics/switch.png)

[`example/switch`](graphics/example/switch.json): each key tagged `button` and its number. `state/buttonevent` from 3000 to 3999 lights the third key, as a press of the device's button would; a click on a key lights it too and sends `button` `3002`, which the page may act on.

![A button that takes each gesture](graphics/gestures.png)

[`example/gestures`](graphics/example/gestures.json): each gesture on the button gives a trigger of its own, and each transition sends an event named after it. Point at the button, press it and let go: the line under it says what it sent.

## Validity

A reader refuses a file whose structure is not as above: no RIFF of form `GRPH` filling the file, a chunk past its end, `HEAD` not first or of another version, a chunk twice or more than 64, a known chunk not `8 + count × size` long or of a record shorter than this version's, though it holds none, `STRS` not walked to exactly its size, a text not UTF-8, a text field whose index is past the texts `STRS` holds, any index but 0 where there is no `STRS`. p4 checks the same of a file it is given, all but its texts, whose UTF-8 and indexes are the reader's, and takes one of 1 MiB at most.

A writer checks besides what a reader does not: every id unique and not 0, every reference to an object of its kind, every run inside its chunk, no group its own parent, no symbol placed inside itself. The renderer draws nothing for what it does not find, so a file that breaks these draws less, never wrongly.

The conformance cases are files that show each rule, each named: [`refused.txt`](graphics/conformance/refused.txt) holds files a reader refuses, at least one for each fault and one for each chunk or text a fault applies to; [`problems.txt`](graphics/conformance/problems.txt) a file a writer's check finds one problem in for each problem; [`accepted.txt`](graphics/conformance/accepted.txt) files a reader takes and a writer writes back to the same octets, a text that begins with a byte order mark among them, which a reader keeps; and [`poses.txt`](graphics/conformance/poses.txt) what a renderer draws of a file at given inputs and a time, the library's and [`features.grph`](graphics/conformance/features.grph)'s, a sheet of every way a line, a fill and a label may be drawn.

## Where graphics live

- **Names.** A file is named `<kind>/<name>`: two parts of lower-case letters, digits and `-`, joined by one `/`, 64 characters at most: `light/light`, `plan/ground`.
- **The library.** The files p4 comes with, under `--graphics-root`; a file uploaded of the same name is served in place of one shipped ([`/graphics`](../api/graphics.md)).
- **Drawing styles.** A style draws some of the library's files its own way, each under the library's name in `styles/<style>/`; a name asked in a style it lacks is the library's ([`/graphics`](../api/graphics.md)).
- **Bindings.** A resource link binds an instance to the devices it follows: its links the instance's address first, `/graphics/plan/ground/17`, then the device's, `/devices/00:0b:57:ff:fe:00:00:08`; each input follows the item of its name, of any of the device's lights and sensors.
- **Plans.** A resource link of the same class that names a file alone, `/graphics/home/upstairs`, makes that file a plan of the web app, the link's name its title. With none, the web app shows `plan/ground`.
- **A device's own.** A DDF bundle may carry one graphic, an `EXTF` chunk of type `GRPH` whose body is the file's octets.
- **The text form.** vgor, the graphic tools (`tools/vgor`), compiles a file from JSON, in millimetres, degrees and fractions, and back, checks one, and renders one to a PNG. A file is uploaded through [`/graphics`](../api/graphics.md), with `curl` or any HTTP client.

![Every device picture of the library](graphics/library.png)

[`example/library`](graphics/example/library.json): the library's light, its meter plug, four of its sensors, its repeater, its door and its window, each an instance by its symbol's name, among them [`sensor/climate-square`](../../graphics/sensor/climate-square.json), [`sensor/light-level`](../../graphics/sensor/light-level.json) and [`router/repeater`](../../graphics/router/repeater.json). A click on the light or on the meter switches it, and the controls play the window, the square thermometer and the light sensor. Each of the light sensor's buttons gives both its items, `state/lightlevel`, which fills the dome, and `state/lux`, which its label shows, as the device reports them together.

![The marks a plan places on its devices](graphics/marks.png)

[`example/marks`](graphics/example/marks.json): the library's marks, `mark/*`, the small glyphs that the web app's plan places on a device. Those with inputs have controls.

## Devices from the library

Each picture below is a file of the library, shipped with p4, which the web app can show for a device of its kind. Its inputs are the items that a resource of that kind has in deCONZ v2, so a resource link binds it with nothing else to set. An item whose value is a text, such as `state/alert` or `config/mode`, cannot be an input, so the library has no siren.

![A venetian blind lowered, its slats half turned](graphics/device-venetian-blind.png)

[`cover/venetian-blind`](../../graphics/cover/venetian-blind.json): drag Lift to lower the blind, and its slats leave the stack on the bottom rail one by one. Drag Tilt to turn the slats: one track moves the four points that every slat's outline shares.

![A roller shutter, a third of the way down](graphics/device-roller-shutter.png)

[`cover/roller-shutter`](../../graphics/cover/roller-shutter.json): drag Lift to let the shutter down. Its curtain is a group that slides inside a clip of the opening, so it comes out of the box rather than over it.

![Curtains half drawn](graphics/device-curtain.png)

[`cover/curtain`](../../graphics/cover/curtain.json): drag Lift to draw the curtains. Each panel is scaled from its outer edge, so its folds gather as it opens.

![A window of two sashes, the right one open](graphics/device-casement.png)

[`opening/casement`](../../graphics/opening/casement.json): a window seen from the room, for a contact on its sash. Tick Open: the handle turns first, then the sash swings in, and both turn to the warning colour.

![The window with its roller shutter, part way down](graphics/device-casement-shutter.png)

[`example/casement-shutter`](graphics/example/casement-shutter.json): the window and the roller shutter, each an instance of its own file, drawn to the same opening. Each instance follows its own resource, so the contact and the shutter have a control each.

![A ceiling fan seen from below, turning at speed 2](graphics/device-fan.png)

[`fan/ceiling`](../../graphics/fan/ceiling.json): drag Speed. A loop state turns the blades at a pace set by `state/speed`, so they stand still at 0. The four pips and the dashed sweep come from a second machine, which scrubs the same input.

![A radiator valve set to 21 °C, its valve half open and the radiator warm](graphics/device-radiator-valve.png)

[`thermostat/radiator-valve`](../../graphics/thermostat/radiator-valve.json): the ring's arc is trimmed to `config/heatsetpoint` from 5 to 30 °C, and a dot on it turns to the room's `state/temperature`. Drag Valve, which is `state/valve`: the plug in the cut-open valve lifts off its seat, the radiator's ramp fill warms from blue to red, and the heat that rises off it, a loop at a pace set by the same input, grows stronger and fuller.

![A wall thermostat heating, set to 21.5 °C](graphics/device-thermostat.png)

[`thermostat/wall`](../../graphics/thermostat/wall.json): drag Setpoint to move the knob round the dial. Untick Heating, which is `state/on`, to put the flame out.

![A door lock, unlocked](graphics/device-lock.png)

[`lock/door`](../../graphics/lock/door.json): tick Locked, which is `config/lock`. The grip turns across, the hidden bolt slides into the frame and the shackle closes. Unlocked is the state to look at, so the ring and the word are in the warning colour.

![A contact on a window, open](graphics/device-contact.png)

[`sensor/contact`](../../graphics/sensor/contact.json): the sensor sits on the frame and its magnet on the sash. Tick Open: the sash moves away and the magnet turns to the warning colour.

![A water leak sensor in a puddle](graphics/device-water-leak.png)

[`sensor/water-leak`](../../graphics/sensor/water-leak.json): tick Water. A once state spreads the puddle and then hands over to a loop, in which drops fall from the pipe and the light blinks in the critical colour.

![A smoke alarm sounding](graphics/device-smoke.png)

[`sensor/smoke`](../../graphics/sensor/smoke.json): tick Fire. The rings of sound start one after another because their tracks are offset in one timeline, and the smoke rises beneath.

![A vibration sensor shaking](graphics/device-vibration.png)

[`sensor/vibration`](../../graphics/sensor/vibration.json): tick Vibration to shake the sensor on its surface, as a fast loop of small turns.

![An air quality sensor, its air moderate](graphics/device-air-quality.png)

[`sensor/air-quality`](../../graphics/sensor/air-quality.json): drag tVOC, which is `state/airqualityppb`. One timeline scrubbed by it holds deCONZ v2's five levels, excellent up to 65 ppb, good up to 220, moderate up to 660, poor up to 2200 and unhealthy above: the face's mouth bends from a grin to a frown, its ring takes each level's colour, the word rolls on and the knob slides along the scale, and from poor on specks drift up. `state/pm2_5` is shown under the sensor once it is above 0. A device that gives PM2.5 alone, its tVOC 0, has a transition put a second scrub in charge, along PM2.5's levels of 10, 20, 25 and 50 µg/m³.

![A dimmer switch, its brighter key held](graphics/device-dimmer.png)

[`switch/dimmer`](../../graphics/switch/dimmer.json): give a button event. A hold, such as 2001, keeps its key pulsing until another event comes, while a short or a long release, such as 2002 or 2003, flashes it once. A click on a key sends `button` and its short release.

![A round button, pressed once](graphics/device-button.png)

[`switch/button`](../../graphics/switch/button.json): give 1002, 1004 or 1001, a single press, a double press or a hold, and the button shows each its own way. 1003 ends the hold. A click on the button sends `button` 1002.

![A power strip of three outlets, two on](graphics/device-power-strip.png)

[`plug/power-strip`](../../graphics/plug/power-strip.json): each outlet is a resource of its own, so the strip places one symbol three times and each instance keeps its own `state/on`. Click an outlet to switch it, or tick it below.

![A mini switch, pressed twice](graphics/device-aqara-mini.png)

[`switch/aqara-mini`](../../graphics/switch/aqara-mini.json): give 1002, 1004 or 1005, a single, a double or a triple press, and the key sinks and a ring spreads from it, a badge counting a double or a triple press; 1001 holds it and 1003 lets it go. The key rises as the pointer comes over it, and a click sends `button` 1002.

![A tilt and turn window, tilted](graphics/device-tilt-turn.png)

[`window/tilt-turn`](../../graphics/window/tilt-turn.json): for a contact that also tells its orientation. Tick Open with the sash Upright and it turns open on its side hinges; choose Tilted, `state/orientation_z` past ±59, and it tips in from its foot. Its machine goes through the handle's way between the two, as a real sash is closed and locked before it turns the other way.

![A multipurpose sensor on a tilted sash](graphics/device-multipurpose.png)

[`sensor/multipurpose`](../../graphics/sensor/multipurpose.json): the same window in section, the sensor on its sash and the magnet on the frame, for the same inputs, and `state/temperature` under it. Tick Vibration to shake it; a vibration while it lies flat, `state/orientation_y` near 0, shows it fallen.

![A presence radar, someone at 3.5 m](graphics/device-presence-radar.png)

[`sensor/presence-radar`](../../graphics/sensor/presence-radar.json): a loop sweeps the field while `config/on`. Tick Presence: a figure arrives at the distance `state/targetdistance` scrubs, and an arc marks it.

![A washing machine washing](graphics/device-washing-machine.png)

[`appliance/washing-machine`](../../graphics/appliance/washing-machine.json): for the plug that meters it and a vibration sensor on its lid. Drag Power above 10 W: the drum fills, then washes; a vibration strength above 40 spins it, and power below 5 W rests it.

![A garage door on its way up](graphics/device-garage-door.png)

[`cover/garage-door`](../../graphics/cover/garage-door.json): a sectional door opened by a relay, its place told by a tilt sensor. Drag Tilt angle, which is `state/tiltangle` from 0, closed, to 90, open: the door slides up under the ceiling. Tick Moving or Relay to show it on its way.

## What version 0 keeps but does not run

- A transition's `crossfade` is kept in the file; a renderer replaces a state's values with the next state's at once.
- A `HITS` whose object is an instance is kept; a gesture is taken on a path, a label or a group.
- A graphic's resource link has no `classid` of its own.

<script type="application/json" id="grph-figures">
{"room": {"file": "example/room", "size": [640, 420], "actions": true,
          "instances": {"10": {"state/open": 0}, "20": {"state/on": 1, "state/bri": 220}, "21": {"state/on": 0, "state/bri": 140}, "22": {"state/temperature": 2150}},
          "controls": [{"instance": "10", "input": "state/open", "label": "Door open"},
                       {"instance": "20", "input": "state/on", "label": "Ceiling light"},
                       {"instance": "20", "input": "state/bri", "label": "Brightness"},
                       {"instance": "21", "input": "state/on", "label": "Desk light"},
                       {"instance": "22", "input": "state/temperature", "label": "Temperature", "divisor": 100, "unit": "°C"}]},
 "segments": {"file": "example/segments", "size": [640, 200],
              "controls": [{"input": "pressed", "label": "Draw again"}]},
 "door": {"file": "opening/door", "size": [360, 300], "inputs": {"state/open": 1},
          "controls": [{"input": "state/open", "label": "Open"}]},
 "light": {"file": "light/light", "size": [360, 300], "actions": true,
           "inputs": {"state/on": 1, "state/bri": 220, "state/colormode": {"ct": 454}},
           "controls": [{"input": "state/on", "label": "On"}, {"input": "state/bri", "label": "Brightness"},
                        {"input": "state/colormode", "label": "Colour"}]},
 "presence": {"file": "sensor/motion", "size": [360, 300], "time": 300, "inputs": {"state/presence": 1, "state/temperature": 2150},
              "controls": [{"input": "state/presence", "label": "Presence"},
                           {"input": "state/temperature", "label": "Temperature", "divisor": 100, "unit": "°C"}]},
 "meter": {"file": "plug/eu-meter", "size": [360, 300], "time": 400, "actions": true, "inputs": {"state/on": 1, "state/power": 1200},
           "controls": [{"input": "state/on", "label": "On"}, {"input": "state/power", "label": "Power", "unit": "W"}]},
 "thermometer": {"file": "sensor/climate-round", "size": [360, 300], "inputs": {"state/temperature": 2150, "state/humidity": 4800},
                 "controls": [{"input": "state/temperature", "label": "Temperature", "divisor": 100, "unit": "°C"},
                              {"input": "state/humidity", "label": "Humidity", "divisor": 100, "unit": "%"}]},
 "switch": {"file": "example/switch", "size": [360, 300], "time": 100, "inputs": {"state/buttonevent": 3002},
            "controls": [{"input": "state/buttonevent", "label": "Button event", "values": [1002, 2002, 3002, 4002]}]},
 "strokes": {"file": "example/strokes", "size": [640, 360], "inputs": {"width": 16}, "controls": [{"input": "width", "label": "Width", "divisor": 10, "unit": "mm"}]},
 "fills": {"file": "example/fills", "size": [640, 200], "inputs": {"place": 500}, "controls": [{"input": "place", "label": "Ramp place, in thousandths"}]},
 "labels": {"file": "example/labels", "size": [640, 240], "inputs": {"size": 24}, "controls": [{"input": "size", "label": "Size of the labels", "divisor": 10, "unit": "mm"}]},
 "patterns": {"file": "example/patterns", "size": [640, 200], "inputs": {"value": 2150}, "controls": [{"input": "value", "label": "Value given"}]},
 "arm": {"file": "example/arm", "size": [360, 420], "inputs": {"shoulder": -40000, "elbow": 70000}, "controls": [{"input": "shoulder", "label": "Shoulder", "divisor": 1000, "unit": "°"}, {"input": "elbow", "label": "Elbow", "divisor": 1000, "unit": "°"}]},
 "clip": {"file": "example/clip", "size": [640, 330], "inputs": {"x": 260}, "controls": [{"input": "x", "label": "Lamp's x", "divisor": 10, "unit": "mm"}]},
 "instances": {"file": "example/instances", "size": [640, 240], "actions": true, "instances": {"1": {"state/on": 1}, "2": {"state/on": 0}, "3": {"state/on": 1}, "4": {"state/on": 1}}, "controls": [{"instance": "1", "input": "state/on", "label": "As drawn"}, {"instance": "2", "input": "state/on", "label": "Scaled"}, {"instance": "3", "input": "state/on", "label": "Mirrored"}, {"instance": "4", "input": "state/on", "label": "Turned"}]},
 "storeys": {"file": "example/storeys", "size": [640, 1090], "actions": true, "instances": {"1/41": {"state/on": 1, "state/bri": 200}, "1/42": {"state/on": 1, "state/bri": 254}, "1/44": {"state/on": 0, "state/bri": 160}, "1/51": {"state/temperature": 2150}, "2/23": {"state/open": 1}, "2/44": {"state/on": 1, "state/bri": 160}, "2/50": {"state/presence": 1}, "2/51": {"state/temperature": 1950}}, "controls": [{"instance": "1/44", "input": "state/on", "label": "Ground floor hall 1/44"}, {"instance": "2/44", "input": "state/on", "label": "First floor hall 2/44"}, {"instance": "1/41", "input": "state/on", "label": "Ground floor living room 1/41"}, {"instance": "2/23", "input": "state/open", "label": "First floor front door 2/23"}]},
 "drives": {"file": "example/drives", "size": [640, 160], "inputs": {"level": 650, "colour": 5, "muted": 0}, "controls": [{"input": "level", "label": "Level", "divisor": 10, "unit": "%"}, {"input": "colour", "label": "Colour number"}, {"input": "muted", "label": "Muted"}]},
 "easing": {"file": "example/easing", "size": [640, 280], "time": 700, "controls": [{"input": "again", "label": "Play again"}, {"input": "time", "label": "Time", "unit": "ms"}]},
 "lights": {"file": "example/lights", "size": [640, 300], "actions": true, "instances": {"1": {"state/on": 1, "state/bri": 254, "state/colormode": {"ct": 454}}, "2": {"state/on": 1, "state/bri": 180, "state/colormode": {"xy": [0.17, 0.7]}}, "3": {"state/on": 1, "state/bri": 110, "state/colormode": {"hs": [49000, 200]}}}, "controls": [{"instance": "1", "input": "state/on", "label": "First on"}, {"instance": "1", "input": "state/colormode", "label": "First colour"}, {"instance": "2", "input": "state/on", "label": "Second on"}, {"instance": "2", "input": "state/colormode", "label": "Second colour"}, {"instance": "3", "input": "state/on", "label": "Third on"}, {"instance": "3", "input": "state/colormode", "label": "Third colour"}]},
 "traffic": {"file": "example/traffic", "size": [480, 180], "time": 2400, "controls": [{"input": "out", "label": "Out of order"}]},
 "tests": {"file": "example/tests", "size": [640, 200], "inputs": {"value": 50}, "controls": [{"input": "value", "label": "Value"}]},
 "gestures": {"file": "example/gestures", "size": [360, 160], "controls": [{"input": "click", "label": "Click, as a gesture would"}]},
 "library": {"file": "example/library", "size": [640, 900], "time": 300, "actions": true, "instances": {"1": {"state/on": 1, "state/bri": 220, "state/colormode": {"ct": 454}}, "4": {"state/on": 1, "state/power": 120}, "5": {"state/presence": 1, "state/temperature": 2150}, "6": {"state/temperature": 2150, "state/humidity": 4800}, "7": {"state/temperature": 1850, "state/humidity": 5500, "state/pressure": 1008}, "8": {"state/lightlevel": 22042, "state/lux": 160}, "10": {"state/open": 1}, "11": {"state/open": 1}}, "controls": [{"instance": "11", "input": "state/open", "label": "Window open"}, {"instance": "7", "input": "state/temperature", "label": "Square thermometer", "divisor": 100, "unit": "°C"}, {"instance": "8", "input": "state/lightlevel", "label": "Light", "values": [{"label": "Dusk, 5 lx", "inputs": {"state/lightlevel": 6991, "state/lux": 5}}, {"label": "Room, 160 lx", "inputs": {"state/lightlevel": 22042, "state/lux": 160}}, {"label": "Overcast, 2000 lx", "inputs": {"state/lightlevel": 33011, "state/lux": 2000}}, {"label": "Daylight, 8000 lx", "inputs": {"state/lightlevel": 39032, "state/lux": 8000}}]}]},
 "marks": {"file": "example/marks", "size": [640, 300], "actions": true, "instances": {"1": {"state/on": 1, "state/bri": 220, "state/colormode": {"ct": 454}}, "2": {"state/on": 1}, "3": {"state/presence": 1}, "4": {"state/temperature": 2300}}, "controls": [{"instance": "1", "input": "state/on", "label": "Light on"}, {"instance": "2", "input": "state/on", "label": "Plug on"}, {"instance": "3", "input": "state/presence", "label": "Presence"}, {"instance": "4", "input": "state/temperature", "label": "Temperature", "divisor": 100, "unit": "°C"}]},
 "colours": {"file": "example/colours", "size": [640, 140]},
 "ramps": {"file": "example/ramps", "size": [640, 200], "inputs": {"place": 650}, "controls": [{"input": "place", "label": "Place, in thousandths"}]},
 "device-venetian-blind": {"file": "cover/venetian-blind", "size": [360, 400], "inputs": {"state/lift": 80, "state/tilt": 45}, "controls": [{"input": "state/lift", "label": "Lift", "unit": "%"}, {"input": "state/tilt", "label": "Tilt", "unit": "%"}]},
 "device-roller-shutter": {"file": "cover/roller-shutter", "size": [360, 400], "inputs": {"state/lift": 35}, "controls": [{"input": "state/lift", "label": "Lift", "unit": "%"}]},
 "device-curtain": {"file": "cover/curtain", "size": [360, 400], "inputs": {"state/lift": 50}, "controls": [{"input": "state/lift", "label": "Lift", "unit": "%"}]},
 "device-casement": {"file": "opening/casement", "size": [360, 400], "inputs": {"state/open": 1}, "controls": [{"input": "state/open", "label": "Open"}]},
 "device-casement-shutter": {"file": "example/casement-shutter", "size": [360, 400], "instances": {"1": {"state/open": 0}, "2": {"state/lift": 40}}, "controls": [{"instance": "1", "input": "state/open", "label": "Window open"}, {"instance": "2", "input": "state/lift", "label": "Shutter lift", "unit": "%"}]},
 "device-fan": {"file": "fan/ceiling", "size": [360, 400], "time": 300, "inputs": {"state/speed": 2}, "controls": [{"input": "state/speed", "label": "Speed"}]},
 "device-radiator-valve": {"file": "thermostat/radiator-valve", "size": [400, 380], "time": 2000, "inputs": {"config/heatsetpoint": 2100, "state/temperature": 1950, "state/valve": 60}, "controls": [{"input": "config/heatsetpoint", "label": "Setpoint", "divisor": 100, "unit": "°C"}, {"input": "state/temperature", "label": "Room", "divisor": 100, "unit": "°C"}, {"input": "state/valve", "label": "Valve", "unit": "%"}]},
 "device-thermostat": {"file": "thermostat/wall", "size": [360, 300], "inputs": {"config/heatsetpoint": 2150, "state/temperature": 1980, "state/humidity": 4600, "state/on": 1}, "controls": [{"input": "config/heatsetpoint", "label": "Setpoint", "divisor": 100, "unit": "°C"}, {"input": "state/temperature", "label": "Temperature", "divisor": 100, "unit": "°C"}, {"input": "state/on", "label": "Heating"}]},
 "device-lock": {"file": "lock/door", "size": [360, 400], "inputs": {"config/lock": 0}, "controls": [{"input": "config/lock", "label": "Locked"}]},
 "device-contact": {"file": "sensor/contact", "size": [360, 300], "inputs": {"state/open": 1}, "controls": [{"input": "state/open", "label": "Open"}]},
 "device-water-leak": {"file": "sensor/water-leak", "size": [360, 300], "time": 1500, "inputs": {"state/water": 1}, "controls": [{"input": "state/water", "label": "Water"}]},
 "device-smoke": {"file": "sensor/smoke", "size": [360, 260], "time": 300, "inputs": {"state/fire": 1}, "controls": [{"input": "state/fire", "label": "Fire"}]},
 "device-vibration": {"file": "sensor/vibration", "size": [360, 240], "time": 45, "inputs": {"state/vibration": 1}, "controls": [{"input": "state/vibration", "label": "Vibration"}]},
 "device-air-quality": {"file": "sensor/air-quality", "size": [360, 320], "time": 1500, "inputs": {"state/airqualityppb": 480, "state/pm2_5": 12}, "controls": [{"input": "state/airqualityppb", "label": "tVOC", "unit": "ppb"}, {"input": "state/pm2_5", "label": "PM2.5", "unit": "µg/m³"}]},
 "device-dimmer": {"file": "switch/dimmer", "size": [360, 300], "time": 100, "inputs": {"state/buttonevent": 2001}, "controls": [{"input": "state/buttonevent", "label": "Button event", "values": [1002, 2001, 2003, 3002, 4002]}]},
 "device-button": {"file": "switch/button", "size": [360, 300], "time": 150, "inputs": {"state/buttonevent": 1002}, "controls": [{"input": "state/buttonevent", "label": "Button event", "values": [1002, 1004, 1001, 1003]}]},
 "device-power-strip": {"file": "plug/power-strip", "size": [640, 240], "actions": true, "instances": {"1": {"state/on": 1}, "2": {"state/on": 0}, "3": {"state/on": 1}}, "controls": [{"instance": "1", "input": "state/on", "label": "Outlet 1"}, {"instance": "2", "input": "state/on", "label": "Outlet 2"}, {"instance": "3", "input": "state/on", "label": "Outlet 3"}]},
 "device-aqara-mini": {"file": "switch/aqara-mini", "size": [360, 300], "time": 500, "inputs": {"state/buttonevent": 1004}, "controls": [{"input": "state/buttonevent", "label": "Button event", "values": [1002, 1004, 1005, 1001, 1003]}]},
 "device-tilt-turn": {"file": "window/tilt-turn", "size": [360, 360], "time": 3000, "inputs": {"state/orientation_z": 150, "state/open": 1}, "controls": [{"input": "state/open", "label": "Open"}, {"input": "state/orientation_z", "label": "Sash", "values": [{"label": "Upright", "inputs": {"state/orientation_z": 0}}, {"label": "Tilted", "inputs": {"state/orientation_z": 150}}]}]},
 "device-multipurpose": {"file": "sensor/multipurpose", "size": [360, 360], "time": 3000, "inputs": {"state/orientation_z": 150, "state/open": 1, "state/temperature": 2100}, "controls": [{"input": "state/open", "label": "Open"}, {"input": "state/orientation_z", "label": "Sash", "values": [{"label": "Upright", "inputs": {"state/orientation_z": 0}}, {"label": "Tilted", "inputs": {"state/orientation_z": 150}}]}, {"input": "state/vibration", "label": "Vibration"}]},
 "device-presence-radar": {"file": "sensor/presence-radar", "size": [360, 300], "time": 1500, "inputs": {"state/presence": 1, "state/targetdistance": 350, "config/on": 1}, "controls": [{"input": "state/presence", "label": "Presence"}, {"input": "state/targetdistance", "label": "Distance", "divisor": 100, "unit": "m"}, {"input": "config/on", "label": "On"}]},
 "device-washing-machine": {"file": "appliance/washing-machine", "size": [360, 360], "time": 3000, "inputs": {"state/power": 2000, "state/vibration": 1, "state/vibrationstrength": 30}, "controls": [{"input": "state/power", "label": "Power", "unit": "W"}, {"input": "state/vibration", "label": "Vibration"}, {"input": "state/vibrationstrength", "label": "Vibration strength"}]},
 "device-garage-door": {"file": "cover/garage-door", "size": [360, 300], "time": 300, "inputs": {"state/tiltangle": 30, "state/vibration": 1}, "controls": [{"input": "state/tiltangle", "label": "Tilt angle", "unit": "°"}, {"input": "state/vibration", "label": "Moving"}, {"input": "state/on", "label": "Relay"}]},
 "order": {"file": "example/order", "size": [640, 240], "inputs": {"x": 450}, "controls": [{"input": "x", "label": "Disc's x", "divisor": 10, "unit": "mm"}]},
 "cubic": {"file": "example/cubic", "size": [640, 300], "inputs": {"y1": 80, "y2": 640}, "controls": [{"input": "y1", "label": "p1's y", "divisor": 10, "unit": "mm"}, {"input": "y2", "label": "p2's y", "divisor": 10, "unit": "mm"}]},
 "frost": {"file": "example/frost", "size": [640, 320], "inputs": {"state/temperature": -650}, "controls": [{"input": "state/temperature", "label": "Temperature", "divisor": 100, "unit": "°C"}]},
 "frames": {"file": "example/frames", "size": [640, 380], "inputs": {"rotation": 20000, "sx": 1000, "sy": 1000}, "controls": [{"input": "rotation", "label": "Rotation", "divisor": 1000, "unit": "°"}, {"input": "sx", "label": "scaleX", "divisor": 1000}, {"input": "sy", "label": "scaleY", "divisor": 1000}]},
 "opacity": {"file": "example/opacity", "size": [640, 260], "inputs": {"parent": 600, "child": 500}, "controls": [{"input": "parent", "label": "Parent's opacity, in thousandths"}, {"input": "child", "label": "Child's opacity, in thousandths"}]},
 "round-room": {"file": "example/round-room", "size": [640, 560], "actions": true, "instances": {"30": {"state/open": 0}, "31": {"state/open": 0}, "32": {"state/open": 1}, "33": {"state/open": 0}, "40": {"state/on": 1, "state/bri": 220}, "41": {"state/on": 0, "state/bri": 160}, "50": {"state/presence": 1}, "51": {"state/temperature": 2050}}, "controls": [{"instance": "30", "input": "state/open", "label": "Door open"}, {"instance": "31", "input": "state/open", "label": "North-east window"}, {"instance": "32", "input": "state/open", "label": "East window"}, {"instance": "33", "input": "state/open", "label": "South-east window"}, {"instance": "40", "input": "state/on", "label": "Pendant"}, {"instance": "41", "input": "state/on", "label": "Floor lamp"}, {"instance": "50", "input": "state/presence", "label": "Presence"}, {"instance": "51", "input": "state/temperature", "label": "Temperature", "divisor": 100, "unit": "°C"}]},
 "flat": {"file": "example/flat", "size": [640, 560], "actions": true, "instances": {"23": {"state/open": 1}, "40": {"state/on": 0, "state/bri": 200}, "41": {"state/on": 1, "state/bri": 200}, "42": {"state/on": 1, "state/bri": 254}, "43": {"state/on": 0, "state/bri": 254}, "44": {"state/on": 1, "state/bri": 160}, "45": {"state/on": 0, "state/bri": 254}, "50": {"state/presence": 1}, "51": {"state/temperature": 2150}}, "controls": [{"instance": "23", "input": "state/open", "label": "Front door open"}, {"instance": "50", "input": "state/presence", "label": "Presence in the hall"}, {"instance": "44", "input": "state/on", "label": "Hall"}, {"instance": "41", "input": "state/on", "label": "Living room"}, {"instance": "42", "input": "state/on", "label": "Dining table"}, {"instance": "40", "input": "state/on", "label": "Bedroom"}, {"instance": "43", "input": "state/on", "label": "Bath"}, {"instance": "45", "input": "state/on", "label": "Stairs"}]},
 "trims": {"file": "example/trims", "size": [640, 260], "inputs": {"start": 150, "end": 700}, "controls": [{"input": "start", "label": "trimStart, in thousandths"}, {"input": "end", "label": "trimEnd, in thousandths"}]},
 "properties": {"file": "example/properties", "size": [640, 440], "inputs": {"time": 250}, "controls": [{"input": "time", "label": "Time", "unit": "ms"}]},
 "eased": {"file": "example/eased", "size": [640, 220], "inputs": {"level": 250}, "controls": [{"input": "level", "label": "Level", "values": [{"label": "0 %", "inputs": {"level": 0}}, {"label": "25 %", "inputs": {"level": 250}}, {"label": "100 %", "inputs": {"level": 1000}}]}]},
 "alarm": {"file": "example/alarm", "size": [640, 240], "inputs": {"armed": 1, "state/open": 0}, "controls": [{"input": "armed", "label": "Armed"}, {"input": "state/open", "label": "Door open"}]}}
</script>
<link rel="preload" as="fetch" crossorigin href="graphics/example/room.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/segments.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/switch.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/opening/door.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/opening/window.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/light.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/climate.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/light/light.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/motion.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/plug/eu-meter.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/climate-round.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/strokes.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/fills.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/labels.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/patterns.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/arm.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/clip.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/instances.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/storeys.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/flat.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/furniture.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/drives.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/easing.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/lights.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/traffic.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/tests.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/gestures.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/library.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/marks.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/colours.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/ramps.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/climate-square.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/light-level.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/router/repeater.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/gateway.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/light-level.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/motion.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/plug.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/repeater.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/mark/device.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/cover/venetian-blind.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/cover/roller-shutter.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/cover/curtain.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/opening/casement.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/casement-shutter.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/fan/ceiling.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/thermostat/radiator-valve.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/thermostat/wall.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/lock/door.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/contact.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/water-leak.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/smoke.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/vibration.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/air-quality.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/switch/dimmer.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/switch/button.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/plug/power-strip.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/switch/aqara-mini.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/window/tilt-turn.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/multipurpose.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/presence-radar.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/appliance/washing-machine.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/cover/garage-door.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/order.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/cubic.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/frost.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/frames.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/opacity.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/round-room.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/trims.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/properties.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/eased.grph">
<link rel="preload" as="fetch" crossorigin href="graphics/example/alarm.grph">
<link rel="stylesheet" href="figures.css">
<script type="module" src="../../webapp/js/grph-figures.js"></script>
