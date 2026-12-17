# State changes: p4 against deCONZ v2

What deCONZ v2 does to set a device's items to a target and see that they got there
(`state_change.h`, `state_change.cpp`; driven by `DEV_CheckItemChanges` in `device.cpp`;
made in `device_ddf_init.cpp`, `zcl_tasks.cpp`, `rest_lights.cpp`, `rest_sensors.cpp`;
the DDF write functions in `device_access_fn.cpp`), what p4 does (`src/device/state_change.h`,
its requests in `src/device/device_change.c`), and the test that holds it. deCONZ v2 is de_web
`ebb7216`. 2026-11-19.

The owner, 2026-11-19, on the REST API's answers and on StateChange: "Yes Rest api
should keep mostly the same to not break clients. I'd internally use the StateChange
fully since the concept is sound but can be improved. Note the legacy api should
ideally be mapped on top of the modern /devices api which aims for a clean
implementation but needs to be extended with commands and similar functionality".
So p4 makes every write a state change, deCONZ v2's REST routes are a translation onto
`/devices`, and a route answers as deCONZ v2's does: at once, with the outcome told later.

The owner, 2026-11-19: "yes forget once handled. ok lets implement this". Built first:
the model's half, a request of items' targets, without commands and without the REST
face, which waits for the rest actor (`http-plan.md` §7, step 7). A p4 cell not built is
**open**; a row where p4 does otherwise is marked **deviation**.

