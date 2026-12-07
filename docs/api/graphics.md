# /graphics

## The library

These are the graphics the gateway ships, its library, which it serves by the calls on this page. Each one plays here on its own, stepping through states that a device of its kind reports. The [format's specification](../formats/graphics.md#devices-from-the-library) says how a file draws and moves, and lets you play each device by hand.

![The library's nineteen device pictures in a grid, each named under it: a curtain, a roller shutter and a venetian blind, a ceiling fan, a light, a door lock, a casement window, a door seen from above, a metering plug and a power strip, six sensors for air quality, climate, light, motion, smoke and water, a dimmer switch, a radiator valve and a wall thermostat.](graphics/showcase.png)

## Overview

A graphic is a picture that moves with the devices' state: a floor plan, a door that opens with its contact, a lamp that shows its light's colour when it is on. Each is a file of p4's own format ([its specification](../formats/graphics.md)), made with vgor, the graphic tools (`tools/vgor`). The gateway keeps the files, checks each one as it comes, and serves them to the web app and any other client. It never draws one and never reads what one shows.

These calls are new, a draft open for comment ([coverage](../rest-api.md)). A file is named `<kind>/<name>`, such as `light/light` or `plan/ground`. Each of the two parts is made of lower-case letters, digits and `-`, and the name is 64 octets at most. These are the paths, each with its methods:

![A tree of two paths rooted at /api/<apikey>/graphics, both new. GET on /graphics returns every file by its name. On /graphics/<kind>/<name>, GET returns the file, PUT uploads it and DELETE removes the upload.](../images/api-graphics-paths.png)

The files that come with the program are its library. A file uploaded with the same name is served in place of the library's, and deleting the upload shows the library's file again. A file of the library itself can't be deleted:

![Three names side by side, each with an uploads row over a library row, and under them what a DELETE gives. light/light has no upload, so GET serves the shipped file, and DELETE answers 403, as the file stays. plan/upstairs has only an upload, which GET serves. DELETE removes it, with a deleted event, and the name then answers 404. plan/ground has both. GET serves the upload, and the shipped file is hidden behind it. DELETE removes the upload, with a changed event, and the shipped file is served again.](../images/api-graphics-lookup.png)

A drawing style draws some of the library's files its own way. A style's name is one part of a name, 32 octets at most, such as `cute` or `technical`. Its files are named as the library's and asked with `?style=<style>`: the gateway serves the user's file of the style, else the shipped one, else the library's file of the name, the user's before the shipped. A style holds only the files it changes.

## Calls

### Get every file

`GET /api/<apikey>/graphics`

Every file by its name, the library's in their names' order, then each style's files by style and name. A style's file is listed as `styles/<style>/<kind>/<name>`, which no name of the library is, with its `style`. That key is no address: the file is `/graphics/<kind>/<name>?style=<style>`.

```json
{"light/light": {"hash": "2c0f…", "shipped": true, "size": 5422, "uploaded": false},
 "plan/ground": {"hash": "91ab…", "shipped": true, "size": 3078, "uploaded": true},
 "styles/cute/light/light": {"hash": "7d1e…", "shipped": true, "size": 6120, "style": "cute", "uploaded": false}}
```

| Field | Meaning |
| --- | --- |
| `hash` | The served file's SHA-1, 40 hex digits. |
| `shipped` | It comes with the program. |
| `size` | The served file's octets. |
| `style` | The style of a style's file; a file of the library has none. |
| `uploaded` | An upload of it is served, in place of the shipped one if there is one. |

### Get a file

`GET /api/<apikey>/graphics/<kind>/<name>`

The file, `application/octet-stream`, its `ETag` its SHA-1 in quotes, with `Cache-Control: no-cache`: a browser keeps the file and asks again with its tag. A request whose `If-None-Match` names that tag is answered 304, with no body. An upload or a deletion of the name changes the tag.

| Status | Error | When |
| --- | --- | --- |
| 404 | 3 | No file of that name. |

### Get a file in a style

`GET /api/<apikey>/graphics/<kind>/<name>?style=<style>`

The file as the style draws it, else the library's, as above, its `ETag` the served file's SHA-1. A style the gateway has no file of, or a value that isn't a style's name, gets the library's file: it is never refused. The value is taken as written, not decoded.

| Status | Error | When |
| --- | --- | --- |
| 404 | 3 | No file of that name, in the style nor in the library. |

### Upload a file

`PUT /api/<apikey>/graphics/<kind>/<name>`

The file is the body, with its `Content-Length`. The API key, the name, a style and the length are checked before a byte of the body is read, and a client that sends `Expect: 100-continue` waits for the gateway's `100 Continue`. The body is then written to a file of its own and checked. Only a file that passes is put in place of any upload of that name, so nothing of a refused body is kept:

![A sequence between a client, the gateway and the event stream. The gateway checks the head of the PUT alone: its API key, its name, its length and the room left. Only then does it answer 100 Continue and write the body to a part file of its own. The part file is checked and moved into place over any upload of its name. A changed event, or an added event for a new name, goes out, and the client gets 200 with the hash and size of the file. This answer is highlighted, as the file is served from then on. When the head is refused, the rest of the body is drained for 2 seconds at most.](../images/api-graphics-upload.png)

```http
PUT /api/<apikey>/graphics/plan/ground HTTP/1.1
Host: gateway:8080
Content-Type: application/octet-stream
Content-Length: 3078
Expect: 100-continue
```

```json
[{"success": {"/graphics/plan/ground": {"hash": "91ab…", "size": 3078}}}]
```

| Status | Error | When |
| --- | --- | --- |
| 400 | 7 | The name or the style isn't of the form, there is no body, or the file's check refuses it, the description saying why. |
| 403 | 1 | The API key isn't known: nothing is read. |
| 413 | 7 | The body is longer than 1 MiB. |
| 507 | 11 | The uploads would come past 32 MiB together, or the index past 1024 files, the styles' and the shipped ones among them. |
| 503 | | Two uploads are under way already. |

A refusal closes the connection, as its body is never kept: the gateway reads on for two seconds at most, so that the client sees the status rather than a reset.

`PUT /api/<apikey>/graphics/<kind>/<name>?style=<style>` uploads a style's file the same way, its success's address `/graphics/<kind>/<name>?style=<style>`. The style must be a style's name: an empty or malformed one is answered 400, so a style's upload never lands in the library.

The check is the file's structure, as the gateway reads it back: a RIFF of form `GRPH` of its own length, every chunk inside it, its version known, no chunk twice, every chunk of records its count of records long. What the records refer to is the tool's to check before it uploads.

### Delete a file

`DELETE /api/<apikey>/graphics/<kind>/<name>`

The upload removed; a shipped file of its name is served again.

```json
[{"success": "/graphics/plan/ground deleted."}]
```

`DELETE /api/<apikey>/graphics/<kind>/<name>?style=<style>` removes the upload of a style's file: the style's shipped file is served again, else the library's file of the name. Its success reads `/graphics/<kind>/<name>?style=<style> deleted.`

| Status | Error | When |
| --- | --- | --- |
| 400 | 7 | The style isn't of the form. |
| 403 | 8 | Only the shipped file is there: it stays. |
| 404 | 3 | No file of that name, or none in that style. |

## Events

A socket on the event stream that sends `{"graphics": true}` gets an event each time a file is uploaded or deleted; `{"graphics": false}` stops them. A client that doesn't ask never gets one.

```json
{"e": "changed", "hash": "91ab…", "id": "plan/ground", "r": "graphics", "t": "event"}
```

`e` is `added` for a name not there before, `changed` for one served anew, a shipped file shown again among them, and `deleted`, with no `hash`, for one gone. An event of a style's file names its `style`, and tells of the name in that style alone: a style's upload of a name the library has but the style doesn't ship is `added`, and its deletion `deleted`, though the name in that style is then served from the library. An event of a library's file, which has no `style`, changes the name in every style that lacks it too.

```json
{"e": "changed", "hash": "7d1e…", "id": "light/light", "r": "graphics", "style": "cute", "t": "event"}
```

## Related docs

- [REST API coverage](../rest-api.md): every resource and how far it is served.

<script type="application/json" id="grph-figures">
{"showcase": {"size": [300, 260], "cell": 130, "ease": 1400, "grid": [
  {"file": "cover/curtain", "label": "A curtain drawn shut and open again",
   "cycle": {"every": [11000, 8000, 9000, 8000], "offset": 2130,
             "steps": [{"state/lift": 20}, {"state/lift": 100}, {"state/lift": 60}, {"state/lift": 0}]}},
  {"file": "cover/roller-shutter", "label": "A roller shutter lowered and raised",
   "cycle": {"every": [10000, 9000, 8000, 9000], "offset": 5020,
             "steps": [{"state/lift": 35}, {"state/lift": 100}, {"state/lift": 70}, {"state/lift": 0}]}},
  {"file": "cover/venetian-blind", "label": "A venetian blind lowered, its slats tilted shut and open, then raised",
   "cycle": {"every": [10000, 8000, 9000, 9000], "offset": 9000,
             "steps": [{"state/lift": 80, "state/tilt": 45}, {"state/lift": 80, "state/tilt": 100}, {"state/lift": 80, "state/tilt": 10}, {"state/lift": 0, "state/tilt": 0}]}},
  {"file": "fan/ceiling", "label": "A ceiling fan speeding up and slowing down",
   "cycle": {"every": [7000, 6000, 7000, 5000, 5000, 6000], "offset": 850,
             "steps": [{"state/speed": 2}, {"state/speed": 3}, {"state/speed": 4}, {"state/speed": 2}, {"state/speed": 1}, {"state/speed": 0}]}},
  {"file": "light/light", "label": "A light dimmed, switched off, and lit again in another colour",
   "cycle": {"every": [8000, 7000, 3000, 8000, 7000, 3000], "offset": 350,
             "steps": [{"state/on": 1, "state/bri": 254, "state/colormode": {"ct": 454}}, {"state/on": 1, "state/bri": 90, "state/colormode": {"ct": 454}}, {"state/on": 0, "state/bri": 90, "state/colormode": {"ct": 454}}, {"state/on": 1, "state/bri": 220, "state/colormode": {"hs": [49000, 200]}}, {"state/on": 1, "state/bri": 80, "state/colormode": {"hs": [49000, 200]}}, {"state/on": 0, "state/bri": 80, "state/colormode": {"hs": [49000, 200]}}]}},
  {"file": "lock/door", "label": "A door lock locking and unlocking",
   "cycle": {"every": [18000, 18000], "offset": 1350,
             "steps": [{"config/lock": 1}, {"config/lock": 0}]}},
  {"file": "opening/casement", "label": "A casement window opened and closed",
   "cycle": {"every": [19000, 17000], "offset": 5680,
             "steps": [{"state/open": 1}, {"state/open": 0}]}},
  {"file": "opening/door", "label": "A door, seen from above, swung open and shut",
   "cycle": {"every": [17000, 19000], "offset": 3000,
             "steps": [{"state/open": 1}, {"state/open": 0}]}},
  {"file": "plug/eu-meter", "label": "A metering plug, its meter turning faster as the power drawn rises, then switched off",
   "cycle": {"every": [10000, 9000, 10000, 7000], "offset": 2410,
             "steps": [{"state/on": 1, "state/power": 120}, {"state/on": 1, "state/power": 260}, {"state/on": 1, "state/power": 40}, {"state/on": 0, "state/power": 0}]}},
  {"file": "plug/power-strip", "label": "A power strip switching its outlets on and off one by one",
   "cycle": {"every": [6000, 6000, 6000, 6000, 6000, 6000], "offset": 4350,
             "steps": [{"1": {"state/on": 1}, "2": {"state/on": 0}, "3": {"state/on": 1}}, {"1": {"state/on": 1}, "2": {"state/on": 1}, "3": {"state/on": 1}}, {"1": {"state/on": 0}, "2": {"state/on": 1}, "3": {"state/on": 1}}, {"1": {"state/on": 0}, "2": {"state/on": 1}, "3": {"state/on": 0}}, {"1": {"state/on": 0}, "2": {"state/on": 0}, "3": {"state/on": 0}}, {"1": {"state/on": 1}, "2": {"state/on": 0}, "3": {"state/on": 0}}]}},
  {"file": "sensor/air-quality", "label": "An air quality sensor as the air grows stale and clears again",
   "cycle": {"every": [10000, 8000, 9000, 9000], "offset": 4710,
             "steps": [{"state/airqualityppb": 150, "state/pm2_5": 6}, {"state/airqualityppb": 900, "state/pm2_5": 30}, {"state/airqualityppb": 2600, "state/pm2_5": 80}, {"state/airqualityppb": 700, "state/pm2_5": 20}]}},
  {"file": "sensor/climate-round", "label": "A thermometer as the room warms and cools",
   "cycle": {"every": [9000, 9000, 9000, 9000], "offset": 8670,
             "steps": [{"state/temperature": 2150, "state/humidity": 4800}, {"state/temperature": 2240, "state/humidity": 5100}, {"state/temperature": 2310, "state/humidity": 5600}, {"state/temperature": 2060, "state/humidity": 4500}]}},
  {"file": "sensor/light-level", "label": "A light sensor from a lit room to daylight and dusk",
   "cycle": {"every": [9000, 9000, 9000, 9000], "offset": 5340,
             "steps": [{"state/lightlevel": 22042, "state/lux": 160}, {"state/lightlevel": 33011, "state/lux": 2000}, {"state/lightlevel": 39032, "state/lux": 8000}, {"state/lightlevel": 6991, "state/lux": 5}]}},
  {"file": "sensor/motion", "label": "A motion sensor seeing someone, then no one",
   "cycle": {"every": [14000, 22000], "offset": 4010,
             "steps": [{"state/presence": 1, "state/temperature": 2150}, {"state/presence": 0, "state/temperature": 2150}]}},
  {"file": "sensor/smoke", "label": "A smoke alarm, quiet, then ringing for a while",
   "cycle": {"every": [28000, 8000], "offset": 6680,
             "steps": [{"state/fire": 0}, {"state/fire": 1}]}},
  {"file": "sensor/water-leak", "label": "A water leak sensor, dry, then water spreading around it",
   "cycle": {"every": [20000, 16000], "offset": 3670,
             "steps": [{"state/water": 0}, {"state/water": 1}]}},
  {"file": "switch/dimmer", "label": "A dimmer switch, its keys lit as they are pressed and held",
   "cycle": {"every": [8000, 5000, 9000, 7000, 7000], "offset": 7600,
             "steps": [{"state/buttonevent": 1002}, {"state/buttonevent": 2001}, {"state/buttonevent": 2003}, {"state/buttonevent": 3002}, {"state/buttonevent": 4002}]}},
  {"file": "thermostat/radiator-valve", "label": "A radiator valve opening as its setpoint is raised, closing as it is lowered",
   "cycle": {"every": [9000, 9000, 9000, 9000], "offset": 7020,
             "steps": [{"config/heatsetpoint": 2100, "state/temperature": 1950, "state/valve": 45}, {"config/heatsetpoint": 2300, "state/temperature": 1980, "state/valve": 80}, {"config/heatsetpoint": 2300, "state/temperature": 2180, "state/valve": 35}, {"config/heatsetpoint": 1800, "state/temperature": 2120, "state/valve": 0}]}},
  {"file": "thermostat/wall", "label": "A wall thermostat, its setpoint moved up and down",
   "cycle": {"every": [9000, 9000, 9000, 9000], "offset": 8100,
             "steps": [{"config/heatsetpoint": 2150, "state/temperature": 1980, "state/humidity": 4600, "state/on": 1}, {"config/heatsetpoint": 2250, "state/temperature": 2040, "state/humidity": 4600, "state/on": 1}, {"config/heatsetpoint": 2250, "state/temperature": 2210, "state/humidity": 4700, "state/on": 0}, {"config/heatsetpoint": 1900, "state/temperature": 2150, "state/humidity": 4700, "state/on": 0}]}}]}}
</script>
<link rel="preload" as="fetch" crossorigin href="../../graphics/cover/curtain.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/cover/roller-shutter.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/cover/venetian-blind.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/fan/ceiling.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/light/light.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/lock/door.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/opening/casement.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/opening/door.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/plug/eu-meter.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/plug/power-strip.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/air-quality.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/climate-round.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/light-level.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/motion.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/smoke.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/sensor/water-leak.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/switch/dimmer.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/thermostat/radiator-valve.grph">
<link rel="preload" as="fetch" crossorigin href="../../graphics/thermostat/wall.grph">
<link rel="stylesheet" href="graphics/showcase.css">
<script type="module" src="../../webapp/js/grph-figures.js"></script>
