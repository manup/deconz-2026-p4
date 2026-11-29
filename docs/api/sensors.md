# /sensors

## Overview

`/sensors` lists the gateway's sensors by their ids and shows each one. A client can also rename a sensor, change its settings, set a switch's button event, search for new sensors, make and set virtual sensors and delete a sensor. Every path starts with `/api/<apikey>`.

Besides its devices' sensors, the gateway has virtual ones of no device: the Daylight sensor, which tells the sun's phase at the place its `lat` and `long` say, and the CLIP sensors a client makes to keep a value of its own, a flag or a status, that rules can read.

![A tree of the paths rooted at /api/<apikey>/sensors, each with its method beside it. GET on /sensors returns every sensor by its id, POST on it searches or makes a virtual sensor. GET on /sensors/<id> returns one sensor, by its id or its uniqueid, PUT renames it and DELETE deletes it. PUT on /sensors/<id>/config changes its settings, PUT on /sensors/<id>/state sets its state. GET on /sensors/new returns the sensors the search found. All paths are legacy deCONZ's.](../images/api-sensors-paths.png)

The calls answer as legacy deCONZ does ([coverage](../rest-api.md)).

## Calls

### List sensors

`GET /api/<apikey>/sensors`

Returns every sensor, by its id. A sensor whose device hasn't told its model id yet is left out, as legacy deCONZ leaves it out.

**Origin**: legacy

**Parameters**: none besides the key.

**Example**

A gateway with the LEDVANCE plug from [/devices](devices.md), whose energy metering is a sensor, and a Xiaomi temperature sensor, which Get a sensor reads.

```http
GET /api/<apikey>/sensors HTTP/1.1
Host: localhost:8080
```

```json
{
  "2": {
    "config": {"on": true, "reachable": true},
    "ep": 1,
    "etag": "f5a1f4fedb9795f96f46e9e04c99986a",
    "lastannounced": "2026-11-14T17:13:47Z",
    "lastseen": "2026-11-27T15:50Z",
    "manufacturername": "LEDVANCE",
    "modelid": "PLUG EU EM T",
    "name": "Consumption 2",
    "state": {"consumption": 85, "lastupdated": "2026-11-27T15:50:46.823"},
    "swversion": "03483712",
    "type": "ZHAConsumption",
    "uniqueid": "f0:d1:b8:ff:fe:00:00:01-01-0702"
  },
  "4": {
    "config": {"battery": 100, "offset": 0, "on": true, "reachable": true},
    "ep": 1,
    "etag": "98cb8a1125827ae123312544948d2c30",
    "lastannounced": "2026-11-14T17:21:33Z",
    "lastseen": "2026-11-27T15:50Z",
    "manufacturername": "LUMI",
    "modelid": "lumi.sensor_ht",
    "name": "Temperature 4",
    "state": {"lastupdated": "2026-11-27T15:50:57.212", "temperature": 2350},
    "swversion": "20160516",
    "type": "ZHATemperature",
    "uniqueid": "00:15:8d:00:00:00:00:01-01-0402"
  }
}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| each key | string | A sensor's id. It stays the same across restarts. On a gateway that ran legacy deCONZ before, it is the id legacy gave the sensor. |
| each value | object | The sensor, as Get a sensor returns it. |

**Errors**: only the shared ones.

### Get a sensor

`GET /api/<apikey>/sensors/<id>`

Returns one sensor: its names, its settings and its state.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The sensor's id, as List sensors gives it, or its `uniqueid`. |

**Example**

The Xiaomi temperature sensor.

```http
GET /api/<apikey>/sensors/4 HTTP/1.1
Host: localhost:8080
```

```json
{
  "config": {
    "battery": 100,
    "offset": 0,
    "on": true,
    "reachable": true
  },
  "ep": 1,
  "etag": "98cb8a1125827ae123312544948d2c30",
  "lastannounced": "2026-11-14T17:21:33Z",
  "lastseen": "2026-11-27T15:50Z",
  "manufacturername": "LUMI",
  "modelid": "lumi.sensor_ht",
  "name": "Temperature 4",
  "state": {
    "lastupdated": "2026-11-27T15:50:57.212",
    "temperature": 2350
  },
  "swversion": "20160516",
  "type": "ZHATemperature",
  "uniqueid": "00:15:8d:00:00:00:00:01-01-0402"
}
```

**Fields**

Which fields a sensor has depends on its type: a temperature sensor has `state.temperature`, a switch `state.buttonevent`.

| Field | Type | Meaning |
| --- | --- | --- |
| `config.on` | bool | Whether the sensor is on. `true` unless its device says otherwise. |
| `config.reachable` | bool | Whether the gateway can reach the sensor's device. |
| `config.battery` and other `config` fields | any | The sensor's settings and its battery in percent, where it has them. |
| `ep` | number | The endpoint of its device the sensor is on. |
| `etag` | string | 32 hex digits that change whenever the sensor's values change. |
| `lastannounced` | string | When the device last joined or was powered on, in UTC to the second. `null` if not known. |
| `lastseen` | string | When the gateway last heard from the device, in UTC to the minute. `null` if not known. |
| `manufacturername`, `modelid`, `swversion` | string | The device's own names and firmware version. `""` while not known. |
| `mode` | number | Only on a switch: `1`, as legacy deCONZ has it. |
| `name` | string | The sensor's name. A new sensor's is its type without `ZHA` and its id, such as `Temperature 4`. |
| `state.lastupdated` | string | When the gateway last heard a state value of the sensor, in UTC to the millisecond, or `"none"`. |
| `state.temperature` and other `state` fields | any | The sensor's values, as legacy deCONZ writes them: a temperature in hundredths of a degree. `null` while not known. |
| `type` | string | The sensor's type, such as `ZHATemperature`. |
| `uniqueid` | string | The device's MAC address, the endpoint and the cluster. |

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /sensors/<id>, not available` | No sensor has that id or uniqueid. |

### Rename a sensor

`PUT /api/<apikey>/sensors/<id>`

Gives the sensor a new name. A body may also hold `config`, which is changed as Change a sensor's settings changes it.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The sensor's id or its `uniqueid`. |
| `name` | string | The new name, 1 to 32 characters. |
| `config` | object | Settings to change, as below. |

**Example**

```http
PUT /api/<apikey>/sensors/4 HTTP/1.1
Host: localhost:8080

{"name": "Hall"}
```

```json
[{"success": {"/sensors/4/name": "Hall"}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object. |
| 400 | 6, `parameter, <key>, not available` | A key other than `name`, `config` or one of the sensor's attributes. |
| 400 | 7, `invalid value, <value>, for parameter, name` | The name is empty, longer than 32 characters, or not a string. |
| 400 | 8, `parameter, <key>, not modifiable` | One of the sensor's attributes, such as `modelid`, or `mode`. |

The first such key's error comes alone, and nothing is changed.

### Change a sensor's settings

`PUT /api/<apikey>/sensors/<id>/config`

Changes one or more of the sensor's `config` fields. Each key gets its own success or error, in the order of the keys' names, and the answer is 200 either way. A field the sensor's device keeps, such as a motion sensor's `delay`, is written to the device; the answer comes before the device has taken it, and the sensor's events tell when it has. A field only the gateway keeps, such as `offset`, changes at once.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The sensor's id or its `uniqueid`. |
| any `config` field | any | Its new value. |

**Example**

```http
PUT /api/<apikey>/sensors/4/config HTTP/1.1
Host: localhost:8080

{"offset": 50, "battery": 10}
```

```json
[
  {"error": {"address": "/sensors/4/config/battery", "description": "parameter, battery, not modifiable", "type": 8}},
  {"success": {"/sensors/4/config/offset": 50}}
]
```

**Errors**, each in the list:

| Error | When |
| --- | --- |
| 6, `parameter, <key>, not available` | The sensor has no such field. |
| 7, `invalid value, <value>, for parameter, <key>` | The field doesn't take the value. |
| 8, `parameter, <key>, not modifiable` | Its value comes from the device, such as `battery` or `reachable`. |
| 608, `Could not set attribute` | The device can't be written this field. |
| 901, `Internal error, 951` | The gateway has no room for one more request; try again. |

### Set a sensor's state

`PUT /api/<apikey>/sensors/<id>/state`

Sets a switch's `buttonevent`, as if the button had been pressed: rules and clients that follow the switch see it. Another state field of a device's sensor is left alone.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The sensor's id or its `uniqueid`. |
| `buttonevent` | number | The button event, a whole number. |

**Example**

```http
PUT /api/<apikey>/sensors/5/state HTTP/1.1
Host: localhost:8080

{"buttonevent": 1002}
```

```json
[{"success": {"/sensors/5/state/buttonevent": 1002}}]
```

With nothing set, the answer is `[{}]`.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object. |
| 400 | 6, `parameter, <key>, not available` | No state field has that name, or the sensor has no `buttonevent`. |
| 400 | 7, `invalid value, <value>, for parameter, buttonevent` | Not a whole number. |

### Search for new sensors

`POST /api/<apikey>/sensors`

With no body, or an empty object, opens the network for 60 seconds so that new sensors can join.

**Origin**: legacy

**Example**

```http
POST /api/<apikey>/sensors HTTP/1.1
Host: localhost:8080
```

```json
[{"success": {"/sensors": "Searching for new devices", "/sensors/duration": 60}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 503 | 950, `Not connected` | The network isn't up. |

### Make a virtual sensor

`POST /api/<apikey>/sensors` with a body

Makes a CLIP sensor: one of no device whose state the client sets.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `name`, `modelid`, `manufacturername`, `swversion` | string | Its names, all required. |
| `type` | string | One of the 18 CLIP types, such as `CLIPGenericFlag`, `CLIPGenericStatus`, `CLIPPresence`, `CLIPTemperature`. |
| `uniqueid` | string | Its own id, which no other sensor may have. |
| `state`, `config` | object | Values to start with, optional. |

**Example**

```http
POST /api/<apikey>/sensors HTTP/1.1
Host: localhost:8080

{"name": "Away", "modelid": "flag", "swversion": "1.0", "type": "CLIPGenericFlag",
 "uniqueid": "clip-away", "manufacturername": "Phoscon", "state": {"flag": false}}
```

```json
[{"success": {"id": "13"}}]
```

Set a sensor's state then sets any of its state fields, and Change a sensor's settings any of its `config` fields.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 5, `invalid/missing parameters in body` | One of the six required names is missing. |
| 400 | 6, `parameter, <key>, not available` | A key not listed above, or a state or config field the type has not. |
| 400 | 7, `invalid value, <type>, for parameter, type` | A CLIP type the gateway doesn't know. |
| 400 | 100, `sensor with uniqueid, <uniqueid>, already exists` | Another sensor has that uniqueid. |
| 501 | 501, `Not allowed to create sensor type` | A type that isn't a CLIP type. |

### Delete a sensor

`DELETE /api/<apikey>/sensors/<id>`

Deletes a virtual sensor. A device's sensor is deleted alone: it comes back, with a new id, when its device joins again. With `{"reset": true}` the whole device is deleted, as Delete a device in [/devices](devices.md) deletes it.

**Origin**: legacy

```json
[{"success": {"id": "13"}}]
```

With a reset: `[{"success": {"/sensors/5/reset": true}}]`.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 7, `invalid value, <value>, for parameter, reset` | `reset` isn't a bool. |
| 404 | 3, `resource, /sensors/<id>, not available` | No sensor has that id. |

### List new sensors

`GET /api/<apikey>/sensors/new`

Returns the sensors that joined since the last search began, by their ids, and when that search was.

**Origin**: legacy

```json
{"7": {"name": "Switch 7"}, "lastscan": "active"}
```

| Field | Type | Meaning |
| --- | --- | --- |
| each id | object | A sensor that joined, with its `name`. |
| `lastscan` | string | `"active"` while the search is open, the time it began in UTC once it closed, or `"none"` before any search. |

## Errors

Every error answer is a list:

```json
[{"error": {"address": "/sensors/9", "description": "resource, /sensors/9, not available", "type": 3}}]
```

`address` is the path the error is about. `type` is legacy deCONZ's error number.

Besides a call's own errors:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The key isn't known. |
| 404 | 3, `resource, <path>, not available` | A GET of a path `/sensors` doesn't have or doesn't read, such as `/sensors/new` or `/sensors/5/state`. |
| 404 | 4, `method, <method>, not available for resource, <path>` | Any other method on a path `/sensors` doesn't have, or a method a path doesn't take, such as `PUT /sensors`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [/devices](devices.md): each sensor as a sub-device of its device.
- [/lights](lights.md): the lights, written the same way.
- [REST API overview](../rest-api.md): what is served of legacy deCONZ's API.
- [rest](../modules/rest.md): how the server answers these calls.
