# /alarmsystems

The owner, 2026-11-30, of `homebridge-plan.md`'s gaps: "imho these are all things which we
can add, lets make a plan for it and as usual iterate on it with golden rules reviews and
bench tests". 2026-12-01, of this plan as the next step after Homebridge's own run: "ok lets
proceed as you recommend".

An alarm system is a state machine on the gateway: armed in one of three modes by a code,
it counts down an exit delay, watches the devices added to it, counts down an entry delay
when one of them fires, and is then in alarm for a while. Keypads arm it over IAS ACE,
clients over REST. **After reading** you know what deCONZ v2 does, what is kept in zll.db,
where the alarm system sits in p4's layers, which of deCONZ v2's bugs p4 is proposed to keep,
what the owner is asked, and the order it is built and tried in.

## 1. What deCONZ v2 does

`alarm_system.cpp` (765 lines), `alarm_system_device_table.cpp`,
`alarm_system_event_handler.cpp`, `rest_alarmsystems.cpp` (747), `ias_ace.cpp`,
`crypto/scrypt.cpp`; the rows in `database.cpp`. deCONZ v2 is de_web `a4c17adf`.

| Part | deCONZ v2 |
| --- | --- |
| Which | ids 0 to 3 loaded where `alarm_systems_ritems` has rows of that `as_id`; id 1 made when missing, named `default`, its `alarm_systems` row written; `POST /alarmsystems` answers 501 |
| The object | `name`; `config`: every public `config/` item, `armmode`, `configured`, `disarmed_entry_delay`, `disarmed_exit_delay`, and for each of `armed_away`, `armed_stay`, `armed_night` its `_entry_delay`, `_exit_delay`, `_trigger_duration`, each 0 to 255 s, the armed ones 120 by default, the disarmed ones 0; `state`: `armstate`, `seconds_remaining` (0 outside the delays); `devices`: each added device's uniqueid with its `armmask` (`"A"`, `"S"`, `"N"` in that order, or `"none"`) |
| `GET /alarmsystems` | every system by its id, `{}` when none; `GET /alarmsystems/<id>` one, else 404, 3 |
| `PUT /alarmsystems/<id>` | `name`, 1 to 32 characters, else error 7 with status 404; any other key 404, 6 |
| `PUT /alarmsystems/<id>/config` | `code0`, 4 to 16 characters, else 400, 7: hashed and kept, success at `config/configured` true; any other `config/` item but `armmode` and `configured` set, a fault 404, 6 or 503, 7; the keys in order, those before a fault set |
| `PUT /alarmsystems/<id>/(disarm\|arm_stay\|arm_night\|arm_away)` | `code0` required (400, 5), checked against the kept hash (400, 7); success at `config/armmode`; arming to the mode already set changes nothing |
| `PUT /alarmsystems/<id>/device/<uniqueid>` | a sensor or a light by its uniqueid, else 404, 3. A sensor with an IAS ACE client cluster is a keypad, its body may be empty; any other device needs `armmask` of `A`, `S`, `N` and a trigger item: `trigger` if given (`state/presence`, `vibration`, `open`, `buttonevent`, `on`), else the first of those it has; the trigger is checked, never kept. `{"added": …}` |
| `DELETE …/device/<uniqueid>` | `{"removed": …}`, an unknown device 404, 3 |
| The machine | disarmed, exit delay, arming, armed, entry delay, in alarm. A new arm mode: exit delay for the new mode's exit delay, then arming for one second and armed, or disarmed. Armed: an event of an added device whose arm mask holds the mode starts the entry delay, then in alarm for the trigger duration, then armed again. A one-second timer; `seconds_remaining` changed each second of a delay |
| `armstate` | the IAS ACE panel status's name: `disarmed`, `armed_stay`, `armed_night`, `armed_away`, `exit_delay`, `entry_delay`, `not_ready`, `in_alarm`, `arming_stay`, `arming_night`, `arming_away`; `not_ready` before it starts, and a system made in this run starts only at its first arm, so a new gateway's shows `not_ready` until then |
| Triggers | a sensor's `state/presence`, `open` or `vibration` turned true, any `buttonevent`, a keypad's `state/action` of emergency, fire or panic; a light's `state/on` turned true. Found by the event's device's IEEE address, so any sub-device of an added device triggers |
| Keypads | each keypad added mirrors `state/panel` and `state/seconds_remaining` from the system, with their events; no frame is sent: no keypad DDF writes them, and Panel Status Changed is never sent |
| IAS ACE | Arm from an added keypad: its code checked, then the arm mode set; answered with the mode asked (0 to 3), 4 for a bad code, 6 when disarming what is disarmed, 5 from a keypad in no system; `state/action` set to the answer's name. Get Panel Status: the system's status, `seconds_remaining` in the delays, audible notification 1, alarm status 3 in alarm, else 0 |
| Events | `changed` with `r` `alarmsystems`, its `id`, and the whole `state` or `config` group of the item that changed |
| Full state | `GET /api/<apikey>`'s `alarmsystems` |
| Rules | conditions on `/alarmsystems/<id>/state/…`, actions to `/alarmsystems/…` (`rules-plan.md` §1) |
| The code | scrypt, N 1024, r 8, p 16, a salt of 16 random octets written as base64url without padding and used as that text, 64 octets out; kept as `$scrypt$N=1024$r=8$p=16$<salt>$<hash>`, the hash base64url without padding; checked by deriving again and comparing the whole text. Through OpenSSL's libcrypto, opened at run time; without one no code is set or checked |

