# /lights

## Overview

`/lights` lists the gateway's lights by their ids and shows each one. A client can also rename a light, switch it, dim it, set its colour and make it blink. Every path starts with `/api/<apikey>`. These are the paths, each with its methods:

![A tree of four paths rooted at /api/<apikey>/lights, each with its methods beside it. GET on /lights returns every light by its id. On /lights/<id>, GET returns one light and PUT renames it. PUT on /lights/<id>/state switches, dims, sets the colour or alerts. PUT on /lights/<id>/config sets how the light starts and whether it takes a change while off. All four paths are deCONZ v2's.](../images/api-lights-paths.png)

The calls answer as deCONZ v2 does. Searching for a light and deleting one aren't served ([coverage](../rest-api.md)).

## Calls

### List lights

`GET /api/<apikey>/lights`

Returns every light, by its id.

**Parameters**: none besides the API key.

**Example**

A gateway with two lights: light 4, the LEDVANCE plug from [/devices](devices.md), and light 5, an IKEA white-spectrum bulb.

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
| each value | object | The light, as [Get a light](#get-a-light) returns it. |

**Errors**: only [the shared ones](#errors).

### Get a light

`GET /api/<apikey>/lights/<id>`

Returns one light: its names, what it can do, its settings and its state.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The light's id, as [List lights](#list-lights) gives it, or its `uniqueid`. |

**Example**

Light 5, the IKEA bulb, while it is on:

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

Which fields a light has depends on what it can do. The plug, light 4, has no `bri` and no `capabilities.color`. Each `state` field is what the light last reported.

| Field | Type | Meaning |
| --- | --- | --- |
| `capabilities.alerts` | list | The alert effects the light knows, such as `select`. Missing on a light without `state.alert`. |
| `capabilities.color.ct.min`, `.max` | number | The lowest and highest colour temperature the light takes, in mired. Only on a light with a colour temperature. |
| `capabilities.color.modes` | list | The light's colour modes: `ct`, `hs` and `xy`, those it has. |
| `colorcapabilities` | number | The same modes as a bit mask, as the light reports it. `0` until the light has been read. |
| `config.groups` | list | The ids of the groups the light is in, the All group as `"0"`. Missing on a light that can't be in a group. |
| `config.on.startup` and other `config` fields | any | The light's settings. A startup value of `"previous"` means the light comes back as it was before power was lost. |
| `ctmin`, `ctmax` | number | The same as `capabilities.color.ct.min` and `.max`. |
| `etag` | string | 32 hex digits that change whenever the light's values change. |
| `hascolor` | bool | `true` when the light has `state.colormode`. |
| `lastannounced` | string | When the light last joined or was powered on, in UTC to the second: `2026-11-14T17:20:05Z`. `null` if not known. |
| `lastseen` | string | When the gateway last heard from the light, in UTC to the minute: `2026-11-25T01:46Z`. `null` if not known. |
| `manufacturername`, `modelid`, `productid`, `swversion` | string | The light's own names and firmware version. `""` while not known. |
| `name` | string | The light's name. A new light's is `<type> <id>`, such as `Color temperature light 5`. |
| `state.alert` | string | Always `"none"`: an alert is sent, never shown. Missing on a light that has no alert. |
| `state.on` | bool | Whether the light is on. |
| `state.bri` | number | Brightness, 0 to 254. |
| `state.ct` | number | Colour temperature, in mired. |
| `state.hue` | number | Hue, 0 to 65535. |
| `state.sat` | number | Saturation, 0 to 254. |
| `state.xy` | list | Only on a colour light: its colour point as `[x, y]`, each 0 to 1. |
| `state.effect` | string | `none` or `colorloop`. |
| `state.colormode` | string | The colour last set: `ct`, `hs` or `xy`. |
| `state.reachable` | bool | `false` when the gateway can't reach the light. |
| `type` | string | The kind of light, such as `Color temperature light` or `Smart plug`. |
| `uniqueid` | string | The light's MAC address and endpoint, the same as its sub-device's in [/devices](devices.md). |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. An id with a leading zero, such as `05`, gives this too. |

### Rename a light

`PUT /api/<apikey>/lights/<id>`

Gives the light a new name. A new name comes as a `changed` event of the light's `attr` ([Events](#events)).

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The light's id, as [List lights](#list-lights) gives it, or its `uniqueid`. |
| `name` | string | The new name, at most 32 bytes of UTF-8 once spaces at either end are taken off. An empty name names the light by its id. |

**Example**

```http
PUT /api/<apikey>/lights/5 HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 21

{"name": "Desk lamp"}
```

```json
[{"success": {"/lights/5/name": "Desk lamp"}}]
```

The success holds the name as the body gave it, spaces and all. Any other key of the body is ignored.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. |
| 200 | 2, `body contains invalid JSON` | The body isn't a JSON object, or has no keys. |
| 200 | 7, `invalid value, <name>, for parameter, /lights/<id>/name` | The name is longer than 32 bytes, or isn't a string. Nothing is changed. |
| 404 | 4, `method, PUT, not available for resource, /lights/<id>` | The body has no `name`. |

### Set a light's state

`PUT /api/<apikey>/lights/<id>/state`

Switches a light, dims it, sets its colour or makes it alert, all in one body. A window covering and a warning device are lights too, and take keys of their own: see [A window covering](#a-window-covering) and [A warning device](#a-warning-device).

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The light's id, as [List lights](#list-lights) gives it, or its `uniqueid`. |
| `on` | bool | `true` switches the light on. When the body also has `bri`, a light that can fade fades in from its lowest brightness. `false` switches the light off: a running colour loop is stopped first, and a light with a fade of its own fades out. |
| `bri` | number | Brightness, a whole number from 0 to 255. 0 is sent as 1, and 255 as 254. It is ignored when the light is on and the body has `"on": false` and a `transitiontime`. |
| `bri_inc` | number | A step of the brightness, a whole number from -255 to 255, taken to -254 to 254. 0 stops a move. When the body also has `bri`, `bri` wins. |
| `wrap` | bool | With `bri_inc`: a step past either end comes round from the other. |
| `xy` | list | The colour as `[x, y]`, each from 0 to 1. A value above 0.9961 is taken as 0.9961. |
| `ct` | number | Colour temperature in mired, a whole number from 0 to 65535. It is brought into the light's range and into 153 to 500, as the figure below shows. |
| `ct_inc` | number | A step of the colour temperature, a whole number from -65535 to 65535, kept within the light's range. 0 stops a move. |
| `hue` | number | Hue, a whole number from 0 to 65535. |
| `sat` | number | Saturation, a whole number from 0 to 255, 255 sent as 254. With `hue`, both go in one ZCL command, the hue at a 256th of its precision. |
| `effect` | string | `colorloop` runs through the hues, and `none` stops it. Any other value, such as the effects of Philips and Müller lights, gets error 7. |
| `colorloopspeed` | number | With `"effect": "colorloop"`: the seconds for a whole loop, a whole number from 0 to 65535, 0 taken as 1. Without it, 25. The light is sent only the lowest eight bits, so 300 runs as 44. |
| `alert` | string | `select` blinks for 2 seconds, `lselect` for 15, and `none` stops. `blink`, `breathe`, `okay`, `channelchange`, `finish` and `stop` are the light's own effects. |
| `transitiontime` | number | How long a change of brightness or colour takes, in tenths of a second, a whole number from 0 to 65535, 65535 sent as 65534. Without it, 4. It has no effect on `on`. |

A number given with a fraction, such as a `bri` of 99.6, is rounded to the nearest whole number.

A key works only on a light that can do it: `bri` and `bri_inc` on a light with `state.bri`, `xy` on one with `state.xy`, `hue` and `sat` on one with both, `ct` on one with `state.ct`, `effect` on one with `state.effect`, and `alert` on one with `state.alert`. Any other key gets error 6, and so do `gradient`, `music_sync`, `ontime` and a fan's `speed`.

The keys of the body may come in any order. The light is sent its ZCL commands in a fixed order, and the answer follows that order:

![Three rows. On top, the body of a PUT to a colour light as the client wrote it: alert select, ct 300, on true, xy 0.6 and 0.35, bri 200. In the middle, the seven commands of one PUT in their fixed order, left to right: on when true, bri or bri_inc, effect none, one colour of xy, ct, ct_inc or hue and sat, effect colorloop, alert, and off, with a colour loop stopped first. Each key of the body sits over its command. ct sits over the colour too, dashed and not sent, because xy wins. At the bottom, the answer has a success for on, bri, xy and alert, in the order of the commands.](../images/api-lights-commands.png)

One colour is set at a time: `xy` wins over `ct`, `ct` over `ct_inc`, and `ct_inc` over `hue` and `sat`.

A `ct` is brought into the light's range once the gateway knows it, and always into the range of the ZCL command, 153 to 500 mired:

![A mired scale from 0 to 700, kelvin under it, warmer to the right, with the ct command's range of 153 to 500 shaded behind two lights. For the IKEA bulb, whose range is 250 to 454, a ct of 100 is sent as 250 and one of 600 as 454. For a light whose range isn't known yet, 100 is sent as 153 and 600 as 500: only the command's range applies.](../images/api-lights-ct.png)

**Example**

Switch the bulb on, if it is off, and bring it to full brightness over two seconds:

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

Give the bulb a warmer white, and make it blink:

```http
PUT /api/<apikey>/lights/5/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 30

{"ct": 300, "alert": "select"}
```

```json
[{"success": {"/lights/5/state/ct": 300}}, {"success": {"/lights/5/state/alert": "select"}}]
```

The bulb has no `xy`, so that key gets its error, and the other key is still carried out:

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

The answer is a list. Errors 6 and 7, and the error 8 of `colormode`, come first, in the keys' alphabetical order. Error 5 comes next, if it comes. Then each command has one entry, in the order the figure above shows: its success, or the error that takes its place.

`transitiontime`, `wrap` and `colorloopspeed` get no entry, and neither does an ignored `bri`. A success gives the value that was sent, such as 254 for a `bri` of 255. `bri_inc` and `ct_inc` give the brightness or colour temperature they lead to, at `/state/bri` and `/state/ct`. A success means the gateway has taken the commands, not that the light has carried them out yet: [Lifecycle of a state change](#lifecycle-of-a-state-change) shows what follows.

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
| 200 | 8, `parameter, <key>, is not modifiable. Colorloop is active.` | The body sets a colour while the light's colour loop runs, without `"effect": "none"`. |
| 200 | 5, `missing parameter to set light state` | The body has no key the light can do, such as a body of only `transitiontime`. |
| 200 | 5, `missing parameter, bri_inc, for parameter, wrap` | The body has `wrap` without `bri_inc`. The other keys are still carried out. |
| 200 | 5, `missing parameter, effect, for parameter, colorloopspeed` | The body has `colorloopspeed` without `"effect": "colorloop"`. The other keys are still carried out. |
| 200 | 201, `parameter, <key>, is not modifiable. Device is set to off.` | The body sets `bri`, `bri_inc`, a colour or `effect` while the light is off, without `"on": true`. `bri` and `bri_inc` are taken all the same when the light's `config.bri.execute_if_off` is `true`, and a colour and `effect` when its `config.color.execute_if_off` is. The error takes the key's place among the successes. |
| 200 | 901, `Internal error, 951` | The gateway couldn't take the commands just now. The error takes the place of every success, at each one's address, and nothing is sent. Ask again. |
| 200 | 901, `Internal error, 951` | The body has `effect`, and the light reports a colour loop without the enhanced hue it needs. The error takes the key's place, and the other keys are still carried out. |

#### A window covering

A light of `type` "Window covering device" or "Window covering controller" takes these keys, each only when it has the `state` field named:

| Name | Type | Meaning |
| --- | --- | --- |
| `open` | bool | `true` opens all the way, and `false` closes. Needs `state.open`. |
| `on` | bool | The same as `open`, the other way round: `true` closes. Needs `state.on`. |
| `stop` | bool | Stops where it is. Needs `state.open`. |
| `lift` | number or string | Percent closed, 0 to 100, or `"stop"`. Needs `state.lift`. |
| `lift_inc` | number | Only 0, which stops. Needs `state.lift`. |
| `bri` | number or string | A lift of `bri × 100 / 254`, or `"stop"`. Needs `state.bri`. |
| `bri_inc` | number | Only 0, which stops. Needs `state.bri`. |
| `tilt` | number | Percent tilted, 0 to 100. Needs `state.tilt`. |
| `sat` | number | A tilt of `sat × 100 / 254`. Needs `state.sat`. |
| `alert` | string | `select` or `none`. Needs `state.alert`. |

Only one of `stop`, `lift` and `open` is carried out: `stop` wins over `lift`, and `lift` over `open`. `tilt` and `alert` are carried out beside it. The success is at the key carried out, so a `bri` is answered at `/lights/<id>/state/lift`. `state.lift` follows the covering's own reports.

Close a roller blind, light 3, to 40 percent:

```http
PUT /api/<apikey>/lights/3/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 12

{"lift": 40}
```

```json
[{"success": {"/lights/3/state/lift": 40}}]
```

Any key the covering can't take, and any value out of range, gives its error at `/lights/<id>/state` with status 400, such as error 7 for a `lift_inc` other than 0 or error 6 for `speed`. Then nothing is sent.

#### A warning device

A light of `type` "Warning device" takes two keys:

| Name | Type | Meaning |
| --- | --- | --- |
| `alert` | string | `select` warns for one second. `lselect` and `blink` warn for `ontime` seconds, or 300 without it. `all` warns for `ontime` seconds, or one second without it. `none` stops the warning. |
| `ontime` | number | The seconds a warning lasts, a whole number from 0 to 65534. 0 counts as no `ontime`. |

Sound a siren, light 6, for 20 seconds:

```http
PUT /api/<apikey>/lights/6/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 34

{"alert": "lselect", "ontime": 20}
```

```json
[{"success": {"/lights/6/state/alert": "lselect"}}]
```

These errors come with status 400, and then nothing is sent: error 5 for `ontime` without `alert`, or for an `ontime` of 0 alone; error 6 for any other key; error 7 for a value of `alert` or `ontime` it doesn't take.

### Configure a light

`PUT /api/<apikey>/lights/<id>/config`

Sets the light's settings: how it starts when power returns, whether it takes a brightness or a colour while it is off, and its brightness limits. A light has only the settings its device description file (DDF) gives it.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The light's id, as [List lights](#list-lights) gives it, or its `uniqueid`. |
| `bri.execute_if_off` | bool | `true` lets the light take a brightness while it is off. |
| `bri.couple_ct` | bool | `true` couples the colour temperature to the brightness. |
| `bri.min`, `bri.max` | number | The lowest and highest brightness, 0 to 255, 255 set as 254. |
| `bri.on_level`, `bri.startup` | number or string | The brightness when switched on, and after power returns: 0 to 255, 255 set as 254, or `"previous"`. |
| `bri.onoff_transitiontime` | number | How long switching on or off takes, in tenths of a second. |
| `color.execute_if_off` | bool | `true` lets the light take a colour or an effect while it is off. |
| `color.ct.startup` | number or string | The colour temperature after power returns, in mired, brought into the light's range, or `"previous"`. |
| `color.xy.startup` | list or string | The colour after power returns, as `[x, y]`, or `"previous"`. |
| `color.gradient.reversed` | bool | `true` reverses a gradient light's direction. |
| `color.gradient.pixel_count` | number | The number of pixels of a gradient light. |
| `on.startup` | bool or string | Whether the light is on after power returns: `true`, `false` or `"previous"`. |
| `locked`, `reversed`, `speed` | bool, bool, number | Settings of a few devices, which mean what the device's DDF says. `speed` here is a setting, not a fan's state. |

**Example**

Let the plug, light 4, come back on when power returns:

```http
PUT /api/<apikey>/lights/4/config HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 25

{"on": {"startup": true}}
```

```json
[{"success": {"/lights/4/config/on/startup": true}}]
```

Each key is answered at its own address, in the order of the keys' names, with the value set: a brightness of 255 as 254, a startup colour temperature as brought into the light's range, and a startup `xy` to four decimals. A setting that the light itself keeps shows in `config` once the light reports it back. A setting that only the gateway keeps shows at once.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object, or has no keys. |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. |
| 404 | 3, `resource, /lights/<id>/config, is not modifyable. Device is not managed through DDF.` | The light has no DDF. |
| 200 | 202, `resource, /lights/<id>/config, is not modifiable. Device is not reachable.` | The light isn't reachable. This is the whole answer. |
| 200 | 6, `parameter, <key>, not available` | The light has no such setting, or the key is none of the above. |
| 200 | 7, `invalid value, <value>, for parameter, <key>` | The value has the wrong type or is out of range, or the light's DDF refuses it. A key just below `color` is named `color/<key>`. |
| 200 | 8, `parameter, groups, is not modifiable.` | The body has `groups`. The error is followed by a success for it. |
| 200 | 8, `parameter, <key>, not modifiable` | The setting's value comes from the light, and the light's DDF doesn't write it. |
| 200 | 901, `Internal error, 951` | The gateway couldn't take the settings just now. Ask again. |
| 200 | 608, `Could not set attribute` | The light's DDF has no write that the gateway can send for the setting. |

## Events

On the event stream, a light's `changed` event carries one of its objects whole: its `state`, its `config` or its `attr`, each in an event of its own. It comes when that object differs from the one last sent, so a PUT that changes nothing gives no event. Light 5's state, once it reports a brightness of 254:

```json
{"e": "changed", "id": "5", "r": "lights", "state": {"alert": "none", "bri": 254, "colormode": "ct", "ct": 370, "on": true, "reachable": true}, "t": "event", "uniqueid": "00:0b:57:ff:fe:00:00:05-01"}
```

A rename comes as the `attr` event, with the new name among the light's attributes. A light that joins comes as an `added` event, the whole light under `light`.

## Lifecycle of a state change

The answer to [Set a light's state](#set-a-lights-state) comes before the light has done anything. Until the light reports its new values, GET shows what it said last. Then the light's `changed` event tells its new state:

![A sequence between a client, the gateway and bulb 5. The PUT of bri 254 is answered at once with its success, which is highlighted: the commands are taken, not yet done. The gateway sends the bulb Move to Level. A GET in the meantime still shows bri 180, what the light said last. Then the bulb reports level 254, and the gateway sends the client a changed event with the whole state of the light, highlighted too.](../images/api-lights-change.png)

The gateway follows the change for up to 180 seconds. When a report or a command is lost, it reads the value back or sends the command again. A change that the light refuses, or that isn't done by then, ends without an event, and GET keeps what the light said last. A later PUT that sets the same state replaces a change still open.

With a `transitiontime`, the light moves to its value gradually. GET follows its reports on the way, and each report that changes the state comes as a `changed` event:

![Two charts of brightness over 10 seconds, after a PUT of bri 254 from 180 that is answered at once with 254. With a transitiontime of 20, the light's own level ramps up in 2 seconds, and the bri that GET gives steps up with each of two reports, to 254 after 2.4 seconds. With a transitiontime of 80, the level ramps up for 8 seconds, and GET's bri climbs in four reports. Each report comes as a changed event.](../images/api-lights-transition.png)

## Errors

Errors come as a list:

```json
[{"error": {"address": "/lights/9", "description": "resource, /lights/9, not available", "type": 3}}]
```

`address` is the path the error is about. `type` is deCONZ v2's error number. A PUT can give several errors in one answer, beside its successes.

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
