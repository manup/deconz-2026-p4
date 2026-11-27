# /sensors

## Overview

`/sensors` lists the gateway's sensors by their ids and shows each one. Every path starts with `/api/<apikey>`.

![A tree of two paths rooted at /api/<apikey>/sensors, each with its method beside it. GET on /sensors returns every sensor by its id. GET on /sensors/<id> returns one sensor, by its id or its uniqueid. Both paths are legacy deCONZ's.](../images/api-sensors-paths.png)

Both calls answer as legacy deCONZ does. Its other `/sensors` calls, such as configuring, renaming or deleting a sensor, aren't served yet ([coverage](../rest-api.md)).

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
| 404 | 3, `resource, <path>, not available` | A GET of a path `/sensors` doesn't have, such as `/sensors/new`. |
| 404 | 4, `method, <method>, not available for resource, <path>` | Any other method on a path `/sensors` doesn't have, or a method a path doesn't take, such as `POST /sensors`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [/devices](devices.md): each sensor as a sub-device of its device.
- [/lights](lights.md): the lights, written the same way.
- [REST API overview](../rest-api.md): what is served of legacy deCONZ's API.
- [rest](../modules/rest.md): how the server answers these calls.
