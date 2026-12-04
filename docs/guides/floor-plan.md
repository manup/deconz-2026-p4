# Make your own floor plan

This guide makes a floor plan of the user's home for the web app's Plan page. On the plan, each device sits where it is in the home and shows its state: a lamp lights up when it is on, a door opens when its contact sensor does.

A coding agent follows the steps in order. The user hands over a floor plan of the home, answers what it leaves open, says whether the picture is right, and sees the result in the web app.

![Two rows of numbered steps. The top row, on the agent's machine: read the user's plan, write the plan, compile and check, render and look. An arrow leads from render and look back to write the plan, for when the picture is not right yet; render and look is highlighted, because there the user says yes or no. Once the picture is right, an arrow leads down to the bottom row, on the gateway: get an API key, upload the file, make it a plan, link each device, see it in the web app.](../images/floor-plan-steps.png)

The plan stays on the agent's machine until the user says the picture is right. Only then does anything go to the gateway.

The steps carry one example all the way through: a flat of five rooms, from the drawing in its rental listing to the plan on the gateway. Its text form is [floor-plan/flat.json](floor-plan/flat.json).

## Before you start

- **The p4 source tree, with vgor built.** vgor is p4's graphic tool. `cmake -B build` and then `cmake --build build` build it as `build/tools/vgor/vgor`. Run the vgor commands below from the top of the tree: vgor takes the doors, windows and device marks from the library in `graphics/` there.
- **A gateway running p4**, and `curl`. The commands write `<gateway>` for its address and port, such as `localhost:8080` on the gateway's own machine.

## 1. Read the user's floor plan

Most owners and renters have a plan of their home: from the estate agent, the rental listing or the architect, or a photo of a sketch. Ask the user for it, one image for each floor. The example's user gave this one:

![A floor plan in black lines, as an estate agent draws it, of a flat of five rooms in two rows. On top are the bedroom, 4.40 × 3.60 m, and the living room, 5.30 × 4.40 m max, whose top-right corner is rounded. Below are the bathroom, 3.10 × 2.40 m, the hall, with no size, and the kitchen, 3.60 × 3.10 m. The doors are drawn open with their swings, the front door at the bottom of the hall marked Entrance. The hall and the kitchen meet through a gap with no door. The windows are thin frames in the outer walls. The kitchen counter with its sink and hob, the bath, the toilet, the basin and the furniture are drawn in outline. Under the plan: Ground floor flat, approx. internal area 65.7 m².](floor-plan/listing-plan.png)

Read from the image what it shows:

- **The rooms:** each one's name and where it lies next to the others.
- **Their sizes:** the inside sizes printed in each room. A size often gives the longer side first without saying which, so match it to the room's sides by the drawing's proportions. A size marked max is the room's largest extent, such as across a rounded corner.
- **What is not printed:** measure it off the image against a printed size, and round it to 50 mm. That gives a door's place and width, a window's width, the radius of a curve. Take an inside door as 880 wide, the library door's width, only when its width can't be told. A room with no size, often the hall, follows from the rooms around it. If you can't view the image precisely, scan its pixels, with the printed sizes as the yardstick.
- **The doors:** the arc of each shows which room it opens into, but not the hinge, since it spans the whole gap. The hinge is where the straight line of the open leaf stands.
- **The windows**, and **each opening without a door**.
- **Fittings and furniture:** a kitchen counter with its sink and hob, a bath, a toilet, a basin, stairs, and any furniture drawn.

If the image has no measurement at all, neither a size nor a scale bar, ask the user to measure one long wall, and scale everything from it. If they can't, take an inside door as 880 mm wide and scale from that, and say in the summary that every size is an estimate.

Then ask the user only about what the image leaves open:

- **The walls:** how thick they are. Plans rarely print it.
- **A size** that is neither printed nor follows from the others.
- **A door without its swing**, or a gap that may be a doorway or a door left out.
- **The windows:** which end of each its hinge is at. Plans rarely show it.
- **Each device:** what it is, which room it is in, where in the room, and its name in the app. A sensor on a door or window goes beside it, outside the way it swings.

The example's image left open the walls, the gap between the hall and the kitchen, the windows' hinges and the devices.

