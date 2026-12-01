# /alarmsystems

## Overview

The gateway has one alarm system, id 1, named `default` until it is renamed. A client arms it by a code, in one of three modes: away, stay or night. Keypads arm it too. While it is armed, a device added to it can set it off.

Once armed, the system counts down the exit delay of its mode, and only then watches its devices. A device that sets it off starts the entry delay. After that, the system is in alarm for the trigger duration, and then armed again. Disarming, or arming in another mode, starts an exit delay from any phase. The figure shows these phases and the state events they send:

![A state machine of six phases. Arming by the code leads from disarmed to exit_delay, then for one tick to arming_<mode>, then to armed_<mode>. armed_<mode> is highlighted, as the one phase that watches the devices. An exit delay begun by disarming ends in disarmed. A device of the mode's mask sets the armed system off: entry_delay follows, then in_alarm for the trigger duration, then armed again. Disarming or another mode, by the code, begins the exit delay again from armed, entry_delay or in_alarm. Under the machine, the state events of an arm: seconds_remaining counts a delay down a second at a time, from the delay, then two short of it, to 0.](../images/alarm-phases.png)

The delays are those of the mode, taken when the mode is set.

A zll.db that deCONZ v2 kept is read as it is, the code included. The calls answer as deCONZ v2 does ([coverage](../rest-api.md)), with a few fixes noted below. These are the paths, each with its methods:

![A tree of the paths rooted at /api/<apikey>/alarmsystems, each with its method beside it. GET on /alarmsystems returns the system by its id. GET on /alarmsystems/<id> returns it, PUT renames it. PUT on /config sets its code and delays. PUT on /disarm, /arm_stay, /arm_night and /arm_away arms or disarms it by its code. PUT on /device/<uniqueid> adds a device, DELETE removes it. All paths are deCONZ v2's.](../images/api-alarmsystems-paths.png)

## Calls

### Get the alarm systems

`GET /api/<apikey>/alarmsystems`

The system by its id.

**Example**

```http
GET /api/<apikey>/alarmsystems HTTP/1.1
Host: localhost:8080
```

```json
{"1": {"config": {"armed_away_entry_delay": 120, "armed_away_exit_delay": 120, "armed_away_trigger_duration": 120,
                  "armed_night_entry_delay": 120, "armed_night_exit_delay": 120, "armed_night_trigger_duration": 120,
                  "armed_stay_entry_delay": 120, "armed_stay_exit_delay": 120, "armed_stay_trigger_duration": 120,
                  "armmode": "disarmed", "configured": true, "disarmed_entry_delay": 0, "disarmed_exit_delay": 0},
       "devices": {"00:15:8d:00:01:aa:bb:cc-01-0501": {"armmask": "none"},
                   "00:17:88:01:02:00:21:f4-02-0406": {"armmask": "AS"}},
       "name": "default",
       "state": {"armstate": "disarmed", "seconds_remaining": 0}}}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `config.armmode` | string | The mode asked for: `disarmed`, `armed_stay`, `armed_night` or `armed_away`. |
| `config.configured` | bool | A code is set. Without one, every arm is refused. |
| `config.<mode>_entry_delay` | number | Seconds from a device setting it off to the alarm, 0 to 255. 120 for the armed modes and 0 for `disarmed` unless set. |
| `config.<mode>_exit_delay` | number | Seconds from arming to armed, 0 to 255. Disarming takes `disarmed_exit_delay`. |
| `config.armed_<mode>_trigger_duration` | number | Seconds in alarm, 0 to 255, before the system is armed again. |
| `devices` | object | Each device added, by its uniqueid, with its `armmask`: the modes it sets the system off in, `A`, `S` and `N`, or `none` for a keypad. |
| `name` | string | Up to 32 characters. |
| `state.armstate` | string | Where the system is: `disarmed`, `exit_delay`, `arming_away`, `arming_stay`, `arming_night`, `armed_away`, `armed_stay`, `armed_night`, `entry_delay` or `in_alarm`. |
| `state.seconds_remaining` | number | The seconds left of the exit or entry delay; 0 otherwise. |

A system the gateway made is `disarmed` from the start; deCONZ v2 shows `not_ready` until its first arm.

### Get the alarm system

`GET /api/<apikey>/alarmsystems/1`

The system, as in the list.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /alarmsystems/<id>, not available` | The id isn't 1. |

### Rename it

`PUT /api/<apikey>/alarmsystems/1`

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `name` | string | 1 to 32 characters. |

**Example**

```http
PUT /api/<apikey>/alarmsystems/1 HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 16

{"name": "Haus"}
```

```json
[{"success": {"/alarmsystems/1/name": "Haus"}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object with a key. |
| 400 | 7, `invalid value, <name>, for parameter, name` | The name is empty or longer than 32 characters. deCONZ v2 answers 404. |
| 404 | 6, `parameter, <key>, not available` | Any key but `name`. Nothing is set then. |
| 404 | 3, `resource, /alarmsystems/<id>, not available` | The id isn't 1. |

### Set its code and delays

`PUT /api/<apikey>/alarmsystems/1/config`

Every key is checked before any is set. The answer has a success for each key, in the order of their names.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `code0` | string | The code, 4 to 16 characters. It is kept hashed, as deCONZ v2 keeps it. Its success is `config/configured`. |
| any delay of the fields above | number | 0 to 255 seconds. |

`armmode`, `configured` and `alarmsystemid` can't be set.

The code itself is never kept. The gateway keeps a key derived from it, together with the salt and the parameters it was derived with:

![Two rows of boxes with a string of six fields between them. In the top row the code is set. The code sent and 16 random octets of salt go into scrypt with N 1024, r 8 and p 16, which gives a key of 64 octets. The key is written with the parameters and the salt as one string: $scrypt, $N=1024, $r=8, $p=16, the salt in 22 characters and the key in 86. In the bottom row the code of an arm is checked. It goes into scrypt again, with N, r, p and the salt read back from the string. The key this gives is compared with the kept key. The highlighted verdict says that the same key means the system's code.](../images/api-alarm-code.png)

A check reads the parameters and the salt from the kept string, so a code set in deCONZ v2 works in p4, and the other way round.

**Example**

```http
PUT /api/<apikey>/alarmsystems/1/config HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 46

{"code0": "1234", "armed_away_exit_delay": 30}
```

```json
[{"success": {"/alarmsystems/1/config/armed_away_exit_delay": 30}},
 {"success": {"/alarmsystems/1/config/configured": true}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object with a key. |
| 400 | 7, `invalid value for parameter, code0` | The code is shorter than 4 or longer than 16 characters. The answer leaves the code out; deCONZ v2 repeats it. |
| 404 | 6, `parameter, <key>, not available` | A key that is no delay, `armmode`, `configured` and `alarmsystemid` among them. |
| 503 | 7, `invalid value, <value>, for parameter, <key>` | A delay that isn't a number from 0 to 255. A delay set to the value it has is a success; deCONZ v2 answers this error. |
| 503 | 901, `internal error, failed to set code, occured` | The gateway found no OpenSSL 3 or 4 to hash the code with. |

### Arm or disarm it

`PUT /api/<apikey>/alarmsystems/1/disarm`, `/arm_stay`, `/arm_night`, `/arm_away`

Arms the system in a mode, or disarms it, by its code. A new mode starts its exit delay. The system is then in `exit_delay`, in `arming_<mode>` for a second, and then in `armed_<mode>`. Disarming passes through `exit_delay` too, for `disarmed_exit_delay` seconds. Asking for the mode it has changes nothing.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `code0` | string | Required. The system's code. |

**Example**

```http
PUT /api/<apikey>/alarmsystems/1/arm_away HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 17

{"code0": "1234"}
```

```json
[{"success": {"/alarmsystems/1/config/armmode": "armed_away"}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object with a key. |
| 400 | 5, `missing parameter, code0` | There's no `code0`. |
| 400 | 7, `invalid value for parameter, code0` | The code isn't the system's, or no code is set. The answer leaves the code out. |

### Add a device

`PUT /api/<apikey>/alarmsystems/1/device/<uniqueid>`

Adds a sensor or a light by its uniqueid. A device is added once, whichever of its sub-devices is named: another of its uniqueids changes its arm mask and keeps its first uniqueid.

A keypad, a sensor whose endpoint sends IAS ACE, needs no parameter, so its body may be `{}`.

Any other device needs an arm mask. It sets the system off when the system is armed in a mode of its mask and one of its items does what deCONZ v2 counts:

- a sensor's `state/presence`, `state/open` or `state/vibration` set true
- any `state/buttonevent`
- a light's `state/on` turned true

A keypad given a mask sets the system off by its Emergency, Fire and Panic. The grid shows five devices and the modes in which each of them sets the system off:

![A grid. Five added devices run down the left, each with the item that counts and its arm mask. There is a column for each armed mode, away, stay and night, and one for every other phase. A door contact of mask AS sets the system off by state/open set true, in away and in stay. A motion sensor of mask A sets it off by state/presence set true, in away. A switch of mask N does so by any state/buttonevent, in night. A light of mask A does so by state/on turned true, in away. A keypad of mask none never sets it off, not by its Emergency, Fire or Panic either. In every other phase, the delays, in_alarm and disarmed, no device sets it off. The away column is highlighted, as when the system is armed away.](../images/api-alarm-mask.png)

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `armmask` | string | The modes: `A` away, `S` stay, `N` night, in any order, such as `"AS"`. Required but for a keypad. |
| `trigger` | string | Taken but neither kept nor used, as in deCONZ v2. |

**Example**

```http
PUT /api/<apikey>/alarmsystems/1/device/00:17:88:01:02:00:21:f4-02-0406 HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 19

{"armmask": "AS"}
```

```json
[{"success": {"added": "/alarmsystems/1/device/00:17:88:01:02:00:21:f4-02-0406"}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't JSON. |
| 400 | 5, `missing parameter, armmask` | No arm mask for a device that is no keypad. deCONZ v2 answers 404. |
| 400 | 7, `invalid value, <mask>, for parameter, armmask` | A mask of anything but `A`, `S` and `N`. deCONZ v2 answers 404. |
| 404 | 3, `resource, /alarmsystems/1/device/<uniqueid>, not available` | No sensor or light has the uniqueid, or a device that is no keypad was sent without parameters. |
| 503 | 901, `internal error, the alarm system's devices are full` | 64 devices are added already. |

### Remove a device

`DELETE /api/<apikey>/alarmsystems/1/device/<uniqueid>`

Removes the device, by any of its sub-devices' uniqueids.

```json
[{"success": {"removed": "/alarmsystems/1/device/00:17:88:01:02:00:21:f4-02-0406"}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /alarmsystems/1/device/<uniqueid>, not available` | The device isn't in the system. |

### Make an alarm system

`POST /api/<apikey>/alarmsystems` answers 501 without a body, as in deCONZ v2.

## Events

A `changed` event on the event stream for each change, with the whole group the change is in: `state`, every second of a delay among them; `config`; or `attr`, the system's `id` and `name`.

```json
{"e": "changed", "id": "1", "r": "alarmsystems", "state": {"armstate": "exit_delay", "seconds_remaining": 29},
 "t": "event"}
```

## Keypads

A keypad added to the system arms it with the Arm command of IAS ACE, by the system's code. It is answered with the mode, or with `invalid_code`, `already_disarmed` or `not_ready`. Its Get Panel Status is answered with the system's state and the seconds left in a delay. In alarm, it reports an emergency. A keypad that isn't added is answered `not_ready`, to an Arm and to a Get Panel Status. Its Emergency, Fire and Panic set the system off as any device of its arm mask does.

These two answers are all a keypad hears back. What it shows is set as its own items, with no frame sent:

![A sequence between a keypad, the gateway and the event stream. The keypad sends Arm with the code. The gateway checks the code and begins the exit delay. It tells this as changed events of the alarm system and of the keypad, whose panel and action are set as its own items, with no frame sent. Then the keypad gets its Arm Response: armed_away, or a refusal. A Get Panel Status is answered with the phase and the seconds left. A Panic is not answered. It sets the keypad's action, and it sets the system off only while the system is armed in a mode of the keypad's mask. The two responses are highlighted as all the keypad hears back.](../images/api-alarm-keypad.png)

The name of each Arm Response, or `emergency`, `fire` or `panic`, becomes the keypad's `state/action`. Its `state/panel` and `state/seconds_remaining` mirror the system's state. deCONZ v2 also takes an Arm night or away from a keypad for an emergency; p4 doesn't.

## Errors

Errors come as a list, one entry for each:

```json
[{"error": {"address": "/alarmsystems/1", "description": "missing parameter, code0", "type": 5}}]
```

`address` is the path or the key the error is about. `type` is deCONZ v2's error number.

Besides a call's own errors:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The API key isn't known. |
| 404 | 3, `resource, /alarmsystems/<id>, not available` | Any call of an id that isn't 1. |
| 404 | 4, `method, <method>, not available for resource, <path>` | A method a path doesn't take, such as `DELETE /alarmsystems/1`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [REST API coverage](../rest-api.md): every resource and what p4 serves of it.
- [/sensors](sensors.md): a keypad's `state/panel`, `state/seconds_remaining` and `state/action`.
- [rest](../modules/rest.md): how the server answers these calls.
