# /devices

## Overview

`/devices` lists the devices the gateway knows and shows each one with its sub-devices. A client can also send commands to a sub-device and follow them until the device has carried them out. Every path starts with `/api/<apikey>`. These are the paths, each with its methods, the new ones highlighted:

![A tree of nine paths rooted at /api/<apikey>/devices, each with its methods beside it. The list of devices, GET, a single device, where GET is deCONZ v2's and DELETE deletes it, and its two introspect paths, GET each, are deCONZ v2's paths. The five highlighted paths are new: a sub-device's commands, where GET lists them and POST sends them as one request; a device's neighbours, GET its neighbour table; its position, where GET reads its place on the map and PUT pins it or lets it go; requests, a WebSocket that brings each request's handled event; and a request by its id, where GET reads it and DELETE cancels it.](../images/api-devices-paths.png)

Reading devices works as in deCONZ v2, except that a device has no `productid` or `ddf_hash` yet. A `<uniqueid>` in a path is read in either case, and a sub-device's uniqueid names its device, as deCONZ v2 reads a device's. deCONZ v2's introspect takes a sensor's uniqueid only in its own case. Sending commands is new: a POST makes a request, and you follow it by its id until its handled event comes. So is reading a router's neighbour table, for a map of the network.

The new calls and their event are a draft, open for comment: their paths and answers may still change.

## Calls

### List devices

`GET /api/<apikey>/devices`

Returns the uniqueid of every device the gateway knows.

**Parameters**: none besides the API key.

**Example**

A gateway with eight devices; the LEDVANCE plug of Get a device is the fourth.

```http
GET /api/<apikey>/devices HTTP/1.1
Host: localhost
```

```json
[
  "00:0d:6f:ff:fe:00:00:02",
  "00:21:2e:ff:ff:00:00:03",
  "00:21:2e:ff:ff:00:00:04",
  "f0:d1:b8:ff:fe:00:00:01",
  "00:0b:57:ff:fe:00:00:05",
  "00:15:8d:00:01:00:00:06",
  "00:0b:57:ff:fe:00:00:07",
  "10:bd:a3:ff:fe:00:00:08"
]
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| each element | string | A device's uniqueid, which is its MAC address, such as `f0:d1:b8:ff:fe:00:00:01`. |

**Errors**: only the shared ones.

### Get a device

`GET /api/<apikey>/devices/<uniqueid>`

Returns one device: its names at the top, then each of its sub-devices with their items. Each sub-device is also listed in `/lights` or `/sensors`.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `uniqueid` | string | The device's MAC address, as List devices gives it. |

**Example**

A LEDVANCE plug that has been on the network for a while.

```http
GET /api/<apikey>/devices/f0:d1:b8:ff:fe:00:00:01 HTTP/1.1
Host: localhost
```

```json
{
  "ddf_policy": "latest_prefer_stable",
  "lastannounced": "2026-11-14T17:13:47Z",
  "lastseen": "2026-11-25T01:47Z",
  "manufacturername": "LEDVANCE",
  "modelid": "PLUG EU EM T",
  "name": "Smart plug 4",
  "subdevices": [
    {
      "state": {
        "alert": {"lastupdated": "", "value": "none"},
        "on": {"lastupdated": "2026-11-25T01:47:38Z", "value": false},
        "reachable": {"lastupdated": "2026-11-14T17:13:47Z", "value": true}
      },
      "type": "Smart plug",
      "uniqueid": "f0:d1:b8:ff:fe:00:00:01-01"
    },
    {
      "config": {
        "on": {"lastupdated": "2026-11-14T17:13:47Z", "value": true},
        "reachable": {"lastupdated": "2026-11-14T17:13:47Z", "value": true}
      },
      "state": {
        "consumption": {"lastupdated": "2026-11-25T01:47:48Z", "value": 15}
      },
      "type": "ZHAConsumption",
      "uniqueid": "f0:d1:b8:ff:fe:00:00:01-01-0702"
    },
    {
      "config": {
        "on": {"lastupdated": "2026-11-14T17:13:47Z", "value": true},
        "reachable": {"lastupdated": "2026-11-14T17:13:47Z", "value": true}
      },
      "state": {
        "current": {"lastupdated": "2026-11-25T01:48:18Z", "value": 0},
        "power": {"lastupdated": "2026-11-25T01:48:19Z", "value": 0},
        "voltage": {"lastupdated": "2026-11-25T01:48:19Z", "value": 239}
      },
      "type": "ZHAPower",
      "uniqueid": "f0:d1:b8:ff:fe:00:00:01-01-0b04"
    }
  ],
  "swversion": "03483712",
  "uniqueid": "f0:d1:b8:ff:fe:00:00:01"
}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `ddf_policy` | string | How the gateway picks the device's DDF, such as `latest_prefer_stable`. |
| `lastannounced` | string | When the device last announced itself, in UTC to the second: `2026-11-16T03:34:50Z`. `""` if not known. |
| `lastseen` | string | When the gateway last heard from the device, in UTC to the minute: `2026-11-16T03:34Z`. `""` if not known. |
| `manufacturername`, `modelid` | string | The device's own names. Missing while not known. |
| `name`, `swversion` | string | The device's name and firmware version. `""` while not known. |
| `subdevices` | list | One object per sub-device, described below. |
| `uniqueid` | string | The device's MAC address. |

Each sub-device has:

| Field | Type | Meaning |
| --- | --- | --- |
| `type`, `uniqueid` and its other attributes | string, number or bool | The sub-device's attributes, each as a plain value. Use this `uniqueid` in the commands path. Names and times such as `name` and `lastseen` are at the top, not here. |
| `config`, `state` and its other groups | object | The sub-device's other items, by name. Items with a three-part name, such as `config/on/startup`, are left out. |
| `<group>.<item>.value` | any | The item's value; `null` if it has none yet. |
| `<group>.<item>.lastupdated` | string | When the device last reported the value, in UTC: `2026-11-25T01:47:38Z`. Each item has its own; there is no `state.lastupdated`. `""` if never. |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | no body | No device has this uniqueid, or it isn't a MAC address. |

### List a sub-device's commands

`GET /api/<apikey>/devices/<uniqueid>/subdevices/<subdevice>/commands`

Returns every command the sub-device accepts, by name.

**Origin**: new

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `uniqueid` | string | The device's MAC address. |
| `subdevice` | string | The sub-device's uniqueid, as Get a device gives it, such as `f0:d1:b8:ff:fe:00:00:01-01`. |

**Example**

The plug's switch:

```http
GET /api/<apikey>/devices/f0:d1:b8:ff:fe:00:00:01/subdevices/f0:d1:b8:ff:fe:00:00:01-01/commands HTTP/1.1
Host: localhost
```

```json
{
  "identify": {"description": "Identifies for a time, or stops identifying.", "from": "generic", "params": {"time": {"datatype": "UInt16"}}, "targets": []},
  "identify/effect": {"description": "Shows an effect of the Identify cluster.", "from": "generic", "params": {"effect": {"datatype": "UInt8"}}, "targets": []},
  "off": {"description": "Switches it off.", "from": "generic", "params": {}, "targets": ["state/on"]},
  "on": {"description": "Switches it on.", "from": "generic", "params": {}, "targets": ["state/on"]},
  "toggle": {"description": "Switches it to the other of on and off.", "from": "generic", "params": {}, "targets": ["state/on"]}
}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `description` | string | What the command does; `""` if it has no description. |
| `from` | string | Where the command comes from. `generic`: a gateway command, offered because the sub-device has the item it sets. `ddf`: a gateway command that the device's DDF names. `own`: a command the device's DDF defines itself. |
| `params` | object | Each parameter by name: its `datatype`, its `default` if it has one, and its `range` as `[min, max]` if it has one. |
| `targets` | list | The items the command sets. Get a request reports on these. A command of none, such as `identify`, is done once the device has its frame. |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, <path>, not available` | The device or the sub-device isn't known. |

### Send commands

`POST /api/<apikey>/devices/<uniqueid>/subdevices/<subdevice>/commands`

Sends one or more commands to the sub-device, in order, as one request, and answers at once with the request's id. The device hasn't carried them out yet: follow the request with Get a request or on the WebSocket. A new request for the same items replaces an open one, which ends `replaced`. So does one that moves the same state, a shared item or cluster, once the open one's commands are sent; until then they are still sent, in order, and it ends `finished` once they are.

**Origin**: new

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `uniqueid` | string | The device's MAC address. |
| `subdevice` | string | The sub-device's uniqueid. |
| body | list | 1 to 8 commands, each an object as below. |
| `[].command` | string | A command's name, as List a sub-device's commands gives it. |
| `[].params` | object | Optional. Each parameter by name. A value is a string, a number or a bool, never `null`. |

**Example**

```http
POST /api/<apikey>/devices/f0:d1:b8:ff:fe:00:00:01/subdevices/f0:d1:b8:ff:fe:00:00:01-01/commands HTTP/1.1
Host: localhost
Content-Type: application/json

[{"command": "off"}]
```

```json
[{"success": {"id": 1}}]
```

**Errors**

A refused POST makes no request. In a refusal, `n` is the position of the refused command in the list, counting from 0.

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, <path>, not available` | The device or the sub-device isn't known. |
| 400 | 2, `body contains invalid JSON: a list of {"command", "params"} is due` | The body isn't a list of commands as above, or has more than 8. So is a body larger than one request holds: more than 2048 bytes of names and texts, or more than 512 JSON values, or a name that holds a NUL. |
| 400 | 6, `command n: a command it is not offered` | The sub-device has no command of that name. |
| 400 | 6, `command n: a parameter it has not, or one missing or out of range` | A parameter is unknown, missing, of the wrong type, or out of its range or its datatype's, such as a `UInt16` past 65535. |
| 400 | 11, `command n: no command, or more than one request takes` | The list is empty, or the commands set more items than one request can hold. |
| 400 | 7, `command n: a value it reads is not known yet` | The command needs a value the device hasn't reported since the gateway started, such as `toggle` on a plug not heard from yet. |
| 400 | 7, `command n: an item it has not`, `an item that is not writable`, `a value it does not take`, `a command with nothing to do` or `a command that cannot be sent` | The command doesn't fit this sub-device; the text says why. |
| 503 | 951, `command n: too many requests open` | The gateway has no room for another open request. Try again once one has ended. |

### Get a request

`GET /api/<apikey>/devices/requests/<id>`

Returns an open request: its state and each item it sets.

**Origin**: new

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | number | The id Send commands gave. |

**Example**

Right after the `off` above:

```http
GET /api/<apikey>/devices/requests/1 HTTP/1.1
Host: localhost
```

```json
{"id": 1, "state": "sending", "targets": [{"item": "state/on", "value": false, "verified": "unknown"}]}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `id` | number | The request's id. |
| `state` | string | `queued`, `sending`, `reading` or `verifying`. See Lifecycle. |
| `targets[].item` | string | An item the request sets. |
| `targets[].value` | any | The value the item is to have. |
| `targets[].verified` | string | `unknown` until the device reports the item after the request was made; then `synced` if it has the value, `not synced` if not. |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, <path>, not available` | No open request has this id. A request is gone once it has ended, so this is also the answer after its handled event. |

### Cancel a request

`DELETE /api/<apikey>/devices/requests/<id>`

Cancels an open request. It ends `cancelled`, and its handled event comes as for any other end.

**Origin**: new

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | number | The id Send commands gave. |

**Example**

While the request is still open:

```http
DELETE /api/<apikey>/devices/requests/1 HTTP/1.1
Host: localhost
```

```json
[{"success": {"id": 1}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, <path>, not available` | No open request has this id; it may have ended already. |

### Introspect an item

`GET /api/<apikey>/devices/<uniqueid>/<item>/introspect`

Describes an item of a sensor: its type and, for the items deCONZ v2 gives one, its range. For `state/buttonevent` it also lists the switch's buttons and the events each one sends, taken from the switch's DDF. A switch whose DDF lists no `buttonevents` shows no buttons. homebridge-deconz reads this for a switch it has no table of its own for.

`GET /api/<apikey>/devices/<uniqueid>/introspect` answers `{"introspect": false}` for any uniqueid, as deCONZ v2 does.

**Origin**: deCONZ v2, "unstable API to experiment"

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `uniqueid` | string | A sensor's uniqueid, as `/sensors` shows it. A light's answers 404, as in deCONZ v2. |
| `item` | string | The item's name, its slashes as they are: `state/buttonevent`, `config/on/startup`. Any item the gateway knows, not only the sub-device's own. |

**Example**

```http
GET /api/<apikey>/devices/00:21:2e:ff:ff:00:00:01-01-0006/state/buttonevent/introspect HTTP/1.1
Host: localhost
```

```json
{"buttons": {"1": {"name": "Button 1"}, "2": {"name": "Button 2"}}, "type": "int32", "values": {"1002": {"action": "SHORT_RELEASE", "button": 1}, "2002": {"action": "SHORT_RELEASE", "button": 2}}}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `type` | string | The item's type: `bool`, `uint8` to `uint64`, `int8` to `int64`, `double`, `string`, `time` or `timepattern`. |
| `minval`, `maxval` | number | Its range, for the items deCONZ v2 gives one: battery, temperature, humidity, pressure, light level, setpoints, offsets, the alarm delays and a few more. |
| `buttons` | object | Of `state/buttonevent`: each button by its number, its name `Button <n>`. |
| `values` | object | Of `state/buttonevent`: each event the switch sends, its button (the event's thousands) and its action (its last three digits: `INITIAL_PRESS`, `HOLD`, `SHORT_RELEASE`, `LONG_RELEASE`, `DOUBLE_PRESS` and so on, `UNKNOWN` past `MANY_PRESS`). |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | none, an empty body | No sensor has this uniqueid, or no item has this name. |

### Get a device's neighbours

`GET /api/<apikey>/devices/<uniqueid>/neighbors`

Returns the neighbour table the device gave when it was last read.

**Origin**: new

The gateway reads the coordinator's table and each reachable router's in turn, one a minute, so a table can be some minutes old. An unreachable router is skipped, so its table is older still. End devices keep no table; they show up in their parent's:

![A small mesh above a time line. The coordinator links to routers 1 and 2, router 1 links to an end device and to router 2, and router 2 links to router 3, which is unreachable. Router 1 is highlighted as the one read now. On the time line, after the network is up, the coordinator's table is read at 30 seconds, then a minute later router 1's, then router 2's, then the coordinator's again. Router 3 is skipped, and the end device keeps no table but shows up in its parent's. Each table replaces the last one read of its device, and GET of the device's neighbours shows it with lastread.](../images/api-devices-neighbors.png)

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `uniqueid` | string | A device's uniqueid, or the coordinator's: its IEEE address as `GET /config`'s `bridgeid` has it, written with colons. `/devices` does not list the coordinator. |

**Example**

```http
GET /api/<apikey>/devices/f0:d1:b8:ff:fe:00:00:01/neighbors HTTP/1.1
Host: localhost
```

```json
{"lastread": "2026-11-26T10:31:07Z", "neighbors": [{"lqi": 200, "nwk": "0x0000", "relationship": "sibling", "rxonwhenidle": true, "type": "coordinator", "uniqueid": "00:21:2e:ff:ff:0a:0b:0c"}]}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `lastread` | string or null | When the table was read, UTC; null and no neighbours before the first read. |
| `neighbors[].uniqueid` | string or null | The neighbour's uniqueid; null when the device that answered doesn't know its IEEE address. |
| `neighbors[].nwk` | string | Its network address. |
| `neighbors[].type` | string | `coordinator`, `router`, `end device` or `unknown`. |
| `neighbors[].relationship` | string | `parent`, `child`, `sibling`, `previous child` or `none`. Routers in a mesh name each other `sibling`. |
| `neighbors[].rxonwhenidle` | boolean or null | Whether its receiver is on while idle; null when not known. |
| `neighbors[].lqi` | number | How well the device that answered hears it, 0 to 255. |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | none, an empty body | No device and not the coordinator has this uniqueid. |

### Get or set a device's place

`GET /api/<apikey>/devices/<uniqueid>/position`<br>
`PUT /api/<apikey>/devices/<uniqueid>/position`

A device's place on the network map. A GET returns it; a PUT pins the device at a place, or lets it go so the map places it. The gateway keeps the place across restarts.

**Origin**: new

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `uniqueid` | string | The device's uniqueid. |
| `x`, `y` | number | With PUT: the place to pin it at, whole numbers from -100000 to 100000, both given. |
| `pinned` | bool | With PUT: `false` lets the device go; `x` and `y` are then not needed. |

**Example**

```http
PUT /api/<apikey>/devices/f0:d1:b8:ff:fe:00:00:01/position HTTP/1.1
Host: localhost
Content-Type: application/json

{"x": 120, "y": -40}
```

```json
[{"success": {"/devices/f0:d1:b8:ff:fe:00:00:01/position": {"pinned": true, "x": 120, "y": -40}}}]
```

A GET returns the same object alone, `{"pinned": true, "x": 120, "y": -40}`, or `{"pinned": false}` for a device that isn't pinned.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object. |
| 400 | 5, `missing parameters in body` | Neither `pinned: false` nor both `x` and `y`. |
| 400 | 7, `invalid value for parameter, <name>` | `pinned` isn't a bool, or `x` or `y` isn't a whole number within ±100000. |
| 404 | 3, `resource, <path>, not available` | No device has this uniqueid. |

### Delete a device

`DELETE /api/<apikey>/devices/<uniqueid>`

Deletes a device. The gateway asks it to leave the network, drops its resources and what it keeps of it, and forgets the link key it had of its own, so that the device, once reset, can join again. A device that never finished joining, which only the network knows, has its link key forgotten.

**Origin**: new

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `uniqueid` | string | The device's uniqueid. |

**Example**

```http
DELETE /api/<apikey>/devices/04:cf:8c:df:3c:7f:1f:80 HTTP/1.1
Host: localhost
```

```json
[{"success": {"id": "04:cf:8c:df:3c:7f:1f:80"}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, <path>, not available` | Neither the gateway nor its network knows this uniqueid. |
| 503 | 951, `too many deletes at once` | Eight deletes still wait to be written; ask again in a moment. |

## Events

**Origin**: new, a draft like the calls above. These events come only on this socket, never on deCONZ v2's event stream.

Open a WebSocket on `/api/<apikey>/devices/requests`, on the same port as the REST API:

```http
GET /api/<apikey>/devices/requests HTTP/1.1
Host: localhost
Upgrade: websocket
Connection: Upgrade
Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==
Sec-WebSocket-Version: 13
```

The answer is `101`, or `403` with no body if the API key isn't known. A plain GET of the path, without the upgrade, gives 404.

When a request ends, for any reason, its handled event comes once, as a text frame. Every socket on this path gets every request's event, so match them by `id`. Events aren't replayed, so open the socket before you send commands.

The `off` request above, once the plug has switched off:

```json
{"e": "handled", "id": 1, "r": "requests", "result": "finished", "t": "event", "targets": [{"item": "state/on", "value": false, "verified": "synced"}], "uniqueid": "f0:d1:b8:ff:fe:00:00:01-01"}
```

| Field | Type | Meaning |
| --- | --- | --- |
| `e` | string | Always `handled`. |
| `id` | number | The request's id. |
| `r` | string | Always `requests`. |
| `result` | string | How it ended: `finished`, `failed`, `refused`, `cancelled`, `replaced` or `gone`. See Lifecycle. |
| `t` | string | Always `event`. |
| `targets` | list | As in Get a request, as they stood at the end. |
| `uniqueid` | string | The sub-device the request was for. It can be missing when the request ended `gone`. |

### APS events

**Origin**: new, a draft like the calls above. These come on deCONZ v2's event stream, but only to a socket that asks for them.

On a WebSocket of deCONZ v2's event stream (any path but `/api/<apikey>/devices/requests`), send a text frame:

```json
{"aps": true}
```

From then on that socket gets an event for each APS indication the gateway receives and each APS request it sends; `{"aps": false}` stops them. The gateway takes one such text from a socket at most every 250 ms, the latest one sent winning. Other sockets get none, so a deCONZ v2 client sees nothing new. At most 20 a second become events; the rest are dropped, as are events a slow socket has no room for.

```json
{"at": 1834512, "cluster": "0x0006", "dst": "0x0000", "e": "aps_ind", "lqi": 200, "profile": "0x0104", "src": "0x3b31", "t": "event"}
```

| Field | Type | Meaning |
| --- | --- | --- |
| `at` | number | When it was received or sent, in milliseconds since the gateway started. |
| `cluster`, `profile` | string | Its cluster and profile. |
| `e` | string | `aps_ind` for an APS indication, a frame the gateway received; `aps_req` for an APS request, one it sent. |
| `src`, `dst` | string | Network addresses; the gateway's own is `0x0000`. |
| `group` | boolean | Present and true when `dst` is a group. |
| `lqi` | number | An indication's link quality. |
| `ok` | boolean | A request's: whether its confirm says it was delivered. A request's event comes once its confirm does, so it can follow the answer to it: order events by `at`. |
| `t` | string | Always `event`. |

Only the indications and requests of the gateway's own application show up; those the stack answers by itself do not.

## Lifecycle

A POST of commands either makes a request or is refused at once. A request stays open until it reaches one of six results, and its handled event then tells which:

![Four columns read left to right. On the left, a POST of commands either gets an id, which opens a request, or is refused at once with an error and makes no request. The open request is a shaded band holding the four states a GET can show: queued, sending, verifying and reading. In the band, GET of the request reads it and DELETE cancels it. From the band, six arrows lead to the six results: finished, when every target is heard at its value; failed, when its timeout passes first; refused, when the device answers with an error; cancelled, by DELETE; replaced, by a later request of the same items or one that moves the same state; and gone, when the device leaves. All six lead to one highlighted box, the handled event, which comes once on the WebSocket. After it the request is forgotten, and GET and DELETE of it answer 404.](../images/api-devices-request.png)

While a request is open, GET shows it in one of four states. A request goes back to `queued` whenever the device hasn't reached the value yet and something must be sent or read again:

![A state machine inside a shaded band, the open request, where GET reads it and DELETE cancels it. A POST enters queued. On its turn the request moves to sending, and once the frame is confirmed, to verifying, which is highlighted and waits up to 5 seconds for the values. Heard at its value, the request is finished. When the wait ends with a target not at its value, the request goes back to queued, is read on its turn, and returns to verifying once the read is confirmed. 180 seconds after the POST it fails, from any state. A sleeper is sent to only within 8 seconds of being heard. Under the machine is the answer GET of the request gives in these states.](../images/api-devices-states.png)

A target that the device reports at another value is sent again, once a read has confirmed that value.

## Errors

Errors come as a list with one error:

```json
[{"error": {"address": "/devices", "description": "unauthorized user", "type": 1}}]
```

`address` is the path after the API key. `type` is deCONZ v2's error number. Three errors have no body: the 404 of Get a device, the 404 of Get a device's neighbours, and the 503 with `Retry-After` below.

Any call can give:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The API key isn't known. |
| 404 | 3, `resource, <path>, not available` | A GET of a path `/devices` doesn't have. |
| 404 | 4, `method, <method>, not available for resource, <path>` | Any other method on a path `/devices` doesn't have, or a method the path doesn't take, such as `PUT /devices`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- Getting an API key with `POST /api` works as in deCONZ v2.
- [rest](../modules/rest.md): how the server answers these calls.