## 1. A state change

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A sub-device's list of changes; one is targets (an item and its value; several in one change), parameters that are no item (the On/Off command, a transition time), a change function, and the destination endpoint | A request (`DeviceChange`): a sub-device's targets, at most 8 (`STATE_CHANGE_TARGET_MAX`), each a copy of its item set to its value; parameters **open**, with commands (§7). At most 32 open (`DEVICE_CHANGE_MAX`), one more refused at once and counted | `unit.state_change`; `sim.model` writes |
| A change equal to one in the list, the same function and the same items in order, replaces it: the newest target wins | The same: the open one ends replaced and is told so | `sim.model` writes |
| A light's commands are tasks that verify nothing, so two of them never meet | **deviation** (2026-11-29, kept at the owner's word: "please judge and decide on your own"): a request of commands takes over from an open one of the same sub-device that shares a target item or a send's cluster, `bri` then `off`, `bri_inc` then `bri`, `xy` then `ct`; else the earlier, its target undone by the later, would send again over it. The earlier is replaced once its sends are out; before that they still go, in order as deCONZ v2's tasks, and it ends once they are confirmed. A step has no target, as deCONZ v2 verifies none | `unit.model` colour overlap; `fuzz.state_change` |
| Two changes of items in common, not the same items in order, both run | The same, **open**: a request of a, then one of a and b, both write a until one ends, as deCONZ v2's fault 4 (§4) does within one route. Nothing makes requests yet; the commands' requests are to merge or replace by item | |
| Change functions: `SC_WriteZclAttribute` calls each target item's DDF `write` function on a copy of the item set to the target, so its `eval` sees the target as `Item.val`; `SC_SetOnOff` sends an On/Off cluster command | `zcl:attr` the same (`DeviceParse_WriteValue`): one attribute, a `dt` and an `eval` asked, as deCONZ v2's `writeZclAttribute`; `R.item()` the sub-device's. **deviation**: a value its `dt` cannot hold refused, where deCONZ v2's library cuts it. `SC_SetOnOff` is a command's send, `on`, `off`, `toggle` (`ddf-commands.md`). `zcl:cmd` the same as deCONZ v2's `writeZclCommand` (`ddf-function-scripts.md` step 1): the function's frame, deCONZ v2's control unless it names `fc`, no APS acknowledgement, its payload the `eval` of the copy as hex text; verified as any target is, a `zcl:cmd` read among the reads that may verify it. `tuya` the same as deCONZ v2's `writeTuyaData`, through its function file (`ddf-function-scripts.md`): the item's `eval` on the copy, then `tuya_datapoint_to_request.js`, acknowledged, to endpoint 1; an item with a `script` and no `eval`, or a `dt` deCONZ v2 does not take, refused | `unit.zcl_codec`; `sim.model` writes; `unit.model` zcl:cmd read, Tuya plug; `unit.function_scripts` |
| The write: Write Attributes of one record, APS acknowledged, default response disabled, manufacturer specific with its code (`ZCL_WriteAttribute`, `zcl.cpp`) | The same (`ZclCodec_WriteAttribute`) | `unit.zcl_codec`; `sim.model` writes |
| Every target checked only when it is sent: an item without a write function fails the change at its first call | **deviation**: every target checked before any is sent, its item, its write and its value; one refused refuses the request whole, at once (`DeviceRefusal`) | `sim.model` writes |
| Starts in CallFunction (send now) or WaitSync (verify first, send only if the device disagrees) | The same (`StateChange_Start`); a request starts to write, the defaults are to verify first | `unit.state_change` |
| Sent: WaitSync. A value set from the device (a report or a read's answer, `ResourceItem::SourceDevice`) checks each target: synced or not. All synced: Finished | The same: each item's `heardCount`, which a report and a read's answer both raise, its value compared as the log writes it | `unit.state_change`; `sim.model` writes |
| WaitSync past the state timeout, 5 s by default: a target heard not synced, the function again; a target not heard, Read: one read of the first such item by its DDF read function, then WaitSync | The same, each target not heard read in turn | `unit.state_change`; `sim.model` writes |
| A target with no read function, not heard: Read finds none, and the change fails (§4, 3) | **deviation**: its Write Attributes Response's SUCCESS verifies it; without one, it is written again | `unit.state_change` |
| The device's Write Attributes Response is not looked at: a write it refuses is written again until the change's timeout | **deviation**: a status other than SUCCESS ends the request refused, its status kept | `unit.state_change`; `sim.model` writes |
| Past the change timeout, 180 s by default: Failed. Finished and Failed are erased, a debug line each | The same; every end told once (`DEVICE_EVENT_CHANGE_HANDLED`), logged, counted, and the request forgotten: its id is found no more | `unit.state_change`; `sim.model` writes |
| A DDF write function's `state.timeout` and `change.timeout`, seconds, set the two | The same, the longest of the targets' | |
| No timer of its own: ticked by every event of its device in the idle state, the device tick's poll (one device a second), awake, any item's event, and `REventTick`, which only `setLightState` enqueues | **deviation**: a deadline of its own, as `item_read` has; sent at once when the device may be sent to | `unit.state_change` |
| Ticked only while the device is reachable, one request per event per device, none while more than 5 APS requests are unconfirmed | One send of a device's requests out at a time, the oldest first, while the network is up, fewer than 4 of the model's requests are out, and the device is reachable, a sleeper heard within 8 s (`DEVICE_AWAKE_MS`); before the device's reads. A device silent: its confirms fail, it is unreachable after 17, and not sent to | `sim.model` writes |
| Unbounded: a change waits as long as its timeout, whatever is sent to the device | A request's id (`Device_Change`), its state asked by it (`Device_ChangeOf`), cancelled by it (`Device_Cancel`), what was sent staying sent; the device gone, its requests end gone | `sim.model` writes |
| The network down: what was sent is not looked at again | A send out no longer waited for, written again once the network is up, its late confirm ignored | `sim.model` writes |

## 2. Where deCONZ v2 makes one

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A sub-device set up from its DDF: each item with a `default` and a `zcl` write function (`zcl:attr`, `zcl:cmd`, the deprecated `zcl`) gets one in WaitSync, its target the item's value or else the default, the change timeout an hour; `tuya` ones get none | **open** | |
| `state/on`: the DDF write function in a change when the item has one, the task queue not used; else the task's command, and a change in WaitSync with `SC_SetOnOff` that verifies it and sends it again | The commands `on`, `off` and `toggle`, each its On/Off frame and `state/on` its target, verified; the deCONZ v2 route's translation onto them **open** (§5) | `sim.model` commands |
| `state/bri`: a change only when the item has a DDF write function, with `state/on` when on was asked too | **open** | |
| `state/alert` none or select; `PUT /lights/<id>/config`'s items (startup values, `bri/min` and `bri/max`, `couple_ct`, `execute_if_off`, gradient, speed, reversed) in one change | **open** | |
| `PUT /sensors/<id>/config`: about 30 items (`devicemode`, `locked`, `mode`, `heatsetpoint`, …) | **open** | |
| Never: `ct`, `xy`, `hue`, `sat`, `effect`, scenes, groups; the task queue sends them, nothing verifies them. A group's action removes IKEA lights' `state/on` changes, which the group cast would contradict | **deviation, open** (§5) | |
| `/devices` (`rest_devices.cpp`): read only, "Unstable API to experiment"; the device and its sub-devices' public items with `value` and `lastupdated`, the DDF, an item's introspection (type, `minval`, `maxval`), DDF reload and policy, an install code | **open**: extended with writes and commands (§5) | |

## 3. The corpus

Of 484 DDFs, their items merged over the generic items as deCONZ v2 merges them (a DDF
item's own `read`, `write`, `default` first, else the generic item's):

- 614 items with a `write`: `zcl:attr` 489, `tuya` 104, `zcl:cmd` 21. 597 of them have a
  `default`; the 505 that are not `tuya` get a change at set-up.
- 102 of those 505 have no read function: none given, or `"read": {"fn": "none"}`
  where the attribute is read with another item's, as `config/bri/on_level` is with
  `config/bri/execute_if_off` in `ICZB-IW11D.json`.
- 22 write functions give `state.timeout` and `change.timeout`.

## 4. What deCONZ v2 leaves undone

Each read from the code, not seen on the bench.

1. **A change's end is told to no one.** The REST answer said success before the first
   send; a change that fails after 180 s, or an hour for a default, leaves a debug line.
2. **A route's answer is taken for the value.** `setLightState` sets `state/on` to the
   target before it answers; when the change fails, the item and every GET after say
   what the device never did.
3. **A default with no read function is not written** unless the device's value comes
   within the state timeout: Read finds no read function and the change fails (102
   items, §3).
4. **A sensor config of two items sends the first twice**: `PUT /sensors/<id>/config`
   declares one change before its loop and adds it after each item, so a and b make the
   changes [a] and [a, b] (`rest_sensors.cpp:743`).
5. **The state timeout waits for an event**: 5 s is the first event after 5 s, for a
   sleeper its next wake.
6. **Half of what a client sets is verified** (§2): which depends on the item and on
   whether the DDF has a write function.

## 5. Proposed

Not decided; for the owner, with M5's steps.

- **Three layers.** A deCONZ v2 route (`PUT /lights/<id>/state`) translates its body into a
  `/devices` operation on the sub-device; a `/devices` operation is a state change in
  the model; the model's change machine sends, verifies and tells. `/devices` is then
  the one place a write is defined, and the deCONZ v2 routes keep their answers on top of
  it: success at once, as the owner asked.
- **`state_change`, a pure machine per sub-device,** as `item_read` is: deCONZ v2's states
  and both timeouts, a deadline of its own, a request tag of a fourth kind, the
  model's `requestsOut` and reachability. Verified by `isHeard`; Read by
  `ZclCodec_ReadAttributesMfr`, or, with no read function of its own, by the item whose read
  covers its attribute (fault 3).
- **Every write a change**: lights' colour, sensors' and lights' config, the defaults at
  set-up. A route's targets go into one change, so fault 4 does not arise.
- **The outcome an event**: a log line, a counter on the page, and with M5 a WebSocket
  event on `/devices`. On a failure the item falls back to the last value heard and a
  `changed` event says so (fault 2): a change in the events deCONZ v2's clients see, so
  the owner's to decide.

What is not one device's items, and so needs more than a change of items:

- a group's action, which is a group cast; a scene's recall;
- a command with no item to end at: toggle, `alert`, an effect, a step of brightness;
- a parameter that is no item: `transitiontime`.

The owner, 2026-11-25, of the last two: "transiontime is just a parameter for a command
like brightness", and of `alert` and the effects: "same in the end these are commands
which end up being ZCL commands". So each is a command with its parameters, as `bri`
and its `transitiontime` are (`ddf-commands.md` §2); a command with no target ends when
its frame is confirmed.

## 6. The tree

The owner, 2026-11-19: "For the devices api note that everything could also be seen as
a tree, the legacy code does present this via the vfs and gui data view I like that
concept".

What deCONZ v2 has (`lib/doc/actor_model_vfs.md`, `lib/deconz/am_vfs.h`; de_web's tree in
`plugin_am.cpp`, std_otau2's in `std_otau_plugin.cpp`; the GUI's data view, which reads
it, is not in the tree read):

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Actor-model messages on any actor: list a directory (`url`, `index`, `max_count`; entries of a name, a directory flag, an icon; a `next_index`, 0 when done), read an entry (a type such as `bool`, `u8`, `str`, a mode, the time it was set, the value), and notifications changed (a `recursive` flag for a directory), added, removed, to the subscribers | **open**: the vendored actor model has the common message ranges (`AM_MESSAGE_ID_COMMON_REQUEST`, `_NOTIFY`), not these | |
| de_web's root: `.actor/name` and `devices`; `devices/<mac>` lists the device's items, an item's suffix split at `/` into directories (`cap/color/ct/min`), and `subdevices`; `devices/<mac>/subdevices/<uniqueid>/<suffix>` a sub-device's items | **open** | |
| A mode bit says an entry is writeable; no message writes one | **open** | |
| Every event of the queue is a changed notification of its url (`event_queue.cpp`, `PL_NotifyDeviceEvent`) | **open** | |
| std_otau2 an actor of its own, its tree its own (`.actor/name` = `ota`) | **open** | |

Proposed, for the owner:

- **One tree, `/devices` its face over HTTP.** The model serves the device part of it as
  de_web's VFS does; a GET of a directory lists it, or gives its subtree, a GET of an
  entry its value with its type, whether it is writeable and when it was set; a PUT of
  a writeable entry is a state change (§5); an entry's changed, added and removed are
  WebSocket events by its path. deCONZ v2's `GET /devices/<uniqueid>` and its
  introspection keep their shape (G4); the tree's paths are new beside them, deCONZ v2's
  item paths (`/devices/<uniqueid>/state/on/introspect`) already one level of it.
- **The deCONZ v2 resources one more face of it**: `/lights/<id>/state` is a set of the
  sub-device's entries, its `changed` events the entries' notifications.
- **Every actor may serve its part**, as std_otau2 does: the network, the store, the
  OTA later, each under its own name, so the web app can browse it all as the GUI's
  data view does, and the page's values (`webapp-plan.md`) are entries of it.

## 7. Commands

The owner, 2026-11-19: "For commands I think they should be defined like ddf items in
json and Javascript that they they can have a default implementation but can also have
specific changes per ddf".

deCONZ v2 has none: no DDF and no schema names a command; toggle, alert, effects, steps and
scene recall are C++ of the REST routes. So commands are a new part of the format, built
as items are built:

| Items, as deCONZ v2 has them | Commands, proposed |
| --- | --- |
| A generic item, a file of `generic/items/` (`resourceitem1.schema.json`): its name, datatype, access, and its default `parse`, `read`, `write` | A generic command, a file of its own directory (`generic/commands/`, a schema of its own): its name, its parameters (each a name, a datatype, a range, a default), and its default implementation in JavaScript, as an item's functions are an `eval` or a `script` |
| A generic sub-device (`generic/subdevices/`) lists its items, `items` and `items_optional` | It lists its commands too: a colour temperature light `on`, `off`, `toggle`, `alert`, `bri/step`, `ct/step` |
| A DDF's sub-device names its items; each takes from its generic item what it does not give itself (`Ddf_Compile`, as deCONZ v2's merge) | A DDF's sub-device names its commands, and gives what it changes: a device of its own On/Off command, a Tuya one its `tuya` send, another script |

