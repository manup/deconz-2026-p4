# /config

## Overview

`/config` opens the Zigbee network so new devices can join, and closes it again. It has one call.

## Calls

### Open or close joining

`PUT /api/<apikey>/config`

Opens the network for joining for a number of seconds, or closes it with 0. Unlike legacy deCONZ, only the gateway opens, not its routers, so a new device has to join within reach of the gateway.

**Origin**: legacy

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `permitjoin` | number | How many seconds joining stays open, a whole number from 0 to 254. 0 closes it now. A new PUT replaces the time left. Legacy deCONZ takes larger values too; here they give error 7. |

Other keys in the body are ignored.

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

`address` is the path the error is about, such as `/config/permitjoin`. `type` is legacy deCONZ's error number.

Besides a call's own errors:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The key isn't known. `GET /api/config`, without a key, gives this too. |
| 404 | 4, `method, <method>, not available for resource, <path>` | A method other than PUT on `/config`, such as `GET /api/<apikey>/config`, or other than GET on a path below it. |
| 404 | 3, `resource, <path>, not available` | A GET of a path below `/config`, such as `/config/whitelist`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [/devices](devices.md): the devices that joined.
- Getting a key: `POST /api`, as in legacy deCONZ.
- [rest](../modules/rest.md): how the server answers these calls.
