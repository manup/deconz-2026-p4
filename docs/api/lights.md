# /lights

## Overview

`/lights` lists the gateway's lights by their ids and shows each one. A client can also switch a light, dim it and set its colour temperature. Every path starts with `/api/<apikey>`.

![A tree of three paths rooted at /api/<apikey>/lights, each with its method beside it. GET on /lights returns every light by its id. GET on /lights/<id> returns one light. PUT on /lights/<id>/state switches, dims or sets the colour temperature. All three paths are legacy deCONZ's.](../images/api-lights-paths.png)

The three calls answer as legacy deCONZ does; of a light's state, `on`, `bri`, `ct` and `transitiontime` are set. Its other `/lights` calls, such as renaming or deleting a light, aren't served ([coverage](../rest-api.md)).

## Calls

### List lights

`GET /api/<apikey>/lights`

Returns every light, by its id.

**Origin**: legacy

**Parameters**: none besides the key.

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
| each key | string | A light's id. It stays the same across restarts. On a gateway that ran legacy deCONZ before, it is the id legacy gave the light. |
| each value | object | The light, as Get a light returns it. |

**Errors**: only the shared ones.

### Get a light

`GET /api/<apikey>/lights/<id>`

Returns one light: its names, what it can do, its settings and its state.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | number | The light's id, as List lights gives it. |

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
| `config.groups` | list | Always `[]`; legacy deCONZ lists the light's group ids here. Missing on a light that can't be in a group. |
| `config.on.startup` and other `config` fields | any | The light's settings. A startup value of `"previous"` means the light comes back as it was before power was lost. |
| `ctmin`, `ctmax` | number | The same as `capabilities.color.ct.min` and `.max`, as legacy deCONZ also writes them. |
| `etag` | string | 32 hex digits that change whenever the light's values change. |
| `hascolor` | bool | `true` when the light has `state.colormode`. |
| `lastannounced` | string | When the light last joined or was powered on, in UTC to the second: `2026-11-14T17:20:05Z`. `null` if not known. |
| `lastseen` | string | When the gateway last heard from the light, in UTC to the minute: `2026-11-25T01:46Z`. `null` if not known. |
| `manufacturername`, `modelid`, `productid`, `swversion` | string | The light's own names and firmware version. `""` while not known. |
| `name` | string | The light's name. A new light's is `<type> <id>`, such as `Color temperature light 5`. |
| `state.alert` | string | Always `"none"`. Missing on a light that has no alert. |
| `state.on`, `state.bri`, `state.ct`, `state.colormode` | bool, number, string | The light's state, as it last reported it. `bri` is 0 to 254, `ct` is in mired. |
| `state.xy` | list | Only on a colour light: its colour point as `[x, y]`, each 0 to 1. |
| `state.reachable` | bool | `false` when the gateway can't reach the light. |
| `type` | string | The kind of light, such as `Color temperature light` or `Smart plug`. |
| `uniqueid` | string | The light's MAC address and endpoint, the same as its sub-device's in [/devices](devices.md). |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /lights/<id>, not available` | No light has this id. An id with a leading zero, such as `05`, gives this too. |

### Set a light's state

`PUT /api/<apikey>/lights/<id>/state`

Switches a light, dims it or sets its colour temperature, in one go.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | number | The light's id, in the path. |
| `on` | bool | `true` switches the light on, before `bri` and `ct`. `false` switches it off, after them. |
| `bri` | number | Brightness, a whole number from 0 to 255. 0 is sent as 1, and 255 as 254. Refused while the light is off, unless the body also has `"on": true` (error 201). Ignored when the body has `"on": false` and a `transitiontime`. |
| `ct` | number | Colour temperature in mired, a whole number from 0 to 65535. It is brought into the light's range, `ctmin` to `ctmax`, and into 153 to 500. |
| `transitiontime` | number | How long `bri` and `ct` take, in tenths of a second, a whole number from 0 to 65535. Without it, 4. It has no effect on `on`. |

A key works only on a light that can do it: `bri` on a light with `state.bri`, `ct` on one with `state.ct`. Any other key, such as `xy` or `alert`, gets error 6.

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

Then switch it off:

```http
PUT /api/<apikey>/lights/5/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 13

{"on": false}
```

```json
[{"success": {"/lights/5/state/on": false}}]
```

A key the light can't take gets its error, and the other keys are still carried out:

```http
PUT /api/<apikey>/lights/5/state HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 31

{"on": true, "alert": "select"}
```

```json
[{"error": {"address": "/lights/5/state/alert", "description": "parameter, alert, not available", "type": 6}}, {"success": {"/lights/5/state/on": true}}]
```

**Fields**

The answer is a list of entries, in this order:

1. The errors of refused keys, in the keys' alphabetical order.
2. Error 5, if it comes.
3. One entry per key that is carried out, in the order it goes to the light: `on` when it is `true`, then `bri`, then `ct`, then `on` when it is `false`.

`transitiontime` gets no entry, and neither does an ignored `bri`. A success gives the value that was sent, such as 254 for a `bri` of 255. It means the gateway has taken the commands, not that the light has carried them out yet.

**Errors**

An error with status 200 is an entry of the answer's list. Its address is its key's, such as `/lights/5/state/bri`, or `/lights/5/state` when it is about the whole body.

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object, or it has no keys. |
| 404 | 3, `resource, /lights/<id>/state, not available` | No light has this id. |
| 200 | 202, `resource, /lights/<id>/state, is not modifiable. Device is not reachable.` | The light isn't reachable. This is the whole answer, and nothing is sent. |
| 200 | 6, `parameter, <key>, not available` | The light can't do the key: any key but the four above, or `bri` or `ct` on a light that has no such state, such as `bri` on a plug. |
| 200 | 7, `invalid value, <value>, for parameter, <key>` | The value has the wrong type or is out of range, such as `"on": "yes"` or `"bri": 300`. |
| 200 | 8, `parameter, colormode, is not modifiable.` | The body sets `colormode` on a light that has one. On any other light, `colormode` gives error 6. |
| 200 | 5, `missing parameter to set light state` | The body has no `on`, `bri` or `ct` that the light can do, such as a body of only `transitiontime`. |
| 200 | 201, `parameter, bri, is not modifiable. Device is set to off.` | `bri` while the light is off, without `"on": true` in the same body, unless the light's `config.bri.execute_if_off` is `true`. It comes in `bri`'s place among the successes. |
| 200 | 901, `Internal error, 951` | The gateway couldn't take the commands just now. It comes in the place of every success, and nothing is sent. Ask again. |

## Errors

Errors come as a list:

```json
[{"error": {"address": "/lights/9", "description": "resource, /lights/9, not available", "type": 3}}]
```

`address` is the path the error is about. `type` is legacy deCONZ's error number. Set a light's state can give several errors in one answer, beside its successes.

Besides a call's own errors:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The key isn't known. |
| 404 | 3, `resource, <path>, not available` | A GET of a path `/lights` doesn't have, such as `/lights/new`. |
| 404 | 4, `method, <method>, not available for resource, <path>` | Any other method on a path `/lights` doesn't have, or a method a path doesn't take, such as `PUT /lights` or `GET /lights/5/state`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [/devices](devices.md): each light as a sub-device of its device.
- [/config](config.md): open the network so a new light can join.
- [REST API overview](../rest-api.md): what is served of legacy deCONZ's API.
- [rest](../modules/rest.md): how the server answers these calls.
