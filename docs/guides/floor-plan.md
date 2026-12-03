# Make your own floor plan

This guide makes a floor plan of the user's home for the web app's Plan page. On the plan, each device sits where it is in the home and shows its state: a lamp lights up when it is on, a window opens when its contact sensor does.

A coding agent follows the steps in order. The user answers questions about the home, says whether the picture is right, and sees the result in the web app.

![Two rows of numbered steps. The top row, on the agent's machine: ask the user, write the plan, compile and check, render and look. An arrow leads from render and look back to write the plan, for when the picture is not right yet; render and look is highlighted, because there the user says yes or no. Once the picture is right, an arrow leads down to the bottom row, on the gateway: get an API key, upload the file, make it a plan, link each device, see it in the web app.](../images/floor-plan-steps.png)

The plan stays on the agent's machine until the user says the picture is right. Only then does anything go to the gateway.

The steps use one small example all the way through: a flat of two rooms, with a door, a window, a lamp and a contact sensor. Its text form is [floor-plan/flat.json](floor-plan/flat.json).

## Before you start

- **The p4 source tree, with vgor built.** vgor is p4's graphic tool. `cmake -B build` and then `cmake --build build` build it as `build/tools/vgor/vgor`. Run the vgor commands below from the top of the tree: vgor takes the doors, windows and device marks from the library in `graphics/` there.
- **A gateway running p4**, and `curl`. The commands write `<gateway>` for its address and port, such as `localhost:8080` on the gateway's own machine.

## 1. Ask the user about the home

Ask for:

- **Each room:** its name, its inside length and width, and where it lies next to the others.
- **The walls:** how thick they are.
- **Each door and window:** which wall it is in, how far it is from a corner, how wide it is, which room it opens into, and which end of the gap its hinge is at, as seen on the plan: left, right, top or bottom.
- **Each opening without a door:** which wall, where and how wide.
- **Each device:** what it is, which room it is in, where in the room, and its name in the app. A sensor on a door or window goes beside it, outside the way it swings.

Then write the answers back as one short summary in millimetres, and ask the user to confirm it. For the example flat:

> Living room, 5000 × 4000, on the left. Bedroom, 3500 × 4000, to its right. Walls 100 thick. A door 880 wide in the wall between them, 1500 from the top, opening into the living room, hinged at its bottom end. A window 1200 wide in the bedroom's top wall, 1150 from its left corner, opening into the bedroom, hinged at its left end. The lamp "Living room lamp" on the living room's ceiling, in the middle. The contact sensor "Bedroom window" on the window, near the side that opens.

**Done when** the user agrees with the summary.

## 2. Write the plan

The plan is a JSON file, vgor's text form. All lengths are in millimetres. Point 0, 0 is the inside top-left corner of the home; x runs to the right and y runs down.

A plan has four parts:

- **Rooms.** Each room is a closed path around its floor, in style `space`, with a tag `[path, "room", name]`. The web app lists the rooms by these tags.
- **Walls.** One path in style `wall`, with a rectangle for each piece of wall, as thick as the real wall. Leave a gap for each door, window and opening. An opening without a door is only the gap. Wind every rectangle the same way round, so they add up where they meet; one wound the other way would cut a hole.
- **Doors and windows.** An instance of `opening/door` or `opening/window` from the library, set in its gap as the figure below shows. The door is 880 wide; for a width `w`, set `"scale"` to `w / 880`. The window is 1000 wide; for a width `w`, set `"scale"` to `[w / 1000, 1]`.
- **Devices.** One instance of a mark for each device, from the table below, at the device's place, with `"scale": 12`.

![A room drawn from above, its four walls each broken by a gap with a door in it. Every door is drawn from inside the room: a dot marks its at, the end of the gap you reach first going clockwise round the room. From there an arrow runs along the gap, and the door swings into the room from the far end. Each wall is labelled with its rotation: top 0, right 90, bottom 180, left 270. In the room's top-left corner, the frame: 0, 0 at the corner, x to the right, y down.](../images/floor-plan-openings.png)

Stand in the room the door or window opens into, and the picture gives its `at` and its `rotation`. A door's hinge is at the far end of the gap, a window's at its `at`. For a hinge at the other end, put `at` at the other end of the gap and set `"mirror": "x"`. Shut, a door lies along the wall on the room's side, with the gap open behind it; a window fills the gap's first 100 mm on the room's side.

An instance names its file and, in `"symbol"`, the symbol in it. Each mark's symbol is the part of its name after the slash, and the inputs are the items of the device that it shows:

| Device | Mark | Symbol | Inputs |
| --- | --- | --- | --- |
| a light | `mark/light` | `light` | `state/on`, `state/bri`, `state/colormode` |
| a smart plug | `mark/plug` | `plug` | `state/on` |
| a range extender | `mark/repeater` | `repeater` | none |
| a motion sensor | `mark/motion` | `motion` | `state/presence` |
| a temperature, humidity or pressure sensor, or a thermostat | `mark/climate` | `climate` | `state/temperature`, in hundredths of a degree |
| a light sensor | `mark/light-level` | `light-level` | none |
| any other device: a contact sensor, a switch | `mark/device` | `device` | none |

The door and the window, `opening/door` and `opening/window`, have the symbols `door` and `window` and the one input `state/open`. A contact sensor shows its state through the door or window it is linked to, in step 8.

Use these marks, not the library's larger device pictures such as `light/bulb-e27`. The web app draws marks at a fixed size and lets the user drag them. A device linked to any other picture counts as not on the plan.

Give every instance its own `id`, and never change it. Step 8 links each device to its instance by this id. The ids are the plan's own: instance 21 has nothing to do with the gateway's `/sensors/21`, so keep the two apart in step 8.

The example flat in full:

```json
{
  "grph": 0,
  "styles": {
    "wall": {"fill": 1, "fillKind": "solid", "line": "none"},
    "space": {"fillKind": "none", "line": "none"}
  },
  "groups": {
    "openings": {"order": 3},
    "devices": {"order": 4}
  },
  "paths": {
    "living": {"style": "space", "order": -1, "closed": true, "start": [0, 0],
               "segments": [["line", [5000, 0]], ["line", [5000, 4000]], ["line", [0, 4000]]]},
    "bedroom": {"style": "space", "order": -1, "closed": true, "start": [5100, 0],
                "segments": [["line", [8600, 0]], ["line", [8600, 4000]], ["line", [5100, 4000]]]},
    "walls": {"style": "wall", "order": 2, "closed": true, "start": [-100, -100],
              "segments": [
                ["line", [6250, -100]], ["line", [6250, 0]], ["line", [-100, 0]],
                ["move", [7450, -100]], ["line", [8700, -100]], ["line", [8700, 0]], ["line", [7450, 0]],
                ["move", [-100, 4000]], ["line", [8700, 4000]], ["line", [8700, 4100]], ["line", [-100, 4100]],
                ["move", [-100, 0]], ["line", [0, 0]], ["line", [0, 4000]], ["line", [-100, 4000]],
                ["move", [8600, 0]], ["line", [8700, 0]], ["line", [8700, 4000]], ["line", [8600, 4000]],
                ["move", [5000, 0]], ["line", [5100, 0]], ["line", [5100, 1500]], ["line", [5000, 1500]],
                ["move", [5000, 2380]], ["line", [5100, 2380]], ["line", [5100, 4000]], ["line", [5000, 4000]]
              ]}
  },
  "instances": {
    "door": {"id": 10, "group": "openings", "file": "opening/door", "symbol": "door",
             "at": [5000, 1500], "rotation": 90},
    "window": {"id": 11, "group": "openings", "file": "opening/window", "symbol": "window",
               "at": [6250, 0], "scale": [1.2, 1]},
    "lamp": {"id": 20, "group": "devices", "file": "mark/light", "symbol": "light",
             "at": [2500, 2000], "scale": 12},
    "contact": {"id": 21, "group": "devices", "file": "mark/device", "symbol": "device",
                "at": [7650, 300], "scale": 12}
  },
  "tags": [
    ["living", "room", "Living room"],
    ["bedroom", "room", "Bedroom"]
  ]
}
```

The door opens into the living room, so it is placed from there: in the living room's right wall, with rotation 90 and its `at` at the top end of the gap. The window opens into the bedroom and sits in its top wall, so it needs no rotation.

**Done when** the file holds every room, wall, opening and device from the summary.

## 3. Compile and check

```sh
build/tools/vgor/vgor compile flat.json flat.grph
build/tools/vgor/vgor check flat.grph
```

`compile` prints nothing when it succeeds. `check` answers:

```
flat.grph: good
```

`check` also finds every door, window and mark in the library, so a misspelt `"file"` or `"symbol"` is caught here:

```
flat.grph: instance 20: mark/lamp is in no root [library-file]
```

A mistake in the text stops `compile` with the line and column of the mistake. A misspelt `rotation`, for example:

```
flat.json:29:34: a key of no meaning here
```

Fix the text and compile again.

**Done when** `check` says `good`.

## 4. Render and look

```sh
build/tools/vgor/vgor render flat.grph flat.png --size 960x480
```

Give `--size` the plan's own proportions, so it fills the picture: this flat is 2 to 1, so 960 × 480.

![The example flat from above: the living room on the left with the lamp's mark in its middle, the bedroom on the right with the window in its top wall and the contact sensor's mark beside it, the door shut in the wall between them.](floor-plan/flat.png)

`render` prints nothing when it drew everything the plan names. A line like this one means a door, a window or a mark is missing from the picture:

```
vgor: mark/lamp is in no root, its instances not drawn
```

Either the name in `"file"` is wrong, or vgor was not run from the top of the tree; `check` would have said so too. A wrong `"symbol"` is said the same way. Still look for every instance in the picture.

Next, check that each door and window opens into the right room. Render them open, and the lamp on. In each `--input`, the number before the colon is the instance's id.

```sh
build/tools/vgor/vgor render flat.grph flat-open.png --size 960x480 \
    --input 10:state/open=1 --input 11:state/open=1 --input 20:state/on=1
```

![The same flat with the door open into the living room, the window open into the bedroom and the lamp lit.](floor-plan/flat-open.png)

An `--input` whose name no instance has, or whose id is no instance's, changes nothing, and `render` says so:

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
curl -X PUT --data-binary @flat.grph http://<gateway>/api/<apikey>/graphics/home/ground
```

The answer gives the file's SHA-1 and its size in bytes, the same as `shasum flat.grph` and `wc -c flat.grph`:

```json
[{"success":{"/graphics/home/ground":{"hash":"0b01fe745b7086a03ee48c1c2d1c902961f8691e","size":1800}}}]
```

The gateway refuses a file that isn't a graphic with status 400, and one larger than 1 MiB with 413.

**Done when** `curl http://<gateway>/api/<apikey>/graphics` lists `home/ground` with `"uploaded": true` and the hash of your file:

```json
{"home/ground": {"hash": "0b01fe745b7086a03ee48c1c2d1c902961f8691e", "shipped": false, "size": 1800, "uploaded": true}}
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

Find the user's devices on the gateway. Lights and sensors are listed separately:

```sh
curl http://<gateway>/api/<apikey>/lights
curl http://<gateway>/api/<apikey>/sensors
```

Each answer is an object keyed by the resource's number. Match each device by the name the user gave in step 1, and ask the user when a name is unclear. If the user gave the numbers instead, use them. Shortened, for the example:

```
{"8": {"name": "Living room lamp", "type": "Extended color light", "state": {"on": false, ...}, ...}}
{"5": {"name": "Bedroom window", "state": {"open": false, ...}, ...}}
```

So the lamp is `/lights/8` and the contact sensor is `/sensors/5`.

![Three columns. On the left, the plan's instances: door 10, lamp 20, window 11, contact 21. On the right, the user's devices: /lights/8, the lamp, and /sensors/5, the contact sensor. In the middle, highlighted, one resource link per bound instance, each starting with the instance's address and then naming the device: /graphics/home/ground/20 then /lights/8, /graphics/home/ground/11 then /sensors/5, /graphics/home/ground/21 then /sensors/5. Arrows run from each link to its instance and to its device. The door has no link: it is only a picture.](../images/floor-plan-binding.png)

The plan file doesn't say which device is which; a resource link does. Its `links` list starts with the instance's address, the file's followed by the instance's id, `/graphics/home/ground/<id>`, then the device's resources. The link for the lamp:

```sh
curl -X POST -d '{"name": "home/ground 20", "classid": 15001, "links": ["/graphics/home/ground/20", "/lights/8"]}' \
    http://<gateway>/api/<apikey>/resourcelinks
```

The answer gives the link's number:

```json
[{"success":{"id":"2"}}]
```

Make one link for each device's mark. The example needs two more: the contact sensor's mark, 21, to `/sensors/5`, and the window, 11, to `/sensors/5` too, so the window on the plan opens when the real one does. Some devices have several resources, such as a motion sensor that also measures temperature. List all of them in the one link, after the instance's address. A device's resources share the start of their `uniqueid`, up to its first `-`.

**Done when** `curl http://<gateway>/api/<apikey>/resourcelinks` lists a link for every device.

## 9. See it in the web app

Open `http://<gateway>/#/plan` in a browser. Press API key in the tool bar, paste the key from step 5, and press Use API key.

The Plan page shows the plan, with the rooms listed beside it; with several plans, a choice above the rooms picks the floor, and the browser remembers it. Each linked device shows its name and state under its mark. A click on the lamp switches it, and when the real window opens, the window on the plan opens too.

Two things may surprise the user:

- A device that already has a place on the network map is drawn there instead of where the file puts it. Drag its mark to the right place; the web app keeps the new place.
- A device with no mark on the plan is listed above the rooms. Drag it onto the plan to place it there.

**Done when** the user sees their home with their devices in it.

## Change the plan later

Edit the text form, then repeat steps 3, 4 and 6. The links stay valid as long as the file keeps its name and the instances keep their ids.

- To remove a link: `curl -X DELETE http://<gateway>/api/<apikey>/resourcelinks/<id>`.
- To remove the plan: delete its plan link, then the file, `curl -X DELETE http://<gateway>/api/<apikey>/graphics/home/ground`. Without any plan link, the Plan page shows the plan p4 ships.
- If the text form is lost, download the plan and decompile it. The ids are kept, but the names come back as `i10`, `pa3` and so on.

```sh
curl -o ground.grph http://<gateway>/api/<apikey>/graphics/home/ground
build/tools/vgor/vgor decompile ground.grph ground.json
```

## More

- [Graphic files](../formats/graphics.md): what a plan file holds and how it moves.
- [vgor](../tools/vgor.md): every command, option and key of the text form.
- [/graphics](../api/graphics.md) and [/resourcelinks](../api/resourcelinks.md): the REST API calls used here.