A command's implementation runs as a parse function runs, in the DDF JavaScript of
`ddf-js-survey.md`, and its result is a state change (§5), so that a command and an
item's write are sent, verified and told the same way:

- the targets it sets, read from the items it may see (`Item`, `R.item(…)`) and its
  parameters: `toggle`'s `state/on` is the opposite of its value now;
- what it sends to reach them, when not the targets' own write functions: a ZCL
  command (`zcl:cmd`'s parameters and payload, as an item's write gives them), or a
  Tuya one;
- nothing to verify, where nothing is an item's: `alert`, an effect.

So the default `toggle` is a generic command, On/Off's 0x02 with `state/on` as its
target; a light that does not take 0x02 gives `toggle` in its DDF with its write of
`state/on` instead. The tree (§6) lists a sub-device's commands with their parameters,
and `/devices` runs one by its path; deCONZ v2's routes run them too (`"on": true` the
`on` command, `"alert": "select"` the `alert` command).

The format's part is written down before it is built, for the owner to decide on:
`ddf-commands.md` (2026-11-19), its schema and fields, the JavaScript a command has
beyond a parse function's, how a DDF changes a generic command, and where the generic
ones are.

The owner, 2026-11-19: "Then sending command requests to a device it would be good to
support one or more commands in one request. Also for a device we need to be able to
query which commands it supports that allows rest api clients to be more generic".

