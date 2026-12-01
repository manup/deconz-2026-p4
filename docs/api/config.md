# /config

## Overview

`/config` tells a client about the gateway, opens the Zigbee network so new devices can join, and unlocks the gateway so a client on another host can get an API key. It has three calls, on two paths:

![A tree under /api of three calls on two paths, each with its method beside it. GET on /api/config returns the short configuration without an API key. GET on /api/<apikey>/config returns the whole configuration, or the short one for an API key the gateway doesn't know. PUT on /api/<apikey>/config opens or closes joining and unlocks the gateway. All three are deCONZ v2's.](../images/api-config-paths.png)

The calls answer as deCONZ v2 does ([coverage](../rest-api.md)).

## Calls

### Read the configuration

`GET /api/<apikey>/config`

The gateway's configuration: the keys a client needs of deCONZ v2's, in its order. `GET /api/<apikey>` gives the same object as its `config`, beside the lights.

**Example**

```http
GET /api/<apikey>/config HTTP/1.1
Host: localhost:8080
```

```json
{"UTC": "2026-11-28T12:00:00", "apiversion": "0.1.0", "bridgeid": "00212EFFFF0E212E", "datastoreversion": "93",
 "devicename": "ConBee II", "factorynew": false, "fwversion": "0x03010000", "linkbutton": false,
 "localtime": "2026-11-28T13:00:00", "modelid": "deCONZ", "name": "Phoscon-GW", "panid": 16951, "permitjoin": 0,
 "replacesbridgeid": null, "starterkitid": "", "swversion": "0.1.0", "timezone": "Europe/Berlin",
 "uuid": "4238efb5-566d-481b-a0db-a9e972c9f4c3", "websocketnotifyall": true, "websocketport": 8080, "whitelist": {}, "zigbeechannel": 12}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `bridgeid` | string | The coordinator's IEEE address in 16 hex digits, as deCONZ v2's. Before the network is up, the id deCONZ v2 kept in zll.db, else 16 zeros. |
| `devicename` | string | The radio's name: `ConBee I`, `ConBee II`, `ConBee III`, or `RaspBee` for a serial port that is none of them; `""` without a radio. |
| `fwversion` | string | The radio's phoscon_rcp version as deCONZ v2 writes its firmware's: `0x`, then minor, patch and major in two hex digits each, then `00`. 0.3.1 is `0x03010000`. `0x00000000` until the network is up, or when the radio's firmware names no phoscon-rcp version. |
| `websocketport` | number | The port of the event stream: the REST API's own, as p4 serves both on one. |
| `datastoreversion`, `factorynew`, `modelid`, `name`, `replacesbridgeid`, `starterkitid` | | deCONZ v2's values for a gateway never renamed: `"93"`, `false`, `"deCONZ"`, `"Phoscon-GW"`, `null`, `""`. |
| `linkbutton` | bool | Whether the gateway is unlocked for making API keys. |
| `panid`, `zigbeechannel` | number | The network's PAN id and channel. |
| `permitjoin` | number | The seconds joining stays open, 0 when closed. |
| `apiversion`, `swversion` | string | p4's version. |
| `uuid` | string | The gateway's UUID, the one deCONZ v2 kept in zll.db, else one made of `bridgeid`. |
| `whitelist` | object | Empty: deCONZ v2 lists every API key here, p4 lists none. |

### Read the short configuration

`GET /api/config`, `GET /api/<anything>/config`

What a client finds the gateway by, without an API key or with one the gateway doesn't know, as deCONZ v2's. It has no `UTC` and no `whitelist`, which tells a client its API key isn't known.

**Example**

```http
GET /api/config HTTP/1.1
Host: localhost:8080
```

```json
{"apiversion": "0.1.0", "bridgeid": "00212EFFFF0E212E", "datastoreversion": "93", "devicename": "ConBee II",
 "factorynew": false, "modelid": "deCONZ", "name": "Phoscon-GW", "replacesbridgeid": null, "starterkitid": "",
 "swversion": "0.1.0"}
