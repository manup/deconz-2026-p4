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
| `PUT /alarmsystems/<id>/config` | `code0`, 4 to 16 characters, else 400, 7, the code in the error's text: hashed and kept, success at `config/configured` true; without OpenSSL 503, 901. Any other `config/` item but `armmode` and `configured` set, `alarmsystemid` too, which changes the system's id; an unknown key 404, 6; a value equal to the one held 503, 7, as nothing changes. The keys in their names' order, those before a fault set |
| `PUT /alarmsystems/<id>/(disarm\|arm_stay\|arm_night\|arm_away)` | `code0` required (400, 5), checked against the kept hash (400, 7, the code in the error's text); success at `config/armmode`; arming to the mode already set changes nothing |
| `PUT /alarmsystems/<id>/device/<uniqueid>` | a sensor or a light by its uniqueid, else 404, 3. A sensor with an IAS ACE client cluster is a keypad, its body may be `{}`; any other device needs `armmask` of `A`, `S`, `N` (missing 404, 5; bad 404, 7); `trigger` (`state/presence`, `vibration`, `open`, `buttonevent`, `on`), or else the first of those it has, is looked up but refuses only a device of no flags, which an arm mask has given, and is never kept. `{"added": …}`. The entry is the device's, by its IEEE address: a second sub-device's PUT changes the first's entry, which keeps the first uniqueid |
| `DELETE …/device/<uniqueid>` | `{"removed": …}`, by any sub-device's uniqueid; an unknown device 404, 3 |
| The machine | disarmed, exit delay, arming, armed, entry delay, in alarm. A new arm mode: exit delay for the new mode's exit delay, then arming for one second and armed, or disarmed. Armed: an event of an added device whose arm mask holds the mode starts the entry delay, then in alarm for the trigger duration, then armed again. A one-second timer; `seconds_remaining` changed each second of a delay |
| `armstate` | the IAS ACE panel status's name: `disarmed`, `armed_stay`, `armed_night`, `armed_away`, `exit_delay`, `entry_delay`, `not_ready`, `in_alarm`, `arming_stay`, `arming_night`, `arming_away`; `not_ready` before it starts, and a system made in this run starts only at its first arm, so a new gateway's shows `not_ready` until then |
| Triggers | a sensor's `state/presence`, `open` or `vibration` turned true, any `buttonevent`, a keypad's `state/action` event numbered 2 to 4 (emergency, fire, panic); a light's `state/on` turned true; each only when the entry's arm mask holds the mode armed, so a keypad added with `{}` never triggers. Found by the event's device's IEEE address, so any sub-device of an added device triggers |
| Keypads | a keypad made without a DDF is put into system 1 at once, as a keypad (`addSensorNode`). Each keypad added mirrors `state/panel` and `state/seconds_remaining` from the system, with their events; no frame is sent: no keypad DDF writes them, and Panel Status Changed is never sent |
| IAS ACE | Arm from an added keypad: its code checked, then the arm mode set; answered with the mode asked (0 to 3), 4 for a bad code, 6 when disarming what is disarmed, 5 from a keypad in no system; `state/action` set to the answer's name, its event numbered by the mode asked, so an Arm night (2) or away (3) is taken as emergency or fire and, from a keypad whose arm mask holds the mode armed, starts the entry delay. Get Panel Status: the system's status, `seconds_remaining` in the delays, audible notification 1, alarm status 3 in alarm, else 0 |
| Events | `changed` with `r` `alarmsystems`, its `id`, and the whole `state`, `config` or `attr` group of the item that changed |
| Full state | `GET /api/<apikey>`'s `alarmsystems` |
| Rules | conditions on `/alarmsystems/<id>/state/…`, actions to `/alarmsystems/…` (`rules-plan.md` §1) |
| The code | scrypt, N 1024, r 8, p 16, a salt of 16 random octets written as base64url without padding and used as that text, 64 octets out; kept as `$scrypt$N=1024$r=8$p=16$<salt>$<hash>`, the hash base64url without padding; checked by deriving again and comparing the whole text. Through OpenSSL's libcrypto 1.1.1 or later, opened at run time; without one no code is set or checked. `configured` means a `secrets` row exists, read at start whatever OpenSSL there is |

**What is kept.** `alarm_systems (id, timestamp)`; `alarm_systems_ritems (suffix PRIMARY KEY,
as_id, value, timestamp)` for `attr/name`, `config/armmode` and the eleven delays and
durations, each written when it changes; `alarm_systems_devices (uniqueid PRIMARY KEY, as_id,
flags, timestamp)`, `flags` 0x100 away, 0x200 stay, 0x400 night, 0x8 keypad;
`secrets (uniqueid, secret, state)`, the code as uniqueid `as_<id>_code0`, state 1. Since a
ritem's key is its suffix alone, a second system would overwrite the first's rows: deCONZ v2
holds one system in practice. Each of these writes is dropped while deCONZ v2's database is
closed, which it is after 15 minutes idle (`DB_CONNECTION_TTL`): none of them opens it.

**Who uses it.** Phoscon's app; homebridge-deconz (`lib/DeconzService/AlarmSystem.js`,
`0d82ea5`): a SecuritySystem from `state/armstate` and `config/armmode`, its target state
sent as `PUT /alarmsystems/<id>/<op>` with `code0` its own setting, `0000` unless changed;
Home Assistant's deCONZ integration.