### Several in one request

Proposed:

- A request names a sub-device and a list of commands, each its name and its
  parameters, run in the order given. deCONZ v2's `PUT /lights/<id>/state` body is one:
  `{"on": true, "bri": 120, "ct": 300}` the commands `on`, `bri`, `ct`.
- Every command is checked before any is sent: a name the sub-device has, its
  parameters known and within their ranges. On `/devices` a request with a fault runs
  nothing and its answer names each fault; deCONZ v2's routes keep deCONZ v2's answer, a
  success or an error for each attribute, the good ones run.
- Their targets make one state change, verified together: `on` and `bri` end together
  or fail together; where two set the same item, the later wins. Their sends go in the
  request's order.
- The answer comes at once, a result per command; the outcome later, one event for the
  change, naming its commands.

On the bench (2026-11-27) an IKEA bulb given `{"bri": 150, "ct": 350}` ends at bri 4 or
5, ct 350: its sends go one after the other, Move to Colour Temperature arriving while the
level moves. Each alone lands where asked. Question 11 below.

### Its id, and the command queue

The owner, 2026-11-19: "Also such a request should have a ID so that a event could be
fired when the command was handled. Contrary to some legacy code a command should not
fill directly the aps queue but should be in a command queue".

What deCONZ v2 does, read from the code:

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| No request has an id; an answer says success for each attribute, and nothing follows it | An id, the model's; one event when it is handled; asked for and cancelled by it, forgotten once handled (below) | `sim.model` writes |
| The task queue (`processTasks`, `de_web_plugin.cpp`): at most 5 tasks running (`MAX_BACKGROUND_TASKS`), 2 to a device, 6 group casts, a task waiting while one to its destination is younger than 5 s, ordered tasks in turn, a task to a device not available dropped | The requests' queue in the model: 32 open, one send of a device's out at a time, before its reads | `sim.model` writes |
| Beside it, straight into the APS queue (`apsdeDataRequest`): a state change's functions (`SC_SetOnOff`, the DDF write functions through `ZCL_WriteAttribute`), Tuya's sends (`tuya.cpp`), and many of the REST routes' own (35 call sites in `rest_sensors.cpp`, 11 in `rest_lights.cpp`), with no limit of the task queue's | **deviation**: nothing a request sends goes to the network but through the queue, a command's frames too | `sim.model` writes |

