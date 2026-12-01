# /lights on top of /devices

The owner, 2026-11-25: "how complex would it be to support /lights ? ideally this would be
mapped on top of /devices so the same logic could be reused". And, of the questions this
raised: "im not sure for the changed event, do as you suggest for now", "transiontime is
just a parameter for a command like brightness", and of `alert` and the effects: "same in
the end these are commands which end up being ZCL commands" (`state-change-parity.md` §5,
§8).

So: deCONZ v2's `/lights` served as a face of `/devices`. A route reads its light by deCONZ v2's
id, finds the sub-device, and turns its body into one `/devices` request; the request runs
as every command does (`ddf-commands.md`, `state-change-parity.md` §7), and the route
answers in deCONZ v2's words. Nothing below the route knows `/lights`.

## 1. What deCONZ v2 does

`rest_lights.cpp`, about 4 100 lines, most of them per device: window coverings, Tuya,
warning devices and door locks have state setters of their own beside the light's.

| Call | deCONZ v2 |
| --- | --- |
| `GET /lights`, `GET /lights/<id>` | every light, or one: `state`, `name`, `type`, `modelid`, `manufacturername`, `uniqueid`, `swversion`, `etag`, `hascolor`, `capabilities`, `config`, `lastannounced`, `lastseen`, from the light's items |
| `PUT /lights/<id>/state` | `on`, `bri`, `ct`, `xy`, `hue`, `sat`, `bri_inc`, `ct_inc`, `hue_inc`, `sat_inc`, `alert`, `effect`, `colorloopspeed`, `transitiontime`, `toggle`; one success per key (`/lights/<id>/state/on`), the good keys run when others fail |
| `PUT /lights/<id>` | `name` |
| `PUT /lights/<id>/config` | startup values, `bri/min` and `bri/max`, `couple_ct`, `execute_if_off` and the like |
| `POST /lights`, `GET /lights/new` | joining opened, and what joined since |
| `DELETE /lights/<id>`, `…/groups`, `…/scenes` | the light deleted, or taken out of every group or scene |
| Ids | `nodes.id`, text of a number, kept in zll.db by the light's uniqueid (`nodes.mac`); a new light gets the lowest id no row has, a deleted row's included (`getFreeLightId`, `database.cpp`) |
| Events | `changed`, `added`, `deleted` of `r: "lights"` on the event stream, whose port `GET /config` names as `websocketport` |

## 2. The shape

- **An id table in the model**, deCONZ v2's ids read from `nodes` at the start, a new light's
  drawn as deCONZ v2 draws it and written back, so deCONZ v2 and every client keep their
  ids. A light is a sub-device whose DDF says `restapi` `/lights` (`isLight`, already
  compiled).
- **A light's object from its items**, a table of names and sources as `/devices`' top
  (`rest_devices.c`): no copy, read from the model as every answer is.
- **A body into commands**: each key of `PUT …/state` is a command of the sub-device,
  `transitiontime` a parameter of each that takes one, the whole body one request. The
  route checks every key first; deCONZ v2 runs the good ones when others fail, and so does
  the route, its answer a success or an error per key.
- **Commands as files**: `xy`, `hue_sat`, `bri_inc`, `ct_inc`, `alert`, `effect` beside
  `on`, `bri` and `ct` in `devices/generic/commands/`, each a ZCL command with its
  parameters; one without a target ends when its frame is confirmed.
