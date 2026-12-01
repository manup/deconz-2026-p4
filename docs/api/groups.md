# /groups

## Overview

`/groups` lists the gateway's groups by their ids and shows each one. A client can make a group, rename it and choose its lights, switch all its lights at once, and make, store, recall and delete its scenes. Every path starts with `/api/<apikey>`.

A group is a Zigbee group. Its id is its group address, and each light keeps its own list of the groups it is in. The gateway sends a light Add Group or Remove Group when a client changes the group's lights, and checks now and then that each light still has its groups. A switch of the group is one message to the group's address, which every light in it hears. Afterwards, the gateway reads back what each light did.

These are the paths, each with its methods:

![A tree of the paths rooted at /api/<apikey>/groups, each with its method beside it. GET on /groups returns every group by its id, POST on it makes a group. GET on /groups/<id> returns one group, /groups/0 the All group; PUT changes its name, lights, class and hidden; DELETE deletes it. PUT on /groups/<id>/action switches its lights at once. GET on /groups/<id>/scenes returns its scenes by their id, POST makes a scene of its lights. GET on /groups/<id>/scenes/<sid> returns one scene with each light's state, PUT renames it, DELETE deletes it. PUT on …/store takes its lights' state anew, PUT on …/recall recalls it, next and prev too. All paths are deCONZ v2's.](../images/api-groups-paths.png)

The calls answer as deCONZ v2 does ([coverage](../rest-api.md)).

## Calls

### List groups

`GET /api/<apikey>/groups`

Returns every group, by its id, as Get a group returns each. A deleted group and the All group are left out.

**Parameters**: none besides the API key.

**Errors**: only the shared ones.

### Get a group

`GET /api/<apikey>/groups/<id>`

Returns one group: its name, its lights, its scenes, the values of the last switch sent to it, and whether any or all of its lights are on.

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `id` | string | The group's id, as List groups gives it. `0` is deCONZ v2's All group. |

**Example**

A room of two lights, with one scene.

```http
GET /api/<apikey>/groups/3 HTTP/1.1
Host: localhost:8080
```

```json
{
  "action": {"alert": "none", "bri": 60, "colormode": "hs", "ct": 0, "effect": "none", "hue": 0,
             "on": true, "sat": 127, "scene": "1", "xy": [0, 0]},
  "class": "Living room",
  "devicemembership": [],
  "etag": "2d6b21d91bef63e6148f9ad412d823cb",
  "id": "3",
  "lights": ["5", "6"],
  "name": "Living",
  "scenes": [{"id": "1", "lightcount": 2, "name": "Evening", "transitiontime": 10}],
  "state": {"all_on": true, "any_on": true},
  "type": "Room"
}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `action` | object | The values of the last switch sent to the group, not its lights' own. `scene` is the scene recalled last. |
| `class` | string | A room's kind. Only a `Room` has it. |
| `lights` | list of strings | The ids of the lights in the group. |
| `scenes` | list | Each scene's `id`, `name`, `transitiontime` in tenths of a second, and `lightcount`. |
| `state` | object | `any_on` when one of its reachable lights is on, `all_on` when every one is. |
| `type` | string | `LightGroup`, `Luminaire`, `Lightsource` or `Room`. |

When no light in the group is reachable, both are false.

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /groups/<id>, not available` | No group has the id, or it was deleted. |

### Make a group

`POST /api/<apikey>/groups`

Makes a group at the lowest free address from 1.

**Body**

| Key | Type | Meaning |
| --- | --- | --- |
| `name` | string | Required, at most 32 characters. |
| `type` | string | `LightGroup` by default, or `Luminaire`, `Lightsource`, `Room`. |
| `class` | string | A room's kind, `Other` by default. |
| `uniqueid` | string | 11 or 14 characters, for a group of Phoscon's. |

**Example**

```http
POST /api/<apikey>/groups HTTP/1.1
Host: localhost:8080

{"name": "Living", "type": "Room", "class": "Living room"}
```

```json
[{"success": {"id": "3"}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 5, `missing parameters in body` | No `name`. |
| 400 | 7, `invalid value, <value>, for parameter, <key>` | A value of the wrong type, or out of its range. |
| 400 | 301, `group could not be created. Group table is full.` | The gateway has 128 groups. |

### Change a group

`PUT /api/<apikey>/groups/<id>`

Changes a group's name, class, lights and Phoscon's own keys. Each key answers on its own.

**Body**

| Key | Type | Meaning |
| --- | --- | --- |
| `name` | string | At most 32 characters. |
| `class` | string | A room's kind. |
| `lights` | list of strings | The group's lights after the call. Each listed light is added, each other one taken out. |
| `hidden` | bool | Phoscon's: the group isn't shown. |
| `lightsequence`, `multideviceids` | list of strings | Phoscon's own lists. |

**Example**

```http
PUT /api/<apikey>/groups/3 HTTP/1.1
Host: localhost:8080

{"lights": ["5", "6"]}
```

```json
[{"success": {"/groups/3/lights": ["5", "6"]}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 200 | 7, ` device, <id>, could not be added to group. Device does not exist.` | A listed light isn't known. Then no light is taken out, and `lights` has no success. |
| 200 | 302, ` Could not add <name> to group. Group capacity of the device is reached.` | The light is in 16 groups already. |
| 400 | 7, `invalid value, …` | A value of the wrong type. Nothing is changed. |

The success comes at once. The gateway then sends each new light Add Group on its own, and checks later that the light has kept it:

![Two lanes, light 5 and light 6, on a time line not to scale. Light 5 is sent Add Group 3 at 0 seconds and answers SUCCESS. Light 6 is sent Add Group 3 at 0.25 seconds, again at 10.25 and at 20.25, never answering, and is given up at 30.25. At its next check, within 30 minutes, each light is asked Get Group Membership: light 5 lists group 3, so nothing is done; light 6 lists group 1 but not 3, so it is sent Add Group 3 again and answers SUCCESS.](../images/api-groups-membership.png)

A light that isn't reachable is told once it is heard again. Taking a light out sends Remove Group the same way.

### Delete a group

`DELETE /api/<apikey>/groups/<id>`

Deletes the group and its scenes, and takes every light out of it.

**Example**

```json
[{"success": {"id": "3"}}]
```

**Errors**: 404, 3, for a group not known, or the All group.

### Switch a group

`PUT /api/<apikey>/groups/<id>/action`

Switches all the group's lights at once.

**Body**

| Key | Type | Meaning |
| --- | --- | --- |
| `on` | bool | On or off. |
| `toggle` | bool | `true` switches the group on when none of its lights is on, else off. |
| `bri` | number | Brightness, 0 to 255; 255 is 254. It switches the lights on. |
| `bri_inc` | number | A brightness step, -254 to 254; 0 stops a move. Not read beside `bri`. |
| `wrap` | bool | With `bri_inc`: a step past the brightest or the dimmest light becomes a whole step the other way. Ignored without `bri_inc`. |
| `ct` | number | Colour temperature in mired, taken into the lights' range. |
| `ct_inc` | number | A colour temperature step, -65534 to 65534; 0 stops a move. Its success is at `ct`, with the colour temperature it leaves. Not beside `ct`. |
| `hue` | number | Hue, 0 to 65535; sent as 65278 at most, the highest every light takes. Not sent beside `xy` or `ct`. |
| `sat` | number | Saturation, 0 to 255; sent as 254 at most. Not sent beside `xy` or `ct`. |
| `xy` | list | The CIE colour `[x, y]`, two numbers, each 0 to 1. |
| `alert` | string | `none`, `select` or `lselect` identify the lights; `blink`, `breathe`, `okay`, `channelchange`, `finish` and `stop` are Trigger Effects. |
| `effect` | string | `colorloop` starts the colour loop, `none` stops it. |
| `colorloopspeed` | number | With `effect` `colorloop`: the seconds of one loop, 1 to 255; 15 when not given. Ignored otherwise. |
| `transitiontime` | number | In tenths of a second, for every key that changes a level or a colour. |

The commands go in deCONZ v2's order, on, bri, hue and sat, xy, ct_inc, bri_inc, ct, alert, effect, with off last. A command none of the group's lights takes, such as the colour loop to lights without one, isn't sent; its key is answered as the others. Each success gives the value asked.

Each command is one message to the group's address, which every light in the group hears. Afterwards, each light that is reachable is read back, so its state shows what the light did. Here, group 3 is switched on:

![A sequence between a client, the gateway and lights 5 and 6 of group 3. The PUT of on true is answered at once. The gateway sends one On to the address of group 3, and both lights hear it. This one message is highlighted. The gateway then waits 1.4 seconds. That is the transition, which is 0 here, plus 0.4 seconds for the groupcast and 1 second more. Then it reads the state of light 5, which says on, and a changed event of the group tells any_on true and all_on false. 250 milliseconds later it reads light 6, and the next event tells both true.](../images/api-groups-action.png)

**Example**

```http
PUT /api/<apikey>/groups/3/action HTTP/1.1
Host: localhost:8080

{"on": true, "bri": 100}
```

```json
[{"success": {"/groups/3/action/on": true}}, {"success": {"/groups/3/action/bri": 100}}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't a JSON object. |
| 400 | 6, `parameter, <key>, not available` | A key deCONZ v2 doesn't take either, such as `scene`. Nothing is sent. |
| 400 | 7, `invalid value, <value>, for parameter, <key>` | A value of the wrong type, or out of range. Nothing is sent. |
| 400 | 8, `parameter, ct_inc, is not modifiable. ct was specified.` | `ct_inc` beside `ct`. Nothing is sent. |
| 400 | 5, `missing parameter to set group action` | No key that sends anything. |
| 404 | 3, `resource, /groups/<id>/action, not available` | No group has the id, or it is the All group, by `0` or by its own id. |
| 503 | 901, `Internal error, 951` | The gateway couldn't take the commands just now. Nothing is sent; ask again. |

### List a group's scenes

`GET /api/<apikey>/groups/<id>/scenes`

Returns each scene of the group, by its id: its `name`, its `lights` and its `transitiontime`. A group without scenes answers `{}`.

### Get a scene

`GET /api/<apikey>/groups/<id>/scenes/<sid>`

Returns one scene: its name, and each light's state in it.

**Example**

```json
{
  "lights": [{"bri": 254, "colormode": "ct", "ct": 383, "id": "5", "on": true, "transitiontime": 10},
             {"bri": 254, "colormode": "ct", "ct": 454, "id": "6", "on": true, "transitiontime": 10}],
  "name": "Evening",
  "state": 0
}
```

### Make a scene

`POST /api/<apikey>/groups/<id>/scenes`

Makes a scene of the group's lights as they are now. Each light that is reachable stores its own state for the scene, and the gateway keeps a copy for Get a scene. The figure shows a scene made, and then recalled:

![A sequence between a client, the gateway and lights 5 and 6 of group 3, in two framed calls. In the first, the client POSTs a scene named Evening. The gateway copies the state of each reachable light. Then it sends two messages to the address of group 3, both highlighted. The first is an empty Add Scene that carries only the transition time of the scene, 1 second. The second is Store Scene, at which each light stores what it shows. The gateway then answers with the id of the scene. In the second call, the client PUTs recall. One Recall Scene to the address of the group sends each light to its own state, and the answer comes. 2 seconds later, the transition time and 1 second more, each light is read back, 250 milliseconds apart.](../images/api-groups-scenes.png)

**Body**

| Key | Type | Meaning |
| --- | --- | --- |
| `name` | string | At most 32 characters, not the name of another scene of the group. `Scene <id>` when there is none. |
| `id` | number | 0 to 255; the lowest free one from 1 by default. |

**Example**

```json
[{"success": {"id": "1"}}]
```

**Errors**: 400, 100, `resource, /groups/<id>/scenes/<name>, already exists`, for a name or id the group has already.

### Rename a scene

`PUT /api/<apikey>/groups/<id>/scenes/<sid>` with `{"name": "Night"}`.

### Store a scene

`PUT /api/<apikey>/groups/<id>/scenes/<sid>/store`

Takes the lights' state anew into the scene. `transitiontime`, in tenths of a second, sets the scene's.

### Recall a scene

`PUT /api/<apikey>/groups/<id>/scenes/<sid>/recall`

Recalls the scene, with one message to the group's address. `next` and `prev` in place of `<sid>` step through the group's scenes from the one recalled last. Afterwards, each light that is reachable is read back.

**Example**

```json
[{"success": {"id": "1"}}]
```

### Delete a scene

`DELETE /api/<apikey>/groups/<id>/scenes/<sid>`

Deletes the scene and sends each light of the group Remove Scene.

## Events

On the event stream, a group's `changed` event tells its `state` whenever its `any_on` or `all_on` changes:

```json
{"e": "changed", "id": "3", "r": "groups", "state": {"all_on": true, "any_on": true}, "t": "event"}
```

## Errors

Every error answer is a list, as on [/sensors](sensors.md#errors). Besides a call's own errors, the shared ones apply: 403 for an API key not known, 404 for a path `/groups` doesn't have, and 503 with `Retry-After: 1` when the gateway has no room for the answer.

## Related docs

- [/lights](lights.md): each light, and its `config.groups`.
- [REST API overview](../rest-api.md): what is served of deCONZ v2's API.
- [rest](../modules/rest.md): how the server answers these calls.