The owner, 2026-11-19, of the id and the events: "request id asigned by our code",
"only handled/result. id might also be nice to be able to query still open requests for
the current status, and also to be able to cancel them".

Proposed, the id and the events as the owner answered:

- **An id for each request, p4's**: the answer names it, and so does the request's
  event. A client that gets the event before the answer (they come on two
  connections) matches it when the answer comes, or asks by the id.
- **One event, when it is handled**: its state change ended, finished, failed,
  cancelled, or replaced by a later request with the same targets, with each
  command's result. None when a frame is sent.
- **An open request asked by its id**: its state (waiting in the queue, sent, verifying),
  each command's, and how long it has left of its change timeout. Proposed: a GET of
  `/devices/requests/<id>`, the tree's `requests/<id>`; an id not open, or not known,
  404.
- **An open request cancelled by its id**: a DELETE of the same path. One still waiting
  leaves the queue unsent; one sent sends nothing more and is no more verified, what
  went out staying out; either way its event says cancelled. One that has ended cannot
  be.
- **A command queue in the model**, between the requests and the network: a request's
  state change waits there until the model sends it, within the limits reads keep
  (`requestsOut`, the device reachable, a sleeper only awake), and with a limit per
  destination as deCONZ v2's task queue has one. Bounded by a named constant; a request
  that finds it full is refused at once, with an error, and counted. A later request
  with the same targets replaces the waiting one, as deCONZ v2's equal state change does.