## 2. The shape

- **One system, id 1.** Served as deCONZ v2 serves it, made with its rows when zll.db has
  none; `POST` 501. Rows of another id come only from a zll.db edited by hand, and are not
  read.
- **Where it sits** (`layers-plan.md`'s `alarm` behaviour). `src/alarm/` holds the system,
  its machine and its devices, pure, owned by the core beside the schedules and the rules and
  run on the model's events and the core's time as they are. Its items are fields of its own,
  not the model's: deCONZ v2 holds them in a resource of their own too, and only the keypads'
  `state/panel` and `state/seconds_remaining` it mirrors are the model's. Its writes from REST
  go through `api_write`, its reads through `api_state`, its paths through `api_path`.
- **Its device table** is kept by the device's IEEE address as deCONZ v2 keeps it, loaded
  from `alarm_systems_devices` and written back row by row. deCONZ v2's has no bound; p4's
  holds 64 devices, a PUT past them refused with 503, 901.
- **The code** through the OpenSSL p4 already opens at run time (`src/openssl/`), its scrypt
  derivation (`src/crypto/`) by the same functions deCONZ v2 calls, so a code set by deCONZ v2 checks in p4
  and one set by p4 checks in deCONZ v2. p4 opens OpenSSL 3 or 4 alone; on a host with only
  1.1.1, which deCONZ v2 takes, p4 sets and checks no code. Without OpenSSL, `configured`
  stays as the `secrets` row says and every arm is refused, as in deCONZ v2. Neither the code
  nor the kept hash is logged, nor put in an answer; the `secrets` row is read by its
  uniqueid.
- **Every write kept**: the store's connection is always open, so none of deCONZ v2's
  dropped writes is kept.
- **zcl_server** answers IAS ACE from the system instead of "not ready"
  (`answer-parity.md`'s open rows).
- **The figure.** `src/alarm/` and its messages go into `docs/architecture.md`'s figure and
  page when it is built.

## 3. deCONZ v2's bugs: kept or not

| deCONZ v2 | Proposed |
| --- | --- |
| `armed_stay` and `armed_night` take their trigger duration from their exit delay | **fixed**: each its `_trigger_duration`, which the API offers and a client sets |
| A bad name, a bad `armmask` and a missing one answer status 404 | **fixed**: 400, the errors as deCONZ v2's |
| A config PUT sets the keys before a fault, then stops | **fixed**: every key checked before any is set, as p4's writes are (`state-change-parity.md` §1) |
| A config value equal to the one held answers 503, 7 | **fixed**: a success, the value unchanged, so a client may send the whole config again |
| `config/alarmsystemid` may be written, and changes the system's id | **fixed**: refused, 404, 6, as `armmode` and `configured` are |
| An Arm night or away from an added keypad is taken as its emergency or fire, and may start the entry delay | **fixed**: only Emergency, Fire and Panic trigger |
| An error's text repeats the code sent | **fixed**: the code is left out of it |
| `trigger` is checked, never kept; every trigger item of the device fires | kept: zll.db has no column for it, and a client sees the same system |
| Any sub-device of an added device triggers; a second sub-device's PUT changes the first's entry | kept: the table is by device |
| Disarming passes through `exit_delay` for `disarmed_exit_delay`, 0 by default | kept: a client sees `exit_delay` for one tick, as with deCONZ v2 |
| A `seconds_remaining` event every second of a delay | kept: keypads and clients count down by it |
| After a restart an armed system is armed at once, with no exit delay | kept: an armed house stays armed |
| A system made in this run shows `not_ready` until its first arm | **fixed**: `disarmed` once made, as it shows after a restart |
| `state/panel`'s item file lists no `in_alarm`, which the mirror sets | kept: p4 checks no item's list of values, so the keypad takes it as deCONZ v2's does |
| A keypad made without a DDF joins system 1 at once | kept: a keypad with a DDF does not, as in deCONZ v2, and is added by REST |

## 4. Questions for the owner

1. **The code through OpenSSL opened at run time**, as TLS is, rather than scrypt written in
   `src/`. Proposed: OpenSSL, as deCONZ v2 does; a gateway without it has no alarm code.
2. **The rows of §3 marked fixed**, each a deviation in `http-parity.md` or
   `answer-parity.md`. Proposed: as §3 says.

The owner, 2026-12-01, to both: "lets proceed in proper named feature branch and implement as
you suggest, as usual afterwards also documentation and review". So the code is OpenSSL's,
opened at run time, and every row of §3 marked fixed is fixed; the work is on
`feature/alarmsystems`.

## 5. Steps

Each step ends with its suites green in the three builds, its parity rows in
`http-parity.md` and `answer-parity.md`, its page in `docs/api/`, and a sub-agent's
golden-rules review. It is then tried on the bench against p4 on 5037, the zll.db copied
first. The bench has no keypad.

1. **Kept and served** (blocks the plugin's SecuritySystem). The alarm tables and the code's
   presence read at start; system 1 made where missing, as deCONZ v2 makes it; its items in
   `src/alarm/` (§2); `GET /alarmsystems`, `GET /alarmsystems/<id>`, the full state's
   `alarmsystems`.
   - Suites: `unit.model_db`, `unit.rest_alarmsystems`, `unit.rest_config`,
     `integration.rest_actor`.
   - Bench: `GET /alarmsystems` answers system 1, `default`, disarmed; Homebridge with the
     plugin shows a SecuritySystem accessory.
2. **The machine.** `src/alarm/`: the arm operations with the code, `PUT` of name and
   config, `code0` set and checked through scrypt, the delays on the core's time, `changed`
   events, the rows written as deCONZ v2 writes them.
   - Suites: `unit.alarm` (the machine's transitions on a clock of its own), `unit.crypto`
     (RFC 7914's vector of deCONZ v2's parameters, and deCONZ v2's text of a code, made by
     Python's hashlib of the same salt, and checked; on each OpenSSL),
     `unit.rest_alarmsystems`, `integration.rest_actor` (armed through the actors and the
     timer).
   - Bench: the code set to `0000`, the plugin's own; armed away by REST with delays of 5 s,
     the events seen through `exit_delay`, `arming_away`, `armed_away`; then disarmed.
     Through HAP, the plugin's SecuritySystem armed and disarmed.
3. **Devices.** `PUT` and `DELETE …/device/<uniqueid>`, the table kept, their events as
   triggers, keypads' `state/panel` and `state/seconds_remaining` mirrored.
   - Suites: `unit.alarm` (the triggers, `Alarm_OnItem`, which the core hands each item set),
     `unit.rest_alarmsystems`. The keypads' mirror is the core's and has no suite.
   - Bench: smart plug 4, off, added with arm mask `A`; the system armed away; the plug
     switched on: `entry_delay`, `in_alarm`, then `armed_away`. Then disarmed, the plug
     removed and switched off, the delays set back.
4. **IAS ACE.** zcl_server's Arm and Get Panel Status answered from the system.
   - Suites: `unit.zcl_server` ACE with a system, `unit.alarm`. **Open:** a simulated keypad, a
     new profile in `test/devices/`.
   - Bench: none until a keypad is paired.
5. **Rules** on `/alarmsystems`: an action reaches the writes as a client's call does
   (`unit.rest_alarmsystems`); a condition, in `rules-plan.md` step 5's order, is open.

**Built** on `feature/alarmsystems`, 2026-12-01: steps 1 to 4 and a rule's action, every suite
green in the plain, `address` and `thread` builds. One scrypt of deCONZ v2's parameters takes
about 30 ms of the core thread on the bench Mac.

On the bench (8f5be7e, 2026-12-01), OpenSSL 4.1 found, system 1 read as deCONZ v2 left it:
- Code `0000` and away delays of 5 s set; armed away by REST: `exit_delay` 5, 3, 2, 1, 0, then
  `arming_away`, then `armed_away`, each a `changed` event; a wrong code refused, the code not in
  the answer.
- Smart plug 4 added with arm mask `A` and switched on: its report began `entry_delay`, then
  `in_alarm` for 5 s, then `armed_away` again.
- Homebridge with homebridge-deconz `0d82ea5`: the plugin exposes a gateway's virtual devices only
  when its UI asks, so the alarm system was exposed there; its SecuritySystem showed armed away,
  and through HAP was disarmed, armed stay and disarmed, each a PUT of the plugin's code. In an
  exit delay HomeKit shows the state before, as the plugin maps no `exit_delay`.
- Then the plug was removed and switched off, and the code's, the test's rows and the plugin's
  key and link deleted.

After the bench runs, the code's `secrets` row, the devices' rows and the delays are set back
as they were found, with p4 stopped where a row is removed.
