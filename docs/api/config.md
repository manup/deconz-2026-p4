# /config

## Overview

`/config` tells a client about the gateway, opens the Zigbee network so new devices can join, and unlocks the gateway so a client on another host can get an API key. It has two calls.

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
{"apiversion": "0.1.0", "bridgeid": "00212EFFFF00ABCD", "datastoreversion": "93", "factorynew": false,
 "linkbutton": false, "modelid": "deCONZ", "name": "Phoscon-GW", "panid": 16951, "permitjoin": 0,
 "replacesbridgeid": null, "starterkitid": "", "swversion": "0.1.0", "websocketnotifyall": true,
 "websocketport": 8080, "whitelist": {}, "zigbeechannel": 12}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `bridgeid` | string | The coordinator's IEEE address in 16 hex digits, as deCONZ v2's. `""` before the network is up. |
| `websocketport` | number | The port of the event stream: the REST API's own, as p4 serves both on one. |
| `linkbutton` | bool | Whether the gateway is unlocked for making API keys. |
| `panid`, `zigbeechannel` | number | The network's PAN id and channel. |
| `permitjoin` | number | The seconds joining stays open, 0 when closed. |
| `apiversion`, `swversion` | string | p4's version. |
| `whitelist` | object | Empty: deCONZ v2 lists every API key here, p4 lists none. |

### Open or close joining, unlock the gateway

`PUT /api/<apikey>/config`

Opens the network for joining for a number of seconds, or closes it with 0. Unlike deCONZ v2, only the gateway opens, not its routers, so a new device has to join within reach of the gateway.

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

The answer gives back the seconds as sent. A success means the gateway has asked the network to open or close. No REST call or event tells how many seconds are left, so a client that shows a countdown keeps its own.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object. |
| 400 | 5, `missing parameters in body` | The body has no `permitjoin`. |
| 400 | 7, `invalid value, <value>, for parameter, permitjoin` | `permitjoin` isn't a whole number from 0 to 254, such as `300`, `"60"` or `true`. `<value>` is what was sent, at most 16 characters of it. |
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
| 403 | 1, `unauthorized user` | The API key isn't known. `GET /api/config`, without an API key, gives this too. |
| 404 | 4, `method, <method>, not available for resource, <path>` | A method other than GET, PUT or PATCH on `/config`, such as `POST`, or other than GET on a path below it. |
| 404 | 3, `resource, <path>, not available` | A GET of a path below `/config`, such as `/config/whitelist`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [/devices](devices.md): the devices that joined.
- Getting an API key: `POST /api`, as in deCONZ v2.
- [rest](../modules/rest.md): how the server answers these calls.
