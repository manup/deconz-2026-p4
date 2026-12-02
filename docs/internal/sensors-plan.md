# /sensors on top of /devices

The owner, 2026-11-27: "lets plan to make more feature parity for a public release. the
rest-api should support sensors rules and schedules as well, for sensors in the same
manner as lights layered on top of /devices". Rules and schedules are `rules-plan.md`.

So: deCONZ v2's `/sensors` served as a face of `/devices`, as `/lights` is (`lights-plan.md`).
A route reads its sensor by deCONZ v2's id, finds the sub-device, and answers from its items
in deCONZ v2's words; a write becomes the sub-device's item writes or a request. Nothing
below the route knows `/sensors`. **After reading** you know what deCONZ v2 serves, how p4
maps it, what is the owner's to decide, and the order it is built in.

## 1. What deCONZ v2 does

`rest_sensors.cpp`, about 3 600 lines, a third of them per device (§5). deCONZ v2 is de_web
`ebb7216`.

| Call | deCONZ v2 |
| --- | --- |
| `GET /sensors`, `GET /sensors/<id>` | every sensor, or one, by its id or a uniqueid of 26 characters or more; deleted ones and those without a modelid left out; 304 against its ETag |
| The object | its public items, `attr/` ones at the top, `cap/` as `capabilities`, `state` and `config` by prefix; `ep` when it has one, `mode` for a switch's only, no `reachable` for a ZGP sensor; the device's items merged where set (not `state/reachable`, `ddf_hash`, `ddf_policy`); `lastupdated` `"none"` or `yyyy-MM-ddTHH:mm:ss.zzz`; `lastseen` and `lastannounced` the device's creation time while unset |
| `PUT /sensors/<id>` | `name` (1 to 32 characters, a name event), `mode` (SYMFONISK's 1 or 4), `config` handed on; `attr/` keys not modifiable (8), others not available (6) |
| `PUT /sensors/<id>/config` | one answer per key, 200 even for errors: not available (6), read only (8), invalid value (7), no branch (608). Some keys stored only (`on`, `tholddark`, `tholdoffset`, `lat`, `long`, `sunriseoffset`, `sunsetoffset`, `offset`, `group`), others a DDF state change, others hard-coded ZCL or Tuya tasks; set at once, before any device's answer |
| `PUT /sensors/<id>/state` | a CLIP sensor's state items, but the derived `lux`, `dark`, `daylight`; a device's sensor `buttonevent` alone, other keys skipped with 200 |
| `POST /sensors` | no body: a search, as permitjoin; a body: a CLIP sensor of 18 types, six keys required (5), a type not CLIP 501, 1000 sensors 502, a uniqueid known 100 |
| `GET /sensors/new` | what the search found, and `lastscan` |
| `DELETE /sensors/<id>` | the sensor deleted (its row removed) and its `deleted` event sent, then `reset` read; `reset: true` asks the device to leave, ten tries |
| Ids | `sensors.sid`, by the sensor's uniqueid `mac-ep-cluster`; a new one above the largest id below 1000, never filling a gap, nor an id a rule's condition names; a re-joined device's sensor a new id (the row was removed) |
| Daylight | made at the start when missing: `PHDL00` of Philips, `<gw mac>-01`; `config` `lat`, `long`, `sunriseoffset` 30, `sunsetoffset` -30, `configured`; `state` `daylight`, `dark`, `status`, `sunrise`, `sunset`, every 10 s, events on change |
| Events | `changed` of `r: "sensors"`, one per prefix (`state`, `config`, `attr`, `capabilities`), the whole prefix with `websocketnotifyall`; `buttonevent` and `rotaryevent` sent on every set, the others on change; `added` while a search or joining is open; `deleted` |
| zll.db | `sensors`: `sid`, name, type, modelid, manufacturername, uniqueid, swversion, `state` and `config` as JSON, fingerprint, deletedState, mode, lastseen, lastannounced; written on most changes |

## 2. What clients read

Home Assistant's library (`pydeconz` 120, as `lights-plan.md` §5 read it), 2026-11-27: a
sensor's `state` and `config` must be objects; `config.reachable` is taken as true when
absent, `config.on`, `config.battery`, `state.lowbattery`, `state.tampered` as absent when
absent; each type reads its own state key (`buttonevent` of a `ZHASwitch`, `dark` and
`daylight` of `Daylight`, …). CLIP sensors are off in Home Assistant by default. It reads
neither rules nor schedules. Phoscon's app, which writes rules for switches, has no
public source.

## 3. The shape

- **An id table in the model**, as lights': deCONZ v2's `sensors.sid` read at the start by
  uniqueid, a new sensor's drawn as deCONZ v2's `getFreeSensorId` draws it and written back,
  so deCONZ v2 and every client keep their ids. A sensor is a sub-device whose DDF
  says `restapi` `/sensors` (392 DDFs of the corpus have one).
- **The object from its items**, by the writer `/lights` uses, made common to both:
  `rest_lights.c`'s object of a resource becomes `rest_resource_json.c`, its per-face
  differences (`lastupdated`'s form, `mode`, `ep`, `hascolor`) a table, not two copies.
- **A config write is an item write.** Each key of `PUT …/config` is the sub-device's
  item: one with a DDF write function a request, as `/lights` state is
  (`state-change-parity.md`); one without, stored only, set at once. Which is which is
  the DDF's and the item files', never a name in C (`layers-plan.md` §2). deCONZ v2's keys
  that are C for a vendor (§5) are served once their DDFs write them, as the owner's
  rule for vendors asks (`ddf-quirks.md`).
- **Events deCONZ v2's**, from the model's item events: `changed` per prefix, a state one on
  every set of a state item, as each stamps `state/lastupdated` in deCONZ v2, so a repeated
  `buttonevent` is told; config and attr ones on a change.
- **Virtual sensors** (CLIP, Daylight) are resources without a device, which the model
  holds as `layers-plan.md` §1 says it will ("a virtual sensor"); Daylight's state a
  behaviour's, from the sun's times at `lat` and `long` (deCONZ v2's `daylight.cpp`).

## 4. Questions for the owner

1. **The `sensors` table in a zll.db without one.** p4 reads deCONZ v2's older tables but
   never makes `sensors` (`model_keep.c`); `nodes` it makes, with deCONZ v2's columns, for
   lights' ids. Proposed: the same for `sensors`, so a sensor's id survives in a file
   deCONZ v2 never had, and deCONZ v2 reads p4's file back.
2. **Virtual sensors kept where?** Proposed: in `sensors` as deCONZ v2 keeps them (`state`
   and `config` as JSON), since the owner's "the dev_resource_items and resource_items
   tables … are the more modern approach" (`keep-parity.md`) speaks of a device's items,
   and a CLIP sensor has no device.
3. **`DELETE /sensors/<id>` of a device's sensor.** p4 deletes a device whole
   (`delete-plan.md`); deCONZ v2 deletes the one sensor, which comes back with a new id when
   the device joins again. Proposed: `reset: true` as `DELETE /devices/<uniqueid>`;
   without it, the sensor's row deleted and the sub-device hidden until its device joins
   again, as deCONZ v2's comes back.
4. **A switch on the bench.** None of the bench's devices sends `buttonevent`; the sim's
   RODRET does. A switch paired on network 12 would hold step 3 on air.

The owner's answers, 2026-11-27: of 1, "yes"; of 2, "for now yes"; of 3, "ok"; of 4,
"I'll join some switches but later in 2 days or so". So p4 makes `sensors` with deCONZ v2's
columns where it is not, keeps virtual sensors there, and deletes a sensor as proposed.

## 5. Later, per device

deCONZ v2's C for single products in `rest_sensors.cpp`: Tuya thermostats (`HY369`, `GS361A`,
`BRT-100`, …: offset, heatsetpoint, mode, preset, locked, windowopen), the NAS-AB02B0
siren, Tuya's thresholds, Eurotronic's double heatsetpoint write, Danfoss, eCozy,
Legrand's cable outlet, TRÅDFRI motion's duration, `lumi.motion.agl04`'s delay, EMIZB-1,
Develco's pulse configuration, Ubisys J1, SYMFONISK's mode, the thermostat schedule
(`/config/schedule/Wbbb`), `/sensors/<id>/data`. Each a DDF's write, or a quirk, when its
device asks for it, never C of p4's (the owner, 2026-12-02: "no device specif code in C code
base"); what deCONZ v2 does for every sensor apart from a model is `homebridge-plan.md` step 9.

## 6. Steps

Each with its suites, green in the three builds, and its rows in `http-parity.md` and
`keep-parity.md`.

1. Ids: `sensors.sid` read, kept, a new sensor's drawn and written (`unit.model_keep`,
   `unit.model_sensor`, `sim.model`).
2. `GET /sensors`, `GET /sensors/<id>`, and `sensors` in `GET /api/<key>`; the common
   object writer, `/lights` unchanged by it (`unit.rest_sensors`, `unit.rest_lights`,
   `integration.rest_actor`).
3. The events of sensors: `changed` per prefix, a set item's event where its file says,
   `added`, `deleted` (`unit.rest_sensors` events, `sim.model` switch).
4. `PUT /sensors/<id>` name, `PUT /sensors/<id>/config`: stored keys and DDF writes
   (`unit.rest_sensors`, `unit.model` config writes).
5. `PUT /sensors/<id>/state` `buttonevent`; `POST /sensors` without a body and
   `GET /sensors/new` (`integration.rest_actor`).
6. Virtual sensors, after §4's answers: CLIP made, written and deleted; Daylight
   (`unit.model_virtual`, `unit.daylight`, `unit.rest_sensors`).
7. `DELETE /sensors/<id>`, after §4.3.

Step 1 built 2026-11-27: lights' and sensors' ids one table of each kind
(`model_rest_id.h`), `sensors` read, made and written (`keep-parity.md`, a sensor's id and
name). On the bench (f03ee9c): deCONZ v2's four rows of two devices kept their ids, no row more;
the seven sensors deCONZ v2 never had got 6 to 12, after its largest.

Step 7 built 2026-11-27: `DELETE /sensors/<id>` of a device's sensor, alone or, with a
reset, its device (`http-parity.md` /sensors). Every step of this plan is built; §5's
per-device keys are left for their DDFs.

Step 6 begun 2026-11-27: virtual sensors read (6a), each type a resource file of
`devices/generic/resources/` (`"virtual": true`), deCONZ v2's rows restored into the model's
table of them (`model_virtual.h`) by their type, served by `/sensors` (`keep-parity.md`, a
virtual sensor's row). 6b the same day: a CLIP sensor made, written and deleted, its row merged into
(`keep-parity.md`), its events held by `integration.rest_actor`, which also holds the
coalesced event path. 6c the same day: the Daylight sensor made where deCONZ v2 left none and
reckoned every 10 s from suncalc's times (`core_daylight.h`), its `modelid`, `manufacturername` and
`swversion` its resource file's (the owner, 2026-11-27: "the c code shouldn't know about Busch
Jaeger or vendors", `layers-plan.md`).

Step 5 built 2026-11-27: `PUT /sensors/<id>/state`'s `buttonevent`, `POST /sensors` of no
body and `GET /sensors/new`.

Step 4 built 2026-11-27: `PUT /sensors/<id>` and `/config` (`http-parity.md` /sensors), a
config key by its item: written to the device, the device's, or set and kept.

Step 3 built 2026-11-27 (`http-parity.md` /sensors): the changed events, and `added` and
`deleted`, a light's too. On the bench (5cd7c00), one event a frame of each sensor, its
values the frame's: the light sensor's `lightlevel` and `lux` together, the SML001's
`measured_value` and `temperature` together; light 5 one event a report as it moved.

Step 2 built 2026-11-27: `GET /sensors`, `GET /sensors/<id>` and `sensors` in
`GET /api/<key>`, the object written by `/lights`' code made common
(`rest_resource_json.h`, `http-parity.md` /sensors).

A client that lists sensors and follows them, as Home Assistant does, needs steps 1 to 3;
one that configures them step 4; rules on switches and CLIP flags (`rules-plan.md`) steps
5 and 6.