- **Commands before reads**: a device's queued commands go before its due reads, as a
  user waits for them and not for a read.

### Its handled event, on a WebSocket of its own

The owner, 2026-11-20, after the GU10 was switched off over `/devices` on the bench and
its request was found forgotten at the first look, half a second later: "Ok let's fix
these". A request forgotten once handled is as the owner chose (2026-11-19), so its
outcome reaches a client by its event alone.

Built so, the path and the event's shape p4's, for the owner to confirm:

- **The socket**: a WebSocket on `/api/<key>/devices/requests`, its key known; one
  with a key not known is refused 403, as deCONZ v2's unauthorized user. Each request's
  handled event goes to these sockets alone: deCONZ v2's stream on `/` (not built yet)
  never has it, as a deCONZ v2 client such as pydeconz fails on an event it does not know.
  The http actor keeps them apart as a stream of the API's site, which the rest actor
  names in its 101 (`http_msg.h`).
- **The event**: `{"e": "handled", "id", "r": "requests", "result", "t": "event",
  "targets": [{"item", "value", "verified"}], "uniqueid"}`, its keys in deCONZ v2's order,
  the uniqueid its sub-device's; result one of finished, failed, refused, cancelled,
  replaced, gone; each target as `GET /devices/requests/<id>` gives it.
- **Its order**: a client opens the socket before it posts, as the answer and the
  event come on two connections. An event waits for the http actor's slot, 8 at most,
  the oldest dropped when more come; one that no socket was open to take in 10 s is
  dropped. Every one is counted.
- A plain `GET` of the path is resource not available: no list of the open requests is
  built.

### What a sub-device supports

Proposed:

- A GET of a sub-device's commands (the tree's `…/commands`) gives each its name, its
  parameters (name, datatype, range, default, whether it must be given), the items it
  sets, and whether it is the generic one or the DDF's: all from the compiled DDF,
  nothing kept beside it. A device's GET gives each sub-device's.
- With deCONZ v2's introspection of an item (its type, `minval`, `maxval`) and each item's
  access, a client draws its controls from the answer and knows no device by name.

## 8. Questions

1. A group's action: a change for each member, whose first send is the group cast and
   whose verification is each member's (deCONZ v2 verifies none)? Or does a group stay
   outside `/devices`?
2. ~~A command on `/devices`~~: answered, commands are defined as DDF items are, a
   generic default per command and a DDF's changes (§7).
3. ~~A failed change~~: answered, the owner, 2026-11-25: "im not sure for the changed
   event, do as you suggest for now": the item falls back to the last value heard, and a
   `changed` event says so (§5), until the bench shows otherwise.
4. Commands in the tree (§6, §7): listed under the sub-device's `…/commands`, and run
   by a request to `…/commands` with a list (§7), so that list, read, write and the
   notifications are the whole of `/devices`? The VFS has no write and no command yet.
   **Built so, 2026-11-20, as proposed**, for the owner to confirm: `GET` and `POST`
   of `…/subdevices/<uniqueid>/commands` (`ddf-commands.md` §10).
5. Does a scene's recall, or a group's command, become a command of the group's (a group
   as a sub-device of its members, its commands sent as a group cast), or wait?
6. Several commands in one request (§7): on `/devices`, one fault refuses the request
   whole, as proposed, or the good ones run, as deCONZ v2's routes do? **Built so,
   2026-11-20, as proposed**: refused whole, the command's index and why in deCONZ v2's
   error, for the owner to confirm.
7. A writeable item (`config/locked`): a command of its own, `set`, so the list of
   commands is all a client can do, or written by its path, apart from the commands?
8. ~~A request's id~~: answered, p4's (§7).
9. ~~Its events~~: answered, one when it is handled, and an open request asked for and
   cancelled by its id (§7).
10. ~~A request that has ended~~: answered, the owner, 2026-11-19: "yes forget once
    handled": its id is 404 once its event is sent.
11. bri and ct at once (§7, bench 2026-11-27): a request's next send held until the last
    one's transition has passed, for every light, and a group's alike (`groups-plan.md`
    §4.4)? deCONZ v2 sends them as its queue takes them, as p4 does now.
