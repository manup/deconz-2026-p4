# Make your own floor plan

This guide makes a floor plan of the user's home for the web app's Plan page. On the plan, each device sits where it is in the home and shows its state: a lamp lights up when it is on, a window opens when its contact sensor does.

A coding agent can follow it from start to end. The user answers questions about the home, says whether the picture is right, and sees the result in the web app.

![Two rows of numbered steps. The top row, on the agent's machine: ask the user, write the plan, compile and check, render and look. An arrow leads from render and look back to write the plan, for when the picture is not right yet; render and look is highlighted, because there the user says yes or no. Once the picture is right, an arrow leads down to the bottom row, on the gateway: get an API key, upload the plan, link each device, see it in the web app.](../images/floor-plan-steps.png)

The plan is written and checked on the agent's machine, and changes there until the user is happy with it. Only then does anything go to the gateway.

The steps use one small example all the way through: a flat of two rooms, with a door, a window, a lamp and a contact sensor. Its text form is [floor-plan/flat.json](floor-plan/flat.json).

## Before you start

- **vgor**, the graphic tool that comes with p4. `cmake -B build` and then `cmake --build build` in the p4 source tree build it as `build/tools/vgor/vgor`. The commands below call it `vgor`.
- **The p4 source tree.** vgor draws doors, windows and devices from the library in its `graphics/` folder. The commands below write `<p4>` for the tree's folder.
- **A gateway running p4**, and `curl`. The commands write `<gateway>` for its address and port, such as `localhost:8080` on the gateway's own machine.

## 1. Ask the user about the home

Ask for:

- **Each room:** its name, its inside length and width, and where it lies next to the others.
- **The walls:** how thick they are.
- **Each door and window:** which wall it is in, how far it is from a corner, how wide it is, and which way it opens. For a door, also which room it opens into and which side its hinge is on.
- **Each device:** what it is, which room it is in, where in the room, and its name in the app.

Then write the answers back as one short summary in millimetres, and ask the user to confirm it. For the example flat:

> Living room, 5000 × 4000, on the left. Bedroom, 3500 × 4000, to its right. Walls 100 thick. A door 880 wide in the wall between them, 1500 from the top, opening into the living room. A window 1200 wide in the bedroom's top wall, 1150 from its left corner. The lamp "Living room lamp" on the living room's ceiling, in the middle. The contact sensor "Bedroom window" on the window, near the side that opens.

**Done when** the user agrees with the summary.

## 2. Write the plan

The plan is a JSON file, vgor's text form. Every length in it is in millimetres. Point 0, 0 is the inside top-left corner of the home, x runs to the right and y runs down. [vgor's reference](../tools/vgor.md) lists every key of the text form; this step needs only a few of them.

A plan has four parts:

- **Rooms.** Each room is a closed path around its floor, in style `space`, and a tag `[path, "room", name]`. The web app lists the rooms by these tags.
- **Walls.** One path in style `wall`, a rectangle for each piece of wall, as thick as the real wall. Leave a gap in the wall for each door and window.
- **Doors and windows.** An instance of `opening/door` or `opening/window` from the library, set in its gap as the figure below shows. The door is 880 wide; for another width `w`, set `"scale"` to `w / 880`. The window is 1000 wide; for another width, set `"scale"` to `[w / 1000, 1]`.
- **Devices.** One instance of a mark for each device, from the table below, at the device's place, with `"scale": 12`.

