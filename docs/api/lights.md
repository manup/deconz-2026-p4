# /lights

## Overview

`/lights` lists the gateway's lights by their ids and shows each one. A client can also rename a light, switch it, dim it, set its colour and make it blink. Every path starts with `/api/<apikey>`. These are the paths, each with its methods:

![A tree of four paths rooted at /api/<apikey>/lights, each with its method beside it. GET on /lights returns every light by its id. GET on /lights/<id> returns one light, and PUT on it renames the light. PUT on /lights/<id>/state switches, dims, sets the colour or alerts. PUT on /lights/<id>/config sets how the light starts and whether it takes a change while off. All four paths are deCONZ v2's.](../images/api-lights-paths.png)

The calls answer as deCONZ v2 does. Of a light's state, everything is set but Philips' and Müller's effects, gradients, `music_sync`, a fan's `speed` and `ontime`. Its other `/lights` calls, such as searching for or deleting a light, aren't served ([coverage](../rest-api.md)).

## Calls

### List lights

`GET /api/<apikey>/lights`

Returns every light, by its id.

**Parameters**: none besides the API key.

**Example**

A gateway with two lights: the LEDVANCE plug from [/devices](devices.md), and an IKEA bulb, which Get a light reads.

```http
GET /api/<apikey>/lights HTTP/1.1
Host: localhost:8080
```

```json
{
  "4": {
    "capabilities": {"alerts": ["none", "select", "lselect"]},
    "config": {"groups": [], "on": {"startup": "previous"}},
    "etag": "535fb057718ca945d827fc67344097b4",
    "hascolor": false,
    "lastannounced": "2026-11-14T17:13:47Z",
    "lastseen": "2026-11-25T01:47Z",
    "manufacturername": "LEDVANCE",
    "modelid": "PLUG EU EM T",
    "name": "Smart plug 4",
    "state": {"alert": "none", "on": false, "reachable": true},
    "swversion": "03483712",
    "type": "Smart plug",
    "uniqueid": "f0:d1:b8:ff:fe:00:00:01-01"
  },
  "5": {
    "capabilities": {
      "alerts": ["none", "select", "lselect"],
      "color": {"ct": {"max": 454, "min": 250}, "modes": ["ct"]}
    },
    "colorcapabilities": 16,
    "config": {"groups": []},
    "ctmax": 454,
    "ctmin": 250,
    "etag": "6c76eaf86eb3b8dd19583f63416c1a5e",
    "hascolor": true,
    "lastannounced": "2026-11-14T17:20:05Z",
    "lastseen": "2026-11-25T01:46Z",
    "manufacturername": "IKEA of Sweden",
    "modelid": "TRADFRI bulb GU10 WS 400lm",
    "name": "Color temperature light 5",
    "productid": "",
    "state": {
      "alert": "none",
      "bri": 180,
      "colormode": "ct",
      "ct": 370,
      "on": true,
      "reachable": true
    },
    "swversion": "1.0.38",
    "type": "Color temperature light",
    "uniqueid": "00:0b:57:ff:fe:00:00:05-01"
  }
}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| each key | string | A light's id. It stays the same across restarts. On a gateway that ran deCONZ v2 before, it is the id deCONZ v2 gave the light. |
| each value | object | The light, as Get a light returns it. |

**Errors**: only the shared ones.

### Get a light

`GET /api/<apikey>/lights/<id>`

Returns one light: its names, what it can do, its settings and its state.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | number | The light's id, as List lights gives it, or its uniqueid. |

**Example**

The IKEA bulb, a white-spectrum light that is on.

```http
GET /api/<apikey>/lights/5 HTTP/1.1
Host: localhost:8080
```

```json
{
  "capabilities": {
    "alerts": ["none", "select", "lselect"],
    "color": {"ct": {"max": 454, "min": 250}, "modes": ["ct"]}
  },
  "colorcapabilities": 16,
  "config": {"groups": []},
  "ctmax": 454,
  "ctmin": 250,
  "etag": "6c76eaf86eb3b8dd19583f63416c1a5e",
  "hascolor": true,
  "lastannounced": "2026-11-14T17:20:05Z",
  "lastseen": "2026-11-25T01:46Z",
  "manufacturername": "IKEA of Sweden",
  "modelid": "TRADFRI bulb GU10 WS 400lm",
  "name": "Color temperature light 5",
  "productid": "",
  "state": {
    "alert": "none",
    "bri": 180,
    "colormode": "ct",
    "ct": 370,
    "on": true,
    "reachable": true
  },
  "swversion": "1.0.38",
  "type": "Color temperature light",
  "uniqueid": "00:0b:57:ff:fe:00:00:05-01"
}
```

**Fields**

Which fields a light has depends on what it can do: the plug in List lights has no `bri` and no `capabilities.color`.

| Field | Type | Meaning |
| --- | --- | --- |
| `capabilities.alerts` | list | The alert effects the light knows, such as `select`. Missing on a light without `state.alert`. |
| `capabilities.color.ct.min`, `.max` | number | The lowest and highest colour temperature the light takes, in mired. Only on a light with a colour temperature. |
| `capabilities.color.modes` | list | The light's colour modes: `ct`, `hs` and `xy`, those it has. |
| `colorcapabilities` | number | The same modes as a bit mask, as the light reports it. `0` until the light has been read. |
| `config.groups` | list | The ids of the groups the light is in, the All group as `"0"`. Missing on a light that can't be in a group. |
| `config.on.startup` and other `config` fields | any | The light's settings. A startup value of `"previous"` means the light comes back as it was before power was lost. |
| `ctmin`, `ctmax` | number | The same as `capabilities.color.ct.min` and `.max`, as deCONZ v2 also writes them. |
| `etag` | string | 32 hex digits that change whenever the light's values change. |
| `hascolor` | bool | `true` when the light has `state.colormode`. |
| `lastannounced` | string | When the light last joined or was powered on, in UTC to the second: `2026-11-14T17:20:05Z`. `null` if not known. |
| `lastseen` | string | When the gateway last heard from the light, in UTC to the minute: `2026-11-25T01:46Z`. `null` if not known. |
| `manufacturername`, `modelid`, `productid`, `swversion` | string | The light's own names and firmware version. `""` while not known. |
| `name` | string | The light's name. A new light's is `<type> <id>`, such as `Color temperature light 5`. |
| `state.alert` | string | Always `"none"`: an alert is sent, never shown. Missing on a light that has no alert. |
| `state.on`, `state.bri`, `state.ct`, `state.hue`, `state.sat`, `state.effect`, `state.colormode` | bool, number, string | The light's state, as it last reported it. `bri` is 0 to 254, `ct` is in mired, `hue` 0 to 65535, `sat` 0 to 254, `effect` `none` or `colorloop`, `colormode` `ct`, `hs` or `xy`. |
| `state.xy` | list | Only on a colour light: its colour point as `[x, y]`, each 0 to 1. |
| `state.reachable` | bool | `false` when the gateway can't reach the light. |
| `type` | string | The kind of light, such as `Color temperature light` or `Smart plug`. |
| `uniqueid` | string | The light's MAC address and endpoint, the same as its sub-device's in [/devices](devices.md). |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. An id with a leading zero, such as `05`, gives this too. |

### Rename a light

`PUT /api/<apikey>/lights/<id>`

Gives the light a new name. The name is kept in zll.db, where deCONZ v2 reads it too, and the light's `changed` event of `attr` tells it.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The light's id or its `uniqueid`. |
| `name` | string | The new name, at most 32 bytes of UTF-8 once spaces at either end are taken off. An empty name names the light by its id. |

**Example**

```http
PUT /api/<apikey>/lights/8 HTTP/1.1
Host: localhost:8080

{"name": "Desk lamp"}
```

```json
[{"success": {"/lights/8/name": "Desk lamp"}}]
```

The success holds the name as the body gave it, spaces and all. Other keys beside `name` are left alone.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. |
| 200 | 2, `body contains invalid JSON` | The body isn't a JSON object, or has no keys. |
| 200 | 7, `invalid value, <name>, for parameter, /lights/<id>/name` | The name is longer than 32 bytes, or isn't a string. Nothing is changed. |
| 404 | 4, `method, PUT, not available for resource, /lights/<id>` | The body has no `name`. |

### Set a light's state

`PUT /api/<apikey>/lights/<id>/state`

Switches a light, dims it, sets its colour or makes it alert, in one go.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | number | The light's id, in the path, or its uniqueid. |
| `on` | bool | `true` switches the light on, before everything else; a light that can fades in from its lowest brightness when `bri` comes too. `false` switches it off, after everything else, a colour loop stopped first, with the light's own fade where it has one. |
| `bri` | number | Brightness, a whole number from 0 to 255. 0 is sent as 1, and 255 as 254. Ignored when the body has `"on": false` and a `transitiontime`. |
| `bri_inc` | number | A step of the brightness, a whole number from -255 to 255, taken to -254 to 254; 0 stops a move. Not with `bri`, which wins. |
| `wrap` | bool | With `bri_inc`: a step past either end comes round from the other. |
| `xy` | list | The colour as `[x, y]`, each from 0 to 1. Above 0.9961 is taken as 0.9961. |
| `ct` | number | Colour temperature in mired, a whole number from 0 to 65535. It is brought into the light's range, `ctmin` to `ctmax`, and into 153 to 500. |
| `ct_inc` | number | A step of the colour temperature, a whole number from -65535 to 65535, kept within the light's range; 0 stops a move. |
| `hue` | number | Hue, a whole number from 0 to 65535. |
| `sat` | number | Saturation, a whole number from 0 to 255, 255 sent as 254. With `hue`, both go in one command, the hue at a 256th of its precision, as deCONZ v2 sends them. |
| `effect` | string | `colorloop` runs through the hues, `none` stops it. |
| `colorloopspeed` | number | With `effect: colorloop`: seconds for a whole loop, a whole number from 0 to 65535, 0 taken as 1. Without it, 25. The light is sent its lowest eight bits, as deCONZ v2 sends it, so 300 runs as 44. |
| `alert` | string | `select` blinks for 2 seconds, `lselect` for 15, `none` stops; `blink`, `breathe`, `okay`, `channelchange`, `finish` and `stop` are the light's own effects. |
| `transitiontime` | number | How long a change of brightness or colour takes, in tenths of a second, a whole number from 0 to 65535, 65535 sent as 65534. Without it, 4. It has no effect on `on`. |

A number given with a fraction, such as a `bri` of 99.6, is rounded to the nearest whole number, as deCONZ v2 rounds it.

The keys of the body may come in any order. The commands go to the light in a fixed order, and the answer follows that order:

![Three rows. On top, the body of a PUT to light 7 as the client wrote it: alert select, ct 300, on true, xy 0.6 and 0.35, bri 200. In the middle, seven commands in a fixed order, left to right: on when true, bri or bri_inc, effect none, one colour of xy, ct, ct_inc or hue and sat, effect colorloop, alert, and off, with a colour loop stopped first. Each key of the body sits over its command. ct sits over the colour too, dashed and not sent, because xy wins. At the bottom, the answer has a success for on, bri, xy and alert, in the order of the commands.](../images/api-lights-commands.png)

One colour is set at a time: `xy` before `ct`, before `ct_inc`, before `hue` and `sat`. A colour, and `effect`, is refused while the light is off, unless the body also has `"on": true` or the light's `config.color.execute_if_off` is `true`.

A `ct` is brought into the light's range once the gateway knows it, and always into the range of the command, 153 to 500 mired:

![A mired scale from 0 to 700, kelvin under it, warmer to the right, with the ct command's range of 153 to 500 shaded behind two lights. For the IKEA bulb, whose range is 250 to 454, a ct of 100 is sent as 250 and one of 600 as 454. For a light whose range isn't known yet, 100 is sent as 153 and 600 as 500: only the command's range applies.](../images/api-lights-ct.png)

**A window covering** (`type` "Window covering device" or "Window covering controller") takes other keys, each only when it has the state item named:

| Name | Type | Meaning |
| --- | --- | --- |
| `open` | bool | `true` opens all the way, `false` closes. Needs `state.open`. |
| `on` | bool | The same as `open` the other way round: `true` closes. Needs `state.on`. |
| `stop` | bool | Stops where it is. Needs `state.open`. |
| `lift` | number or string | Percent closed, 0 to 100, or `"stop"`. Needs `state.lift`. |
| `lift_inc` | number | Only 0, a stop. Needs `state.lift`. |
| `bri`, `bri_inc` | number or string | `bri` a lift of `bri × 100 / 254`, or `"stop"`; `bri_inc` only 0. Need `state.bri`. |
| `tilt` | number | Percent tilted, 0 to 100. Needs `state.tilt`. |
| `sat` | number | A tilt of `sat × 100 / 254`. Needs `state.sat`. |
| `alert` | string | `select` or `none`. Needs `state.alert`. |

One of `stop`, `lift` and `open` is carried out, in that order; `tilt` and `alert` beside it. The answer's success is at the key carried out, such as `/lights/<id>/state/lift` for a `bri`. Any key the covering can't take, or a value out of range, gives its error at `/lights/<id>/state` with status 400, and nothing is sent. The position in `state.lift` follows the covering's own reports. A covering is sent the lift as asked, so a model that counts its lift the other way round moves to the wrong position, and one without the Window Covering cluster, such as Aqara's curtain motors, isn't moved at all.

**A warning device** (`type` "Warning device") takes `alert`: `select` warns for a second, `lselect` and `blink` for `ontime` seconds, 300 without it, `none` stops; `all` as `select`, or for `ontime`. `ontime` without `alert` is error 5, any other key error 6, with status 400.

A key works only on a light that can do it: `bri` and `bri_inc` on a light with `state.bri`, `xy` on one with `state.x`, `hue` and `sat` on one with both, `ct` on one with `state.ct`, `effect` on one with `state.effect`, `alert` on one with `state.alert`. Any other key gets error 6.

**Example**

Make sure the bulb is on, and bring it to full brightness over two seconds:

```http
PUT /api/<apikey>/lights/5/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 46

{"transitiontime": 20, "bri": 255, "on": true}
```

```json
[{"success": {"/lights/5/state/on": true}}, {"success": {"/lights/5/state/bri": 254}}]
```

Give a colour light a colour, and make it blink:

```http
PUT /api/<apikey>/lights/7/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 38

{"xy": [0.6, 0.35], "alert": "select"}
```

```json
[{"success": {"/lights/7/state/xy": [0.6, 0.35]}}, {"success": {"/lights/7/state/alert": "select"}}]
```

A key the light can't take gets its error, and the other keys are still carried out:

```http
PUT /api/<apikey>/lights/5/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 31

{"on": true, "xy": [0.6, 0.35]}
```

```json
[{"error": {"address": "/lights/5/state/xy", "description": "parameter, xy, not available", "type": 6}}, {"success": {"/lights/5/state/on": true}}]
```

**Fields**

The answer is a list of entries, in this order:

1. The errors of refused keys, in the keys' alphabetical order.
2. Error 5, if it comes.
3. One entry per key that is carried out, in the order it goes to the light: `on` when it is `true`, `bri` or `bri_inc`, `effect` when it is `none`, the colour, `effect` when it is `colorloop`, `alert`, then `on` when it is `false`.

`transitiontime`, `wrap` and `colorloopspeed` get no entry, and neither does an ignored `bri`. A success gives the value that was sent, such as 254 for a `bri` of 255; `bri_inc` and `ct_inc` give the brightness or colour temperature they lead to, at `/state/bri` and `/state/ct`. A success means the gateway has taken the commands, not that the light has carried them out yet. [Lifecycle](#lifecycle) shows what follows.

**Errors**

An error with status 200 is an entry of the answer's list. Its address is its key's, such as `/lights/5/state/bri`, or `/lights/5/state` when it is about the whole body.

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object, or it has no keys. |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. The address is the light's, `/lights/<id>`. |
| 200 | 202, `resource, /lights/<id>/state, is not modifiable. Device is not reachable.` | The light isn't reachable. This is the whole answer, and nothing is sent. |
| 200 | 6, `parameter, <key>, not available` | The light can't do the key, or it is none of the keys above. |
| 200 | 7, `invalid value, <value>, for parameter, <key>` | The value has the wrong type or is out of range, such as `"on": "yes"`, `"bri": 300` or `"xy": [1.2, 0.3]`. |
| 200 | 8, `parameter, colormode, is not modifiable.` | The body sets `colormode` on a light that has one. On any other light, `colormode` gives error 6. |
| 200 | 8, `parameter, <key>, is not modifiable. Colorloop is active.` | A colour while the light's colour loop runs, unless the same body has `"effect": "none"`. |
| 200 | 5, `missing parameter to set light state` | The body has no key the light can do, such as a body of only `transitiontime`. |
| 200 | 5, `missing parameter, bri_inc, for parameter, wrap` | `wrap` without `bri_inc`. `colorloopspeed` without `"effect": "colorloop"` gets the same, of `effect`. The other keys are still carried out. |
| 200 | 201, `parameter, <key>, is not modifiable. Device is set to off.` | `bri`, `bri_inc`, a colour or `effect` while the light is off, without `"on": true` in the same body, unless its `config.bri.execute_if_off` or `config.color.execute_if_off` is `true`. It comes in the key's place among the successes. |
| 200 | 901, `Internal error, 951` | Of the whole body, the gateway couldn't take the commands just now: it comes in the place of every success, and nothing is sent. Ask again. Of one key, the light can't do it, such as `effect` on a light without a colour loop: it comes in that key's place, and the other keys are still carried out. |

### Configure a light

`PUT /api/<apikey>/lights/<id>/config`

Sets the light's configuration: how it starts after power returns, whether it takes a brightness or a colour while off, and its limits. Each key is one of the light's `config` items, so a light has the keys its DDF gives it. An item the DDF writes to the light changes in `config` once the light reports the new value back; any other is kept as asked at once.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `bri` | object | `execute_if_off` and `couple_ct`, bools; `min`, `max`, a brightness, 254 at most; `on_level` and `startup`, a brightness, 254 at most, or `"previous"`; `onoff_transitiontime`, tenths of a second. |
| `color` | object | `execute_if_off`, a bool; `ct.startup`, mired, taken into the light's range, or `"previous"`; `xy.startup`, `[x, y]` or `"previous"`; `gradient.reversed`, a bool, and `gradient.pixel_count`, a number. |
| `on` | object | `startup`: `true`, `false` or `"previous"`. |
| `locked`, `reversed` | bool | |
| `speed` | number | |

**Example**

Let the light take a colour while it is off, as HomeKit's Adaptive Lighting asks:

```http
PUT /api/<apikey>/lights/8/config HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 35

{"color": {"execute_if_off": true}}
```

```json
[{"success": {"/lights/8/config/color/execute_if_off": true}}]
```

Each key is answered at its own address, in the order of the keys' names, with the value set: a brightness above 254 as 254, a startup colour temperature as taken into the light's range, a startup `xy` to four decimals.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object, or has no keys. |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. |
| 404 | 3, `resource, /lights/<id>/config, is not modifyable. Device is not managed through DDF.` | The light has no DDF. |
| 200 | 202, `resource, /lights/<id>/config, is not modifiable. Device is not reachable.` | The light isn't reachable. This is the whole answer. |
| 200 | 6, `parameter, <key>, not available` | The light has no such item, or the key is none of the above. |
| 200 | 7, `invalid value, <value>, for parameter, <key>` | The value has the wrong type or is out of range, or the light's DDF refuses it. A key just below `color` is named `color/<key>`. |
| 200 | 8, `parameter, groups, is not modifiable.` | `groups`, followed by its success, as deCONZ v2 answers it. |
| 200 | 8, `parameter, <key>, not modifiable` | An item whose value comes from the light and that its DDF doesn't write. |
| 200 | 901, `Internal error, 951` | The gateway couldn't take the request just now. Ask again. |
| 200 | 608, `Could not set attribute` | The light's DDF refused the write. |

## Lifecycle

The answer to Set a light's state comes before the light has done anything. A client learns that the light has carried out the commands from the light's `changed` event. Until then, GET shows what the light said last:

![A sequence between a client, the gateway and bulb 5. The PUT of bri 254 is answered at once with its success, which is highlighted: the commands are taken, not yet done. The gateway sends the bulb Move to Level and gets its APS confirm. A GET in the meantime still shows bri 180, what the light said last. Then the bulb reports level 254, and the gateway sends the client a changed event with the whole state of the light, highlighted too.](../images/api-lights-change.png)

After the answer, the gateway follows the change until the light says it is at its values. If a report is lost, it reads the value back, and if the light missed the command, it sends it again. The states below have the names that GET of a request on `/devices` gives them:

![A state machine. The commands are queued, then sending, and once the frame is confirmed the change is verifying, where the value is waited for. When the light is heard at its value, the change is finished, the highlighted result. A send that fails, or gets no confirm within 20 seconds, is queued again. If the light isn't heard at its value within 5 seconds, the value is queued for a read and read back. If the light is still not at its value 5 seconds after the read, the commands are sent again. A refusal ends the change at once, and 180 seconds after its start it has failed. Under the machine, GET shows bri 180 until the light says 254.](../images/api-lights-statechange.png)

A later PUT that sets the same state replaces a change still open. A change that ends refused or failed sends no event of its own, and GET keeps what the light said last.

With a `transitiontime`, the light moves to its value gradually, and GET follows its reports on the way. The gateway waits 5 seconds for the value, or the transition and 1 second more when that is longer, so a slow transition isn't read back or sent again halfway:

![Two charts of brightness over 10 seconds, after a PUT of bri 254 from 180 that is answered at once with 254. With a transitiontime of 20, the light's own level ramps up in 2 seconds. The bri that GET gives steps up with each report, to 254 after 2.4 seconds, and the change finishes there, though the gateway would have waited 5 seconds. With a transitiontime of 80, the level ramps up for 8 seconds, and GET's bri climbs in four reports. Here the gateway would have waited 9 seconds, the transition and 1 second more, before it read the value back.](../images/api-lights-transition.png)

## Errors

Errors come as a list:

```json
[{"error": {"address": "/lights/9", "description": "resource, /lights/9, not available", "type": 3}}]
```

`address` is the path the error is about. `type` is deCONZ v2's error number. Set a light's state can give several errors in one answer, beside its successes.

Besides a call's own errors:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The API key isn't known. |
| 404 | 3, `resource, <path>, not available` | A GET of a path `/lights` doesn't have or doesn't read, such as `/lights/new` or `/lights/5/state`. |
| 404 | 4, `method, <method>, not available for resource, <path>` | Any other method on a path `/lights` doesn't have, or a method a path doesn't take, such as `PUT /lights`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [/devices](devices.md): each light as a sub-device of its device.
- [/config](config.md): open the network so a new light can join.
- [REST API overview](../rest-api.md): what is served of deCONZ v2's API.
- [rest](../modules/rest.md): how the server answers these calls.