**What is kept.** `alarm_systems (id, timestamp)`; `alarm_systems_ritems (suffix PRIMARY KEY,
as_id, value, timestamp)` for `attr/name`, `config/armmode` and the eleven delays and
durations, each written when it changes; `alarm_systems_devices (uniqueid PRIMARY KEY, as_id,
flags, timestamp)`, `flags` 0x100 away, 0x200 stay, 0x400 night, 0x8 keypad;
`secrets (uniqueid, secret, state)`, the code as uniqueid `as_<id>_code0`, state 1. Since a
ritem's key is its suffix alone, a second system would overwrite the first's rows: deCONZ v2
holds one system in practice.

**Who uses it.** Phoscon's app; homebridge-deconz (`lib/DeconzService/AlarmSystem.js`,
`0d82ea5`): a SecuritySystem from `state/armstate` and `config/armmode`, its target state
sent as `PUT /alarmsystems/<id>/<op>` with `code0` its own setting, `0000` unless changed;
Home Assistant's deCONZ integration.

## 2. The shape

- **One system, id 1.** Served as deCONZ v2 serves it, made with its rows when zll.db has
  none; `POST` 501. Ids 0, 2 and 3 are read if their rows exist, as deCONZ v2 reads them.
- **Where it sits** (`layers-plan.md`'s `alarm` behaviour). The system's items are the
  model's, a resource of their own with their definitions (`item-definitions.md` lists them
  among the items with no file). The machine is `src/alarm/`, a behaviour on the model's
  events and the core's time, as `schedule` and `rule` are. Its writes from REST go through
  `api_write`; its reads through `api_state`; its paths through `api_path`.
- **Its device table** is kept by the device's IEEE address as deCONZ v2 keeps it, 64
  entries, loaded from `alarm_systems_devices` and written back row by row.
- **The code** through the OpenSSL p4 already opens at run time (`src/tls/`), its scrypt
  derivation by the same functions deCONZ v2 calls, so a code set by deCONZ v2 checks in p4
  and one set by p4 checks in deCONZ v2. Without OpenSSL, `configured` is false and every
  arm is refused, as in deCONZ v2. Neither the code nor the kept hash is logged; the
  `secrets` row is read by its uniqueid.