![A room drawn from above, its four walls each broken by a gap with a door in it. Every door is drawn from inside the room: a dot marks its at, the end of the gap you reach first going clockwise round the room. From there an arrow runs along the gap, and the door swings into the room from the far end. Each wall is labelled with its rotation: top 0, right 90, bottom 180, left 270. In the room's top-left corner, the frame: 0, 0 at the corner, x to the right, y down.](../images/floor-plan-openings.png)

Every door and window is placed the same way. Stand in the room it opens into. Its `at` is the end of its gap you reach first going clockwise, on the room's side of the wall. Its `rotation` comes from its wall. A door's hinge is at the far end of the gap and a window's at its `at`. For the hinge at the other end, set `"mirror": "x"` and put `at` at the other end of the gap. A door or window fills 100 mm of the wall from the room's side, so in a thicker wall the rest of the gap stays open.

| Device | Mark |
| --- | --- |
| a light | `mark/light` |
| a smart plug | `mark/plug` |
| a range extender | `mark/repeater` |
| a motion sensor | `mark/motion` |
| a temperature, humidity or pressure sensor | `mark/climate` |
| a light sensor | `mark/light-level` |
| any other device: a contact sensor, a switch | `mark/device` |

Use a mark for every device, not the library's larger device pictures such as `light/bulb-e27`. The web app draws marks at a fixed size and lets the user drag them, and it counts a device as on the plan only by its mark.

Give every instance an `id` of its own, and never change it. In step 7, each device is linked to its instance by this id.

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

The door is in the living room's right wall, as the living room is the room it opens into, so its rotation is 90 and its `at` is the top end of its gap. The window is in the bedroom's top wall, so it needs no rotation.

**Done when** the file holds every room, wall, opening and device from the summary.

## 3. Compile and check

```sh
vgor compile flat.json flat.grph
vgor check flat.grph
```

`compile` says nothing when it succeeds. `check` answers:

```
flat.grph: good
```

A mistake in the text stops `compile` with the line and column where it found it, such as a misspelt `rotation`:

```
flat.json:29:34: a key of no meaning here
```

Fix the text and compile again.

**Done when** `check` says `good`.

## 4. Render and look

```sh
vgor render flat.grph flat.png --size 960x480 --root <p4>/graphics
```

![The example flat from above: the living room on the left with the lamp's mark in its middle, the bedroom on the right with the window in its top wall and the contact sensor's mark beside it, the door shut in the wall between them.](floor-plan/flat.png)

`render` says nothing when it found every file the plan names. A line like this one means a door, a window or a mark is missing from the picture:

```
vgor: mark/lamp is in no root, its instances not drawn
```

Either the name in `"file"` is wrong, or `--root` doesn't point at the library. `compile` and `check` don't notice this, so read what `render` says and look for every instance in the picture.

Then check that each door and window opens into the right room and each device is in the right place. Set their inputs: the number before the colon is the instance's id.

```sh
vgor render flat.grph flat-open.png --size 960x480 --root <p4>/graphics \
    --input 10:state/open=1 --input 11:state/open=1 --input 20:state/on=1
```

![The same flat with the door open into the living room, the window open into the bedroom and the lamp lit.](floor-plan/flat-open.png)

Show both pictures to the user. If something is wrong, change the text and go back to step 3.

**Done when** the user says the picture matches their home.

## 5. Get an API key

The gateway gives a key only to a request made on its own machine to `localhost`, not to its network address, or to one from anywhere within a minute of being unlocked. Unlock in the web app's tool bar unlocks it, but needs a key itself. If the user already has a key, use that instead.

On the gateway's own machine, where 8080 is p4's port unless it was started with another `--http-port`:

```sh
curl -X POST -d '{"devicetype": "floor-plan"}' http://localhost:8080/api
```

The answer holds the key:

```json
[{"success":{"username":"<apikey>"}}]
```

When the gateway is locked, it refuses:

```json
[{"error":{"address":"/","description":"link button not pressed","type":101}}]
```

**Done when** you have a key. The user needs it too, in step 8.

## 6. Upload the plan

The web app's Plan page shows the plan named `plan/ground`. p4 ships a plan of that name; one uploaded under the same name is shown in its place.

```sh
curl -X PUT --data-binary @flat.grph http://<gateway>/api/<apikey>/graphics/plan/ground
```

The answer gives the file's SHA-1 and its size in bytes, the same as `shasum flat.grph` and `wc -c flat.grph`:

```json
[{"success":{"/graphics/plan/ground":{"hash":"0b01fe745b7086a03ee48c1c2d1c902961f8691e","size":1800}}}]
```

A file that is no graphic is refused with status 400, and one larger than 1 MiB with 413.

**Done when** `curl http://<gateway>/api/<apikey>/graphics` lists `plan/ground` with `"uploaded": true`.

## 7. Link each device

Find the user's devices on the gateway. Lights and sensors are listed apart:

```sh
curl http://<gateway>/api/<apikey>/lights
curl http://<gateway>/api/<apikey>/sensors
```

Each answer is an object keyed by the resource's number. Match each device by the name the user gave in step 1, and ask the user when a name is unclear. Shortened, for the example:

```
{"8": {"name": "Living room lamp", "type": "Extended color light", "state": {"on": false, ...}, ...}}
{"5": {"name": "Bedroom window", "state": {"open": false, ...}, ...}}
```

So the lamp is `/lights/8` and the contact sensor is `/sensors/5`.

![Three columns. On the left, the plan's instances: door 10, lamp 20, window 11, contact 21. On the right, the user's devices: /lights/8, the lamp, and /sensors/5, the contact sensor. In the middle, highlighted, one resource link per bound instance, each starting with the instance's address and then naming the device: /graphics/plan/ground/20 then /lights/8, /graphics/plan/ground/11 then /sensors/5, /graphics/plan/ground/21 then /sensors/5. Arrows run from each link to its instance and to its device. The door has no link: it is only a picture.](../images/floor-plan-binding.png)

The plan file names no device. A resource link ties an instance to a device: its `links` list starts with the instance's address, `/graphics/plan/ground/<id>`, and then names the device's resources. `classid` 15001 marks it as a plan's link. One link for the lamp:

```sh
curl -X POST -d '{"name": "plan/ground 20", "classid": 15001, "links": ["/graphics/plan/ground/20", "/lights/8"]}' \
    http://<gateway>/api/<apikey>/resourcelinks
```

The answer gives the link's number:

```json
[{"success":{"id":"1"}}]
```

Make one link for every device's mark. The example needs two more: the contact sensor's mark, 21, to `/sensors/5`, and the window, 11, to `/sensors/5` as well, so the window on the plan opens when the real one does. Some devices have several resources, such as a motion sensor that also measures temperature. List all of them in one link, after the instance's address.

**Done when** `curl http://<gateway>/api/<apikey>/resourcelinks` lists a link for every device.

## 8. See it in the web app

Open `http://<gateway>/#/plan` in a browser. Press API key in the tool bar, paste the key from step 5, and press Use API key.

The Plan page shows the plan, with the rooms listed beside it. Each linked device shows its name and state under its mark. A click on the lamp switches it, and when the window is opened, it opens on the plan too.

Two things may surprise the user:

- A device that already has a place on the network map is drawn there instead of where the file puts it. Drag its mark to the right place; the web app keeps the new place.
- A device with no mark on the plan is listed above the rooms. Drag it onto the plan to place it there.

**Done when** the user sees their home with their devices in it.

## Change the plan later

Edit the text form, then repeat steps 3, 4 and 6. The links stay valid as long as the instances keep their ids.

- To remove a link: `curl -X DELETE http://<gateway>/api/<apikey>/resourcelinks/<id>`.
- To go back to the plan p4 ships: `curl -X DELETE http://<gateway>/api/<apikey>/graphics/plan/ground`.
- If the text form is lost, download the plan and turn it back into text. The ids are kept, but the names come back as `i10`, `pa3` and the like.

```sh
curl -o ground.grph http://<gateway>/api/<apikey>/graphics/plan/ground
vgor decompile ground.grph ground.json
```

## More

- [Graphic files](../formats/graphics.md): what a plan file holds and how it moves.
- [vgor](../tools/vgor.md): every command, option and key of the text form.
- [/graphics](../api/graphics.md) and [/resourcelinks](../api/resourcelinks.md): the REST API calls used here.