```

The fields are those of Read the configuration. deCONZ v2 also gives the host's `mac`, which p4 doesn't read.

### Open or close joining, unlock the gateway

`PUT /api/<apikey>/config`

Opens the network for joining for a number of seconds, or closes it with 0. It also unlocks the gateway for new API keys. Unlike deCONZ v2, only the gateway opens, not its routers, so a new device has to join within reach of the gateway.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `permitjoin` | number | How many seconds joining stays open, a whole number from 0 to 254. 0 closes it now. A new PUT replaces the time left. deCONZ v2 takes larger values too; here they give error 7. |
| `unlock` | number | How many seconds a client on any host may get an API key with `POST /api`, a whole number from 0 to 600; 0 locks it now. The web app's Unlock button sends 60, as the Phoscon App does. |

Either key, or both. Other keys in the body are ignored. The answer has a success for each, `permitjoin`'s first.

**Example**

Open joining for a minute while a new plug is paired:

```http
PUT /api/<apikey>/config HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 18

{"permitjoin": 60}
```

```json
[{"success": {"/config/permitjoin": 60}}]
```

The plug has joined, so close joining before the minute is up:

```http
PUT /api/<apikey>/config HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 17

{"permitjoin": 0}
```

```json
[{"success": {"/config/permitjoin": 0}}]
```

The answer gives back the seconds as sent. A success means the gateway has asked the network to open or close.

While joining is open, `permitjoin` in Read the configuration counts the seconds down. Here is how a window opens, is replaced and closes:

![A time line of 16 seconds. The PUTs of permitjoin are on top, the windows in which joining is open in the middle, and the permitjoin that GET gives in each second at the bottom. A window counts down a second at a time to 0. A new PUT replaces the seconds left, and a PUT of 0 closes the window at once.](../images/api-config-permitjoin.png)

No event tells the seconds left, so a client that shows a countdown reads `permitjoin` again, or counts on its own.

`unlock` opens a window of its own, for API keys. While it lasts, `linkbutton` is `true`, and `POST /api` gives an API key to a client on any host, as it does on deCONZ v2 once unlocked. A client on the gateway itself gets an API key at any time:

![A decision from POST /api to its answer, with two questions. The first asks whether the client is on the gateway's own host, addressed as localhost or 127.0.0.1. If so, it gets an API key at once. If not, the second asks whether the gateway is unlocked, which it is while linkbutton is true, for the seconds a PUT of unlock gave. Then the client gets an API key too. Otherwise the answer is 403 with error 101, link button not pressed.](../images/api-config-unlock.png)

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object. |
| 400 | 5, `missing parameters in body` | The body has neither `permitjoin` nor `unlock`. |
| 400 | 7, `invalid value, <value>, for parameter, <key>` | `permitjoin` isn't a whole number from 0 to 254, such as `300`, `"60"` or `true`, or `unlock` isn't one from 0 to 600. `<value>` is what was sent, at most 16 characters of it. |
| 503 | 951, `the network is not up, or busy`, `Retry-After: 1` | The network isn't up yet, or the gateway can't take the request right now. Ask again after a second. |

The answer to `{"permitjoin": 300}`:

```json
[{"error": {"address": "/config/permitjoin", "description": "invalid value, 300, for parameter, permitjoin", "type": 7}}]
```

## Errors

Errors come as a list with one error:

```json
[{"error": {"address": "/config", "description": "missing parameters in body", "type": 5}}]
```

`address` is the path the error is about, such as `/config/permitjoin`. `type` is deCONZ v2's error number.

Besides a call's own errors:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The API key isn't known, for any call but Read the short configuration. |
| 404 | 4, `method, <method>, not available for resource, <path>` | A method other than GET, PUT or PATCH on `/config`, such as `POST`, or other than GET on a path below it. |
| 404 | 3, `resource, <path>, not available` | A GET of a path below `/config`, such as `/config/whitelist`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [/devices](devices.md): the devices that joined.
- Getting an API key: `POST /api`, as in deCONZ v2.
- [rest](../modules/rest.md): how the server answers these calls.