- **zcl_server** answers IAS ACE from the system instead of "not ready"
  (`answer-parity.md`'s open rows).
- **The figure.** `src/alarm/` and its messages go into `docs/architecture.md`'s figure and
  page when it is built.

## 3. deCONZ v2's bugs: kept or not

| deCONZ v2 | Proposed |
| --- | --- |
| `armed_stay` and `armed_night` take their trigger duration from their exit delay | **fixed**: each its `_trigger_duration`, which the API offers and a client sets |
| A bad name answers error 7 with status 404 | **fixed**: 400, the error as deCONZ v2's |
| A config PUT sets the keys before a fault, then stops | **fixed**: every key checked before any is set, as p4's writes are (`state-change-parity.md` §1) |
| `trigger` is checked, never kept; every trigger item of the device fires | kept: zll.db has no column for it, and a client sees the same system |
| Any sub-device of an added device triggers | kept: the table is by device |
| Disarming passes through `exit_delay` for `disarmed_exit_delay`, 0 by default | kept: a client sees `exit_delay` for one tick, as with deCONZ v2 |
| A `seconds_remaining` event every second of a delay | kept: keypads and clients count down by it |
| After a restart an armed system is armed at once, with no exit delay | kept: an armed house stays armed |
| A system made in this run shows `not_ready` until its first arm | **fixed**: `disarmed` once made, as it shows after a restart |
| `state/panel`'s item file lists no `in_alarm`, which the mirror sets | p4's definition of `state/panel` takes `in_alarm` |

## 4. Questions for the owner

1. **The code through OpenSSL opened at run time**, as TLS is, rather than scrypt written in
   `src/`. Proposed: OpenSSL, as deCONZ v2 does; a gateway without it has no alarm code.
2. **The four fixes of §3**, each a deviation in `http-parity.md`. Proposed: as §3 says.

## 5. Steps

Each step ends with its suites green in the three builds, its parity rows in
`http-parity.md` and `answer-parity.md`, its page in `docs/api/`, and a sub-agent's
golden-rules review. It is then tried on the bench against p4 on 5037, the zll.db copied
first. The bench has no keypad.

1. **Kept and served** (blocks the plugin's SecuritySystem). The alarm tables and the code's
   presence read at start; system 1 made where missing, as deCONZ v2 makes it; its items in
   the model with their definitions; `GET /alarmsystems`, `GET /alarmsystems/<id>`, the full
   state's `alarmsystems`.
   - Suites: `unit.model` keep, `unit.rest`, `integration.rest_actor`.
   - Bench: `GET /alarmsystems` answers system 1, `default`, disarmed; Homebridge with the
     plugin shows a SecuritySystem accessory.
2. **The machine.** `src/alarm/`: the arm operations with the code, `PUT` of name and
   config, `code0` set and checked through scrypt, the delays on the core's time, `changed`
   events, the rows written as deCONZ v2 writes them.
   - Suites: `unit.alarm` (the machine's transitions on a clock of its own), `unit.alarm_code`
     (a hash from deCONZ v2 checks, one made here checks in deCONZ v2's form),
     `integration.rest_actor`.
   - Bench: code set; armed away by REST with delays of 5 s, the events seen through
     `exit_delay`, `arming_away`, `armed_away`; then disarmed. Through HAP, the plugin's
     SecuritySystem armed and disarmed with its code `0000`.
3. **Devices.** `PUT` and `DELETE …/device/<uniqueid>`, the table kept, their events as
   triggers, keypads' `state/panel` and `state/seconds_remaining` mirrored.
   - Suites: `unit.alarm`, `sim.model` (a sensor's presence in an armed system).
   - Bench: smart plug 4, off, added with arm mask `A`; the system armed away; the plug
     switched on: `entry_delay`, `in_alarm`, then `armed_away`. Then disarmed, the plug
     removed and switched off, the delays set back.
4. **IAS ACE.** zcl_server's Arm and Get Panel Status answered from the system.
   - Suites: `unit.zcl_server` ACE with a system; the simulated keypad of `testing.md` §2.
   - Bench: none until a keypad is paired.
5. **Rules** on `/alarmsystems`, in `rules-plan.md` step 5's order.

After the bench runs the code's `secrets` row, the devices' rows and the delays are set back
as they were found, with p4 stopped where a row is removed.
