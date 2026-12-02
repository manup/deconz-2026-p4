# Commands in DDFs: the format

2026-11-19. Written for the owner to decide on, as `http-plan.md` was, and decided:
§9 holds the owner's answers. Built 2026-11-20 (§10): the format, `on`, `off` and
`toggle`, and requests of commands in the model, without the REST face. **After reading** you know what a command is in a DDF, how a
generic one is written and a DDF changes it, what its JavaScript gets, how a request
runs several, and how a client learns which a sub-device has.

The owner's words this rests on, all 2026-11-19 (`state-change-parity.md` §7): commands
"should be defined like ddf items in json and Javascript that they they can have a
default implementation but can also have specific changes per ddf"; "support one or more
commands in one request"; "query which commands it supports that allows rest api clients
to be more generic"; a request has an id and "a event could be fired when the command
was handled"; and a command goes into a command queue, never straight to the APS queue.

## 1. What a command is

A command is something a client asks a sub-device to do that is more than setting one
item through its write function: switch on, toggle, step the brightness, move to a
colour over a transition time, identify. It has:

- **parameters**, which are no items (`transitiontime`, a step's size);
- **targets**: the items it sets and their values, computed from its parameters and the
  items as they are, which are what verifies it, as a state change's targets do;
- **a send**: the frame that does it. Without one, its targets are written by their own
  items' write functions.

A command runs as a request's state change (`state-change-parity.md` §1): sent, its
targets verified by what the device reports or answers to a read, sent again when not at
their values after the state timeout, failed after the change's timeout, told once.

deCONZ v2 has no commands: none of its 484 DDFs and none of its schemas names one; toggle,
alert, effects, steps and scene recall are C++ of its REST routes.

## 2. A generic command

A file of its own, as a generic item is (`generic/items/state_bri_item.json`), in
`generic/commands/` (§8 says where that directory is), named `<id>_command.json`, `/`
written `_`:

```json
{
  "schema": "resourcecommand1.schema.json",
  "id": "toggle",
  "description": "Switches it to the other of on and off.",
  "params": [],
  "targets": {
    "state/on": "!Item.val"
  },
  "send": {
    "fn": "zcl:cmd",
    "ep": 0,
    "cl": "0x0006",
    "cmd": "0x02"
  }
}
```

| Field | | |
| --- | --- | --- |
| `schema` | always | `resourcecommand1.schema.json` |
| `id` | always | its name, as items are named: `on`, `bri`, `bri/step`, `color/ct` |
| `description` | always | one sentence, for the listing (§7) |
| `params` | may be `[]` | each `{"name", "datatype", "range", "default", "description"}`: `datatype` one of the items' (`Bool`, `UInt8`, `Int16`, `String`, …), `range` `[min, max]` as an item's; without `default` it must be given |
| `targets` | optional | an object: an item's name, and a JavaScript expression of its value (§4). None: nothing to verify, as for `alert` |
| `requires` | optional | the items a sub-device must have to be offered it; none: the targets' items |
| `clusters` | optional | of a generic command, the server clusters the sub-device's endpoint must have, by its simple descriptor: a covering's Window Covering, which `state/open` alone would offer to a contact sensor, a siren's IAS WD, which `state/alert` would offer to every light; a command a DDF names is offered as it names it |
| `send` | optional | a function object, as an item's `write` is (§3). None: each target written by its item's own write function, as a request of items is now |
| `state.timeout`, `change.timeout` | optional | seconds, as a write function's; a move over a transition time longer than 5 s needs a longer state timeout |

## 3. The send

The functions an item's `write` has, with what a command needs:

- **`zcl:cmd`**: `ep` (0: the sub-device's), `cl`, `cmd`, `mf`, `fc`, as deCONZ v2's
  `writeZclCommand` takes them, sent as its `ZCL_SendCommand` sends: the cluster's own
  command, no default response asked for, the manufacturer's code when `mf` is given,
  `fc` in their place when it is, and no APS acknowledgement; the payload a string of hex
  octets, static or computed, read as `QByteArray::fromHex` reads one, other characters
  skipped (the owner, 2026-11-19, §9):
  - `"payload"`: static, `"0102"`; none, or `""`: no payload;
  - `"eval"`: computed, its result the string, as deCONZ v2's `zcl:cmd` writes give it
    (`'01' + ('00' + Item.val.toString(16)).slice(-2)`), so a write function moves over
    as it is: its `Item` is the command's first target at its value (§4). Given both, the
    `eval`'s result is the payload.
- **`zcl:attr`**: a Write Attributes, as an item's write: for a command that is one
  attribute's write with a parameter in it. **open**.
- **`tuya`**: `dpid`, `dt`, `eval`, as an item's `tuya` write. With Tuya's writes (**open**).

A send asks for no default response; a Default Response the device sends anyway, of the
send's cluster, sequence number and command, with another status than SUCCESS, ends the
request refused. A command with a send and no targets, an identify or a stop, is done once its
frame is confirmed, as deCONZ v2's task is (§9); one with neither is refused.

A parameter `transitiontime`, in tenths of a second as deCONZ v2's, makes the wait after the
request's sends the transition and a second, when that is longer than its state timeout, and
its change's timeout as much longer as two transitions: a move's targets are judged once it is
over, not read halfway and sent again, and a move sent again is judged too. A read back is
waited for the state timeout alone.

## 4. Its JavaScript

The engine of the DDFs (`ddf-js-survey.md`), the result an expression's completion value
as now. What a run has:

| | target expressions | the send's `eval` |
| --- | --- | --- |
| `Item` | the target's item as it is to be | the command's first target, its state change's copy of the item at its value |
| `R.item(name)` | the sub-device's items, as they are to be | the same: its other targets at their values |
| `Param.<name>` | the parameters, a default where one was not given; **new** | the same |
| `Attr`, `ZclFrame` | none | none: there is no frame |

A send sees its targets as deCONZ v2's write function sees its item (`SC_WriteZclAttribute`
hands it a copy of the item set to the target): they are its state change's targets, the
items it verifies. The owner, 2026-11-20, of a send's items: "isnt the send target
related to StateChange which also has the item(s) to observe?", and of `Item` the first
target: "yes I agree for further items R.item() is the right way".

An item **as it is to be** is the target of its newest open request, or the value the
device gave in this run or the one zll.db kept of it (the owner, 2026-11-23: "for now yes,
we might refine later"; `keep-parity.md`), or the target an earlier command of the same
request gave it, or its static value. A run that reads an item with none of these, one not heard since the
start and asked of by no open request, is refused at once (`DEVICE_REFUSED_NOT_KNOWN`):
its value is not known.
So two toggles at once leave a light where it was, the second toggling the first's
target, and a toggle before the light is heard is refused rather than sent from a value
that may be wrong (**new**: deCONZ v2's toggle verifies no target at all).

A target's expression gives its value, which is checked against the item as a request's
value is (its type, its range); a send's `eval` gives the payload. Neither sets
anything: a run that assigns `Item.val` is refused.

A target a send sets is verified, never written. A report may be lost or late, and a
toggle sent again undoes itself: heard not at its value after the state timeout, the
target is read back first, and only when the read's answer disagrees too do the request's
sends go again, all of them in order, as deCONZ v2 calls its function again. One not heard
is read, never sent for.

## 5. On, off and toggle

```json
{ "schema": "resourcecommand1.schema.json", "id": "on",
  "description": "Switches it on.", "params": [],
  "targets": { "state/on": "true" },
  "send": { "fn": "zcl:cmd", "ep": 0, "cl": "0x0006", "cmd": "0x01" } }

{ "schema": "resourcecommand1.schema.json", "id": "off",
  "description": "Switches it off.", "params": [],
  "targets": { "state/on": "false" },
  "send": { "fn": "zcl:cmd", "ep": 0, "cl": "0x0006", "cmd": "0x00" } }
```

`toggle` is §2's. And one with parameters, to show them, not among the first:

```json
{ "schema": "resourcecommand1.schema.json", "id": "bri/on",
  "description": "Moves to a brightness, switching it on.",
  "params": [
    { "name": "bri", "datatype": "UInt8", "range": [1, 254],
      "description": "The brightness." },
    { "name": "transitiontime", "datatype": "UInt16", "default": 4,
      "description": 0 }
  ],
  "targets": {
    "state/bri": "Param.bri",
    "state/on": "true"
  },
  "requires": [ "state/bri", "state/on" ],
  "send": { "fn": "zcl:cmd", "ep": 0, "cl": "0x0008", "cmd": "0x04",
            "eval": "('00' + Param.bri.toString(16)).slice(-2) + ('0000' + Param.transitiontime.toString(16)).slice(-2) + ('0000' + Param.transitiontime.toString(16)).slice(-4, -2)" } }
```

`bri` is the same without `state/on`: Move to Level (0x00), which leaves a light off as deCONZ v2's
`bri` does, so `config/bri/execute_if_off` only sets the level. A group's `bri` beside `on`, as
deCONZ v2's, and the web app's slider are `bri/on`.

## 6. A DDF's changes

A sub-device is offered every generic command whose `requires` items it has: no DDF needs
to list one. A DDF's sub-device changes them with a `commands` list, beside `items`, of at
most 32 entries (a DDF with more is refused), its entries as an item's are:

```json
"commands": [
  { "name": "toggle",
    "send": { "fn": "tuya", "dpid": 1, "dt": "0x01", "eval": "Item.val ? 1 : 0" } },
  { "name": "identify", "disabled": true },
  { "name": "vendor/calibrate", "description": "Starts the motor's calibration.",
    "params": [], "send": { "fn": "zcl:cmd", "ep": 1, "cl": "0xfc00", "cmd": "0x02", "mf": "0x1234" } }
]
```

- **An entry of a generic command's name** changes it: each field it gives takes the
  generic's place whole (`params`, `targets`, `send`, `requires`), as a DDF item's
  `parse`, `read` and `write` take the generic item's. Its other fields stay the generic's.
- **`"disabled": true`** takes it away from this sub-device.
- **An entry of a name no generic command has** is the DDF's own, every field its own.
- A `send` may name a script, `"script": "toggle.js"`, as an item's function may.

The DDF's bundle and its hash carry its commands as they carry its items.

## 7. A request, and the listing

A request names a sub-device and a list of commands, each its name and its parameters:

```json
[ { "command": "on" },
  { "command": "bri", "params": { "bri": 120, "transitiontime": 10 } } ]
```

Every command is checked before any is sent: offered to the sub-device, every parameter
known, given or defaulted, within its range and its datatype's, and every target's
expression giving a value its item takes. Their targets make one state change, a later command's target of
an item taking an earlier one's; their sends go in the request's order, each again when
its targets are not at their values after the state timeout. One request id, one event
when it is handled (`state-change-parity.md` §7).

A request takes over from an open one of the same sub-device whose targets it shares an item
of, or whose sends a cluster of: the earlier, its targets undone by the later, would otherwise
send again over it. The earlier is replaced once its sends are out; before that they still
go, in order, and it ends once they are confirmed, verifying nothing (`state-change-parity.md`).
A step has no target: sent again it would step again from where the light is.

What a sub-device offers, as a GET gives it (its path with the REST face):

```json
{ "toggle": { "description": "Switches it to the other of on and off.",
              "params": {}, "targets": [ "state/on" ], "from": "generic" },
  "bri/on": { "description": "Moves to a brightness, switching it on.",
              "params": { "bri": { "datatype": "UInt8", "range": [1, 254] },
                          "transitiontime": { "datatype": "UInt16", "default": 4 } },
              "targets": [ "state/bri", "state/on" ], "from": "generic" } }
```

`from` is `generic`, `ddf` (a generic one the DDF changed) or `own` (the DDF's own). All
of it comes from the compiled DDF; nothing is kept beside it.

## 8. Where the generic commands are

They cannot be deCONZ v2's: `--ddf-root` points at de_web's `devices`, which this tree never
edits. In this tree (the owner, 2026-11-19: "this tree"): `devices/generic/commands/`,
built into the program as the web app's files are (`cmake/embed_files.cmake`,
`src/ddf/ddf_commands.h`), which needs no installing; then the user's,
`<appdata>/devices/generic/commands/`, a file of the same id taking the built-in one's
place. Both are read before the DDFs, and a sub-device's commands are looked up when a
request asks for them, so a user's file reaches every DDF.

## 9. The owner's answers (2026-11-19)

| Question | Answer |
| --- | --- |
| 1. The payload: typed fields, or deCONZ v2's hex `eval` | "yes plain hex payload and eval", and "what I mean is that the payload might be a static value or a computed one": a string of hex octets, static in `payload` or computed by an `eval`, as deCONZ v2's; no typed fields (§3) |
| 2. A command with no targets: a default response asked for, or done once confirmed | "needs to be figured out, both might be reasonable in real networks. a response could be useful to be sure": Decided 2026-11-29, at the owner's word ("please judge and decide on your own"): done once confirmed, as deCONZ v2's tasks, for `alert`, the steps and their stop; a Default Response asked for would add a frame each, which deCONZ v2 never asks. The bench may still show a send that needs one; it would then say so |
| 3. Where the files are | "this tree": §8 |
| 4. Offered by `requires`, or listed in the generic sub-devices | "as proposed for now": by `requires` (§6) |
| 5. The names | "ok": `resourcecommand1.schema.json`, ids as items are named, a DDF's own under a vendor's prefix |

The owner, 2026-11-25, of the REST face below (the commands' listing, a request, its id,
the handled event): "yes the api which was added, should be documented, but are basically
request for comments state and not final". `docs/api/devices.md` documents them as a draft
for comment.

## 10. What is built (2026-11-20)

| Part | Where | Held by |
| --- | --- | --- |
| A generic command's file, and a DDF's `commands` | `DdfGeneric_AddCommandFile`, `ddf_compile.c` | `unit.ddf_compile` |
| `on`, `off`, `toggle`, built in; a user's of the same id in its place | `devices/generic/commands/`, `DdfCommands_Load`, `DdfScan_Commands` | `sim.model` commands |
| `bri` (1 to 254, Move to Level), `bri/on` (§5's, Move to Level with On/Off) and `ct` (153 to 500 mired, Move to Color Temperature), each with deCONZ v2's `transitiontime`, 4 by default, built in 2026-11-24 for the web app's controls | `devices/generic/commands/` | `unit.model` level commands |
| What a sub-device is offered: by `requires`, a DDF's changes field by field, `disabled`, its own | `Device_CommandAt`, `Device_CommandOf` | `unit.model` commands; `sim.model` commands |
| `Param`; a send's `Item` its first target, `R.item()` its others, at their values | `js_run.h`, `device_parse.c` | `unit.js`; `unit.model` commands |
| A request of commands: each checked, its targets from the items as they are to be, its frames | `Device_RequestCommands` | `sim.model` commands |
| A state change with sends: sent in order, verified, read back when heard wrong, sent again only when the read disagrees | `state_change.h` | `unit.state_change`, `fuzz.state_change`; `sim.model` commands, a stale report |
| One ZCL sequence number for reads and a request's frames, as deCONZ v2's `zclNextSequenceNumber`, so a Default Response to Off (0x00, as Read Attributes) is taken by its own | `model.c` | |
| A send's Default Response with another status: refused | `device_request.c` | `unit.state_change` |
| The REST face (2026-11-20): `GET …/devices/<uniqueid>/subdevices/<uniqueid>/commands`, the listing of §7; `POST` of the same, a list of `{"command", "params"}`, answered `[{"success":{"id":<id>}}]`, a request refused whole answered with deCONZ v2's error, the command's index and why in its description; `GET /devices/requests/<id>`, `{"id", "state", "targets": [{"item", "value", "verified"}]}`, its state queued, sending, reading or verifying; `DELETE` of it, `[{"success":{"id":<id>}}]`; an id not open, deCONZ v2's resource not available. The answers' shapes are p4's choice, deCONZ v2's success and error lists kept, for the owner to confirm | `rest_devices.c`, `rest_actor.c` | `unit.rest`; `sim.model` commands; `integration.rest_actor` |
| A request's handled event (2026-11-20): on a WebSocket of `/api/<key>/devices/requests`, its key known, a stream of the API's site the deCONZ v2 stream never has; `{"e": "handled", "id", "r": "requests", "result", "t": "event", "targets", "uniqueid"}`, for the owner to confirm (`state-change-parity.md` §7) | `RestDevices_Handled`, `rest_actor.c`, `CoreActor_Watch`; the streams in `http_msg.h`, `http_actor.c` | `sim.model` commands; `integration.rest_actor`; `integration.http_actor` |
| Colour and the rest of a light's state (2026-11-29): `xy`, `hue`, `sat`, `hs`, `colorloop`, `bri/step`, `bri/stop`, `ct/step`, `ct/stop`, `identify`, `identify/effect`, `off/effect`, each deCONZ v2's frame; a command of a send alone done once confirmed; a move's wait after its sends its transition and a second | `devices/generic/commands/`, `state_change.h`, `Device_RequestCommands` | `unit.model` colour state; `fuzz.state_change`; `sim.model` plug's state |
| A window covering's and a siren's (2026-11-30, `homebridge-plan.md` step 4): `open`, `close`, `lift/stop`, `lift` and `tilt` of Window Covering, `warning` of IAS WD (Start Warning, deCONZ v2's strobe), none with targets, as a covering's move outlasts a verification and the state follows its reports; a command's `clusters` | `devices/generic/commands/`, `ddf_compile.c`, `device_request.c` | `unit.model` covering commands, commands; `unit.ddf_compile` |
| A door lock's (2026-12-02, `homebridge-plan.md` step 9): `lock` and `unlock`, Door Lock's Lock Door and Unlock Door as deCONZ v2 sends them, offered where the sub-device has `config/lock` and its endpoint serves Door Lock; none with targets, each done once its frame is confirmed and never sent again, as a jammed lock or one locked by hand would otherwise be sent it over and over; `config/lock` follows the Lock State the lock reports, which the DDF parses it from | `devices/generic/commands/` | `unit.model` lock commands; `sim.model` lock |
| **open** | `zcl:attr` and `tuya` sends; whether a command of a send alone asks for a default response (§9); the interview's and the binding rounds' frames on the same sequence count | |