Without any image, ask for all of it: each room's name, inside length and width, and where it lies next to the others; each door's and window's wall, its distance from a corner, its width, the room it opens into and the end its hinge is at.

Write back what you read and heard as a short summary in millimetres, and ask the user to confirm it. A door's or a window's place is its distance from the room's left or top corner; on a wall that starts after a cut corner, from that wall's own end. For the example flat:

> **Rooms**, inside sizes, walls 100 thick:
> - Bedroom 3600 × 4400, top left. Living room 5300 × 4400, right of it, its top-right corner rounded with a radius of 1800.
> - Bathroom 2400 × 3100, below the bedroom. Hall 2800 × 3100, right of the bathroom. Kitchen 3600 × 3100, right of the hall.
>
> **Doors**, each opening into the room named:
> - Front door 1000 wide, in the hall's bottom wall at 1000, hinged left.
> - Living room door 880, in its bottom wall at 600, hinged left. Bedroom door 880, in its bottom wall at 2600, hinged right. Bathroom door 880, in its right wall at 200, hinged at the bottom.
> - Between the hall and the kitchen, an opening 900 wide without a door, in the kitchen's left wall at 200.
>
> **Windows**, each opening into its room:
> - Bedroom 1200, in its top wall at 1200, hinged left. Living room 1400, in its top wall at 700, hinged left, and 1200 in its right wall at 2000, hinged at the top.
> - Kitchen 1200, in its bottom wall at 1000, hinged right. Bathroom 800, in its left wall at 1100, hinged at the bottom.
>
> **Fittings and furniture** as drawn.
>
> **Devices:**
> - Lights "Living room" in the middle of the living room, "Dining table" over the round table, "Kitchen" over the kitchen table, and "Bedroom", "Bathroom" and "Hall" on their ceilings.
> - Motion sensor "Hall motion" in the hall's bottom-left corner. Temperature sensor "Living room temperature" on the living room's left wall. Contact sensor "Front door" beside the front door, at the side that opens.

**Done when** the user agrees with the summary.

## 2. Write the plan

The plan is a JSON file, vgor's text form. All lengths are in millimetres. Point 0, 0 is the inside top-left corner of the home; x runs to the right and y runs down.

A plan has six parts:

- **Rooms.** Each room is a closed path around its floor, in style `space`, with a tag `[path, "room", name]`. The web app lists the rooms by these tags. A curved side is an arc, `["arc", end, centre]`, which runs clockwise; add `"ccw"` for the other way. A balcony is a room too; its railing is a thin path in style `detail`, not a wall. A room inside another, such as a store in the living room's corner, has its own floor path and tag; the bigger room's floor may go round it or under it.
- **Walls.** One path in style `wall`, with a rectangle for each piece of wall, as thick as the real wall. Leave a gap for each door, window and opening. An opening without a door is only the gap. Wind every rectangle the same way round, so they add up where they meet; one wound the other way would cut a hole.
- **Doors and windows.** An instance of `opening/door`, `opening/window` or `opening/sliding-door` from the library, set in its gap as the figure below shows. The door is 880 wide; for a width `w`, set `"scale"` to `w / 880`. The window is 1000 wide; for a width `w`, set `"scale"` to `[w / 1000, 1]`. The sliding door is 2000 wide, a fixed panel and one that slides behind it, and takes `"scale"` as the window does; its `at` is the end the sliding panel starts from, and `"mirror": "x"` slides it the other way.
- **Furniture and fittings.** Symbols of the plan's own, copied from the format page's [example/furniture](../formats/graphics/example/furniture.json) or from this guide's [flat.json](floor-plan/flat.json), which carries the same set: each symbol you need, its root group, the paths in that group with their points, and the styles `piece` and `detail`. The gateway's library has no `example/furniture`, so a plan that named it would show no furniture in the web app. Place each piece with an instance that names its `symbol` and no `file`. A counter or a table is a path in style `piece`. A piece the set lacks is a symbol of your own, or an existing one scaled: a fridge is a wardrobe scaled to its size.
- **Room names.** A text in each room. The web app's list of rooms reads the tags; the texts are only drawn.
- **Devices.** One instance of a mark for each device, from the table below, at the device's place, with `"scale": 12`, clear of walls, doors, windows and furniture, with room under it for its name.