- **A failed change** falls back to the last value heard, and a `changed` event says so
  (`state-change-parity.md` §8, the owner's "for now").
- **The event stream deCONZ v2's**: the model's item changes as deCONZ v2's `changed` events of
  `lights`, on the HTTP port's WebSocket, which `GET /config`'s `websocketport` names.

## 3. Steps

Each with its suites, green in the three builds, and its parity rows.

1. Ids: read, kept, a new light's drawn and written (`unit.model_keep`, `sim.model`).
2. `GET /lights` and `GET /lights/<id>` (`unit.rest`, `integration.rest_actor`).
3. `PUT /lights/<id>/state` for `on`, `bri`, `ct`, `toggle`, `transitiontime`; deCONZ v2's
   answers per key (`unit.rest`, `sim.model` commands).
4. The event stream for lights, and `GET /config` as far as clients need it to find it.
5. Colour and the rest of a light's state: `xy`, `hue`, `sat`, the steps, `alert`,
   `effect`, `colorloopspeed`, each a command file.
6. `PUT /lights/<id>` (name, *built 2026-12-01*), `POST /lights` and `GET /lights/new`, `PUT …/config`
   (*built 2026-11-30*, `homebridge-plan.md` step 3).
7. Later: window coverings, Tuya, warning devices, door locks; `DELETE /lights/<id>` and
   its groups and scenes once `/groups` and scenes are served. Window coverings and warning
   devices *built 2026-11-30*, by generic commands (`homebridge-plan.md` step 4).

A client that lists and switches lights needs steps 1 to 3; one that follows them, as Home
Assistant does, needs step 4 too. Which `GET /config` fields such a client reads is to be
checked before step 4 is built, as a partial `/config` a client refuses is worse than none.

## 4. Where it stands, 2026-11-25

Steps 1 to 3 are built on `feature/lights` (`keep-parity.md`, `http-parity.md` /lights):
deCONZ v2's ids read, drawn and written; `GET /lights` and `GET /lights/<id>`; `PUT …/state`
for `on`, `bri`, `ct` and `transitiontime`. deCONZ v2's `setLightState` has no `toggle`, so it
is not among them. Step 4 waits for the owner.

Step 4 built 2026-11-26 (63dcc55, 37ebbce, c23b553): `PUT /config`'s unlock and the web app's
Gateway figure, as the owner chose ("the unlock can be done with a webapp unlock gateway
button thats also how the phoscon app does it"); `GET /config` and `GET /api/<key>`;
deCONZ v2's event stream with lights' changed events. On the bench a WebSocket on `/` got
bulb 5's state events as it moved to a brightness and back.

The owner, 2026-11-25, on what step 3 left open: of a light's `state/reachable`, which
nothing sets yet, "the state reachable is quite important, from my wish list this is one
where I'd like a cascade, the sub resources don't really need that item but should get the
value directly from the parent (device resource) … I'm not sure whats the best approach yet
so we have to plan first" (`item-definitions.md` §7); of the etag, "fine as long as it's
simple and actually changes when a item or resource is changed"; of step 4, "yes check
whats needed".

## 5. What Home Assistant needs (step 4)

Read from its deCONZ library's source (`pydeconz` 120, which Home Assistant pins) and the
integration's, 2026-11-25. Phoscon's app has no public source.

- **A key**: `POST /api`, deCONZ v2's error 101 until the gateway is unlocked. p4 makes keys
  only from its own host, so a Home Assistant elsewhere needs deCONZ v2's unlock (the link
  button, `PUT /config {"unlock": <s>}`) or the web app's.
- **Setup reads `GET /api/<key>/config` for `bridgeid`** (12 hex digits), then at every
  start **one `GET /api/<key>`**, the whole state: `config`, `groups`, `lights` and
  `sensors` all present (each may be `{}`), ids that parse as integers, every group with
  `state` and `scenes`. `config` must have `websocketport`, or no WebSocket is opened.
- **A light needs `state.reachable` and `state.on`**; its features follow which state keys
  it has; a key of no value is better left out than `null` (`"xy": null` breaks the light
  platform, `"effect": null` turns the effect feature on). Its uniqueid has seven colons,
  as p4's have. `etag` is never read.
- **No optimistic state**: Home Assistant shows a change only when the WebSocket's
  `changed` event of the light comes (`{"e": "changed", "r": "lights", "id", "state"}`), its
  own PUTs' too; only `state`, `config` and `name` are taken from it, of a light it knows.
- **The WebSocket**: `ws://host:<websocketport>/`, JSON text frames, pings answered; no
  header of an API version is sent. After a reconnect the state is not read again.
- Discovery (optional) goes through Phoscon's cloud or SSDP, never `/api/config`.

So step 4 grows: `GET /api/<key>` and `GET /api/<key>/config` with `bridgeid` and
`websocketport` (the HTTP port, as p4 serves its WebSocket there), empty `groups` and
`sensors`, the deCONZ v2 stream's `changed` events of lights, and a way to unlock key making.
`state.reachable` comes with the cascade (`item-definitions.md` §7), built 2026-11-26 (80bed60) and run on the bench: an absent plug's light turned unreachable through it.

Step 5 built 2026-11-29 (the owner: "Let's proceed with lights and color modes"): `xy`, `hue`,
`sat`, `bri_inc` with `wrap`, `ct_inc`, `effect` `none` and `colorloop` with `colorloopspeed`,
and `alert`, each a generic command (`xy`, `hue`, `sat`, `hs`, `colorloop`, `bri/step`,
`bri/stop`, `ct/step`, `ct/stop`, `identify`, `identify/effect`; `bri/on` and `off/effect` where
the light's capabilities ask) as deCONZ v2's tasks send them, in deCONZ v2's order and with its
answers (`http-parity.md` /lights); a light named by its uniqueid too. Left: the vendors' effects,
`gradient` and `music_sync` (DDF commands of their own), `speed`, `ontime`, and the same keys of
a group's `action`.

The rename of step 6 built 2026-12-01, for the web app's panel: `PUT /lights/<id>` with `name`, as
deCONZ v2's `setLightAttributes` answers it, the name kept in the light's `attr/name` row and its
`nodes` row, which deCONZ v2 reads (`keep-parity.md`); its `powerup`, `reverse` and `calibration`
not served (`http-parity.md` /lights).