A curved wall is one more piece of wall: along its outside with one arc, then back along its inside with another about the same centre. The example's rounded corner:

```json
["move", [7200, -100]], ["arc", [9100, 1800], [7200, 1800]], ["line", [9000, 1800]],
["arc", [7200, 0], [7200, 1800], "ccw"]
```

![A room drawn from above, its four walls each broken by a gap with a door in it. Every door is drawn from inside the room: a dot marks its at, the end of the gap you reach first going clockwise round the room. From there an arrow runs along the gap, and the door swings into the room from the far end. Each wall is labelled with its rotation: top 0, right 90, bottom 180, left 270. In the room's top-left corner, the frame: 0, 0 at the corner, x to the right, y down.](../images/floor-plan-openings.png)

Stand in the room the door or window opens into, and the picture gives its `at` and its `rotation`. A door's hinge is at the far end of the gap, a window's at its `at`. For a hinge at the other end, put `at` at the other end of the gap and set `"mirror": "x"`. Shut, a door lies along the wall on the room's side, with the gap open behind it; a window fills the gap's first 100 mm on the room's side.

In a wall thicker than 100, fill the rest of each window's gap with a sill: one more rectangle in the walls path, from 100 into the wall to its outer face. Were the bedroom's top wall 300 thick, its window's sill would be `["move", [1200, -300]], ["line", [2400, -300]], ["line", [2400, -100]], ["line", [1200, -100]]`. Scaling the window's depth instead would stretch its swing.

A wall at an angle takes openings the same way. Their rotation is the wall's angle, clockwise: 45 on a corner cut off between a top and a right wall. Their `at` is the end of the gap reached first going clockwise, as on any wall, so it is rarely a round number. The outside of a wall t thick at 45° lies t·√2 further out than its inside, measured along x or y.

Each piece of furniture is drawn with its back at the bottom: rotation 0 sets it against a bottom wall, 90 against a left wall, 180 against a top wall and -90 against a right wall. Rotation 180 also swaps its left and right; where they differ, such as a bath's drain end, add `"mirror": "x"` to keep them as the image shows.

A symbol is drawn about its own 0, 0, which the instance's `at` places. Read its points to see where its back lies: the bed's is 1050 below 0, 0, so the bed against the bedroom's left wall has its `at` 1050 from that wall.

An instance of the library names its file and, in `"symbol"`, the symbol in it. Each mark's symbol is the part of its name after the slash, and the inputs are the items of the device that it shows:

| Device | Mark | Symbol | Inputs |
| --- | --- | --- | --- |
| a light | `mark/light` | `light` | `state/on`, `state/bri`, `state/colormode` |
| a smart plug | `mark/plug` | `plug` | `state/on` |
| a range extender | `mark/repeater` | `repeater` | none |
| a motion sensor | `mark/motion` | `motion` | `state/presence` |
| a temperature, humidity or pressure sensor, or a thermostat | `mark/climate` | `climate` | `state/temperature`, in hundredths of a degree |
| a light sensor | `mark/light-level` | `light-level` | none |
| any other device: a contact sensor, a switch | `mark/device` | `device` | none |

The door, the window and the sliding door, `opening/door`, `opening/window` and `opening/sliding-door`, have the symbols `door`, `window` and `sliding-door`, and the one input `state/open`. A contact sensor shows its state through the door or window it is linked to, in step 8.

Use these marks for the rooms seen from above. The web app draws marks at a fixed size, labels them and lets the user drag them.

A room, or a corner of one, may be drawn in the view that shows its devices best: a garage from the front with `cover/garage-door`, a utility corner with `appliance/washing-machine` beside `plug/eu-meter`. Draw such a view as a card in the room's place: a rounded rectangle a little inside the room's floor, style `"width": 0, "stroke": 3, "fill": 9`, and at its top left a caption such as `GARAGE · FRONT VIEW` in the plan's room style at 120, after the marker of a view, a small circle with a filled pointer on top. Inside the card, the library's picture at the scale that makes it as wide as the real thing, its own ground line at the bottom, and around it what the view would show, such as the garage's front wall and roof. Link the device to the picture as to a mark, in step 8: the picture moves with it, and a press on it shows the device's panel. [graphics/plan/home.json](../../graphics/plan/home.json) shows both.

Give every door, window and mark its own `id`, and never change it. Step 8 links each device to its instance by this id. The ids are the plan's own and have nothing to do with the gateway's numbers for lights and sensors. Furniture needs no id.

Some of the example's instances:

```json
"front-door": {"id": 10, "group": "openings", "file": "opening/door", "symbol": "door", "at": [4500, 7600], "rotation": 180, "scale": 1.136},
"bedroom-door": {"id": 12, "group": "openings", "file": "opening/door", "symbol": "door", "at": [2600, 4400], "rotation": 180, "mirror": "x"},
"bath-door": {"id": 13, "group": "openings", "file": "opening/door", "symbol": "door", "at": [2400, 4700], "rotation": 90},
"living-window-2": {"id": 16, "group": "openings", "file": "opening/window", "symbol": "window", "at": [9000, 2000], "rotation": 90, "scale": [1.2, 1]},
"living-light": {"id": 20, "group": "devices", "file": "mark/light", "symbol": "light", "at": [6350, 2300], "scale": 12},
"door-contact": {"id": 28, "group": "devices", "file": "mark/device", "symbol": "device", "at": [4700, 7400], "scale": 12},
"sofa": {"group": "furniture", "symbol": "sofa", "at": [6350, 3975]},
"bed": {"group": "furniture", "symbol": "bed", "at": [1050, 2000], "rotation": 90},
```

The front door opens into the hall from its bottom wall, so it has rotation 180, and its `at` is the right end of its gap. It is 1000 wide, so its scale is 1000 / 880. The bedroom door is hinged at the right end of its gap, not the left, so its `at` is the left end and it is mirrored. The bathroom door and the living room's second window are each in their room's right wall, with rotation 90 and their `at` at the top end of the gap. The bed's back, its pillows, is against the bedroom's left wall.

**Done when** the file holds every room, wall, opening, piece of furniture and device from the summary.

## 3. Compile and check

The commands below run on the example beside this guide; put your own file's path in its place. They write into `plan/`, a folder of your own made first, so nothing lands among the tree's files. Keep your text form there too.

```sh
mkdir -p plan
build/tools/vgor/vgor compile docs/guides/floor-plan/flat.json plan/flat.grph
build/tools/vgor/vgor check plan/flat.grph
```

`compile` prints nothing when it succeeds. `check` answers:

```
plan/flat.grph: good
```

`check` also finds every door, window and mark in the library, so a misspelt `"file"` or `"symbol"` is caught here:

```
plan/flat.grph: instance 20: mark/lamp is in no root [library-file]
```

`check` warns, too, of a device mark placed where it meets something: posed lit, with its rays at full brightness or its waves, it reaches over a wall, past its room's floor, or over a piece of furniture, a door or another mark. A light lying wholly over its table is fine. The warning changes nothing of `good`, but move the mark:

```
plan/flat.grph: warning: mark 43 at its reach meets a wall [mark-wall]
plan/flat.grph: warning: mark 52 at its reach meets instance 12 [mark-overlap]
```

Keep a calm margin round each mark where the room has the space, and room under it for its name and state, which the web app writes there and `check` does not see: about three times the mark's reach below it, and as wide as the name. Keep it out of a door's swing too, as `check` takes each door shut.

A mistake in the text stops `compile` with the line and column of the mistake. A misspelt `rotation`, for example:

```
docs/guides/floor-plan/flat.json:220:113: a key of no meaning here
```

Fix the text and compile again.

**Done when** `check` says `good`.

## 4. Render and look

```sh
build/tools/vgor/vgor render plan/flat.grph plan/flat.png --size 920x780
```

Give `--size` the plan's own proportions, so it fills the picture: this flat is 9.2 by 7.8 m with its outer walls, so 920 × 780.

![The plan made from the user's image: the same five rooms with their names, walls, furniture and fittings, the doors and windows shut. A small mark sits at each device: a light in every room and one over the dining table, a motion sensor in the hall, a thermometer on the living room's left wall, and a contact sensor beside the front door.](floor-plan/flat.png)

`render` prints nothing when it drew everything the plan names. A line like this one means a door, a window or a mark is missing from the picture:

```
vgor: mark/lamp is in no root, its instances not drawn
```

Either the name in `"file"` is wrong, or vgor was not run from the top of the tree; `check` would have said so too. A wrong `"symbol"` is said the same way. Still look for every instance in the picture.

Next, check that each door and window opens into the right room. Render them open, and the lights on. An `--input` without an id sets that input on every instance that has it:

```sh
build/tools/vgor/vgor render plan/flat.grph plan/flat-open.png --size 920x780 \
    --input state/open=1 --input state/on=1
```

![The same plan with every door and window open into its room and every light lit in amber.](floor-plan/flat-open.png)

To set one instance alone, put its id and a colon before the name: `--input 10:state/open=1` opens only the front door. An `--input` whose name no instance has, or whose id is no instance's, changes nothing, and `render` says so:

```
vgor: an input given set no input of a symbol drawn: 20:state/open=1
```

Show both pictures to the user. If something is wrong, change the text and go back to step 3.

**Done when** the user says the picture matches their home.

## 5. Get an API key

If the user already has an API key, use it and go on to step 6.

Otherwise, ask for a key on the gateway's own machine, sent to `localhost`; an agent on another machine asks the user to run this there. 8080 is p4's port unless p4 was started with another `--http-port`:

```sh
curl -X POST -d '{"devicetype": "floor-plan"}' http://localhost:8080/api
```

The answer holds the key:

```json
[{"success":{"username":"<apikey>"}}]
```

Sent from another machine, or to the gateway's network address, the request is refused:

```json
[{"error":{"address":"/","description":"link button not pressed","type":101}}]
```

The one exception is the minute after someone presses Unlock in the web app's tool bar. But Unlock needs a key itself.

**Done when** you have a key. The user needs it too, in step 9.

## 6. Upload the plan

Upload the file under a name of its own: two parts of lower-case letters, digits and `-`, joined by a `/`. This guide uses `home/ground`. A home of several floors has a file each, such as `home/ground` and `home/upstairs`.

```sh
curl -X PUT --data-binary @plan/flat.grph http://<gateway>/api/<apikey>/graphics/home/ground
```

The answer gives the file's SHA-1 and its size in bytes, the same as `shasum plan/flat.grph` and `wc -c plan/flat.grph`:

```json
[{"success":{"/graphics/home/ground":{"hash":"2a5a4db145de3f39b90a9dd50671495a11134b38","size":12906}}}]
```

The gateway refuses a file that isn't a graphic with status 400, and one larger than 1 MiB with 413.

**Done when** `curl http://<gateway>/api/<apikey>/graphics` lists `home/ground` with `"uploaded": true` and the hash of your file:

```json
{"home/ground": {"hash": "2a5a4db145de3f39b90a9dd50671495a11134b38", "shipped": false, "size": 12906, "uploaded": true}}
```

The listing names every other graphic too, the library's among them.

## 7. Make it a plan

A graphic file is only a picture until a resource link makes it a plan of the web app. The link names the file alone, and its `name` is the plan's title on the Plan page:

```sh
curl -X POST -d '{"name": "Ground floor", "classid": 15001, "links": ["/graphics/home/ground"]}' \
    http://<gateway>/api/<apikey>/resourcelinks
```

The answer gives the link's number:

```json
[{"success":{"id":"1"}}]
```

Make one such link for each floor. With two or more, the Plan page lets the user choose among them, in the order the links were made. With none, it shows the plan p4 ships, `plan/ground`.

**Done when** `curl http://<gateway>/api/<apikey>/resourcelinks` lists the link.

## 8. Link each device

Find the user's devices on the gateway. The first call lists every device by its MAC address, its `uniqueid`; the second gives one device's name:

```sh
curl http://<gateway>/api/<apikey>/devices
curl http://<gateway>/api/<apikey>/devices/00:0b:57:ff:fe:00:00:01
```

```json
["00:0b:57:ff:fe:00:00:01", "00:0b:57:ff:fe:00:00:02", "00:0b:57:ff:fe:00:00:03",
 "00:0b:57:ff:fe:00:00:04", "00:0b:57:ff:fe:00:00:05", "00:0b:57:ff:fe:00:00:06",
 "00:15:8d:00:01:00:00:07", "00:15:8d:00:01:00:00:08", "00:15:8d:00:01:00:00:09"]
```

```
{"name": "Living room", "manufacturername": "IKEA of Sweden", "subdevices": [...], ...}
```

Match each device by the name the user gave in step 1, and ask the user when a name is unclear. In the example:

| Device | `uniqueid` | Instances |
| --- | --- | --- |
| Living room | `00:0b:57:ff:fe:00:00:01` | 20 |
| Dining table | `00:0b:57:ff:fe:00:00:02` | 21 |
| Kitchen | `00:0b:57:ff:fe:00:00:03` | 22 |
| Bedroom | `00:0b:57:ff:fe:00:00:04` | 23 |
| Bathroom | `00:0b:57:ff:fe:00:00:05` | 24 |
| Hall | `00:0b:57:ff:fe:00:00:06` | 25 |
| Hall motion | `00:15:8d:00:01:00:00:07` | 26 |
| Living room temperature | `00:15:8d:00:01:00:00:08` | 27 |
| Front door | `00:15:8d:00:01:00:00:09` | 28, and the front door, 10 |

![Three columns. On the left, four of the plan's instances: the living room door 11, the living room light 20, the front door 10 and the door contact 28. On the right, two of the user's devices: the Living room light and the Front door sensor, each by its /devices address. In the middle, highlighted, one resource link per bound instance, each starting with the instance's address and then naming the device: /graphics/home/ground/20 then the light, /graphics/home/ground/10 then the contact sensor, /graphics/home/ground/28 then the contact sensor. Arrows run from each link to its instance and to its device. The living room door has no link: it is only a picture.](../images/floor-plan-binding.png)

The plan file doesn't say which device is which; a resource link does. Its `links` list starts with the instance's address, the file's followed by the instance's id, `/graphics/home/ground/<id>`, then the device's, `/devices/<uniqueid>`. The link for the living room light:

```sh
curl -X POST -d '{"name": "home/ground 20", "classid": 15001, "links": ["/graphics/home/ground/20", "/devices/00:0b:57:ff:fe:00:00:01"]}' \
    http://<gateway>/api/<apikey>/resourcelinks
```

The answer gives the link's number:

```json
[{"success":{"id":"2"}}]
```

Make one link for each instance in the table: the example needs nine more. The front door's sensor has two, one for its mark and one for the front door, so the door on the plan opens when the real one does. French doors are two door instances, and their sensor has a link to each, as to its mark. A device with several parts, such as a motion sensor that also measures temperature, is one device: its mark shows all of them.

**Done when** `curl http://<gateway>/api/<apikey>/resourcelinks` lists a link for every device.

## 9. See it in the web app

Open `http://<gateway>/#/plan` in a browser. Press API key in the tool bar, paste the key from step 5, and press Use API key.

The Plan page shows the plan, with the rooms listed beside it; with several plans, a choice above the rooms picks the floor, and the browser remembers it. Each linked device shows its name and state under its mark. A click on a light switches it, and when the real front door opens, the front door on the plan opens too.

Two things may surprise the user:

- A device that already has a place on the network map is drawn there instead of where the file puts it. Drag its mark to the right place; the web app keeps the new place.
- A device with no mark on the plan is listed above the rooms. Drag it onto the plan to place it there.

**Done when** the user sees their home with their devices in it.

## Change the plan later

Edit the text form, then repeat steps 3, 4 and 6. The links stay valid as long as the file keeps its name and the instances keep their ids.

- To remove a link: `curl -X DELETE http://<gateway>/api/<apikey>/resourcelinks/<id>`.
- To remove the plan: delete its plan link, then the file, `curl -X DELETE http://<gateway>/api/<apikey>/graphics/home/ground`. Without any plan link, the Plan page shows the plan p4 ships.
- If the text form is lost, download the plan and decompile it. The ids and the symbols' names are kept, but the other names come back as `i10`, `pa3` and so on.

```sh
curl -o plan/ground.grph http://<gateway>/api/<apikey>/graphics/home/ground
build/tools/vgor/vgor decompile plan/ground.grph plan/ground.json
```

## More

- [Graphic files](../formats/graphics.md): what a plan file holds and how it moves.
- [vgor](../tools/vgor.md): every command, option and key of the text form.
- [/graphics](../api/graphics.md) and [/resourcelinks](../api/resourcelinks.md): the REST API calls used here.
