# The layers p4 grows into

Where every responsibility of legacy deCONZ lands, so a feature added later is a module
added, not a rewrite. `architecture.md` §1 holds the layers as they are; this is where
they go. 2026-11-23.

The owner, 2026-11-23: "the model in my min is a data model. but on a quik look it
seems to do a lot more which smells like bad architecture"; "module and file names
should be logical and not tiny things which grow into monsters as the legacy code did";
"'the device owns THE model' is still strange to me since we'll also have other parts
with data like groups, rules, schedules etc"; "ideally we don't have to rewrite half of
the code base as we're adding features in future"; on the names: "I dont understand
what act/ does perhaps find a better name to it", "ext/ is also not descriptive".

## 1. The layers, bottom up

| Layer | Holds | Sees not |
| --- | --- | --- |
| `zcl` | ZDP and ZCL frames, bytes both ways | anything above |
| `model` | **all the data, passive:** resources of every kind (a device, a sub-device, a group, a virtual sensor, an alarm system, the config) and their items, each item with a model descriptor (name, type, range, flags, as legacy's `ResourceItemDescriptor`); setters, change events, a read-only view | the network, DDFs, scripts, REST |
| `aps_scheduler` | every request to a device: pacing, at most so many out at once and to one device, a sleeper's held until it is awake, priority. `net` stays the transport; the budgets now spread over the model (`DEVICE_REQUESTS_OUT_MAX`, `DEVICE_INTERVIEWS_AT_ONCE`, `DEVICE_BINDINGS_AT_ONCE`) move here | behaviour |
| `aps_router` | every frame from a device given to the behaviours it concerns; a ZCL default response decided once all have had it | behaviour's state |
| behaviours, peers | `device` (interview, DDF match, bindings, reads, requests and commands, the DDF functions on frames), `zcl_server` (the coordinator answering devices: OTA, Time, Basic, IAS enrolment, Poll Control), later `group`, `alarm`, `gateway`, `rule`, `schedule` | each other: they meet in the model's events |
| `rule_action` | a write as legacy has one, an address, a method and a body, made a typed action once and given to the behaviour that owns it: REST's, a rule's, a schedule's | REST |
| `core` | the core thread's actor: owns the model and turns the behaviours; one deadline for all | |
| `keep` | the model and zll.db, every table, on the store's thread | behaviour |
| `rest`, `webapp` | the API, a module a resource; the page and `/stats`. Read the view; write through `rule_action` | the model's insides |
| `http_client` | the HTTP requests p4 makes of other hosts, on the io thread: webhooks, the OTA index, discovery (SSDP's UDP is `gateway`'s) | |

Named as the owner asked, 2026-11-23: "if it is about rules /act should have something
with rules in it. same for tx, if it is a aps scheduler, name it like that, /ext seems
to be about web requests, here 'client' would tell me nothing about that". So
`rule_action` (a rule's or a schedule's action, which REST's writes take too, as a
rule's action is a REST write in legacy), `aps_scheduler`, `aps_router` beside it,
`zcl_server`, `http_client`; `core` is the owner's to veto.

## 2. Rules

- **The audit holds the shape.** Layers of one rank (the behaviours) include none of
  each other's headers; `model` sits below `net`, `js` and `ddf` in the audit's order,
  so it cannot see them.
- **Data in the model, state of behaviour in the behaviour.** A device's identity (its
  address, descriptors, manufacturer, model, the DDF chosen) and `state/reachable` are
  data; its interview, binding round, reads, open requests, failure counts are
  `device`'s, in a table of its own keyed by the device.
- **A DDF is one producer of items, not their definition.** An item's DDF link and its
  parse, read and write functions are `device`'s, beside the item; the model's setter
  takes the model's own value, and legacy's Qt conversions are `device`'s adapter over it.
- **One owner for each write.** A write that touches several behaviours goes to one;
  the others follow its events (a group's lights, a sensor's `config/group` bindings).
- **REST answers from validation and queueing**, never waiting on a device.
- **Names unique in the tree** (include paths are flat): `device_bind.c`, not `bind.c`.
  One file a concern, its glue; a concern's pure state machine a module beside it,
  named for what it is (`state_change.c`, `bind_round.c`), as `coding-rules.md` §2 keeps
  a machine's core apart from what drives it. A file splits by concern, never by size
  alone. A layer only named gets no directory until its first module.

## 3. Steps

Each green in the three builds, both audits clean; a move checked move-only as the
split of `model.c` was. Each counts what follows it: suite and fuzz names
(`unit.model_*`, `fuzz_model_*`), `testing.md`'s tables, the CMake libraries, the parity
documents that cite paths, `module-map.html`.

1. **The audit's ranks** (done 2026-11-23). Done when a behaviour including another's header fails.
2. **`zcl`** (done 2026-11-23): `model_zdp`, `model_zcl` moved, renamed. Done when nothing in `model`
   decodes a frame.
3. **`device`** (done 2026-11-23, with the actor moved up to `core` as `core_actor`, since it turns the device layer): the interview, bind, read, change, parse, requests, match and the
   tag moved from `model` with the glue of `model.c`, still on today's structs. Done when
   `model.c` holds only the tables and their setters.
4. **State out of the model** (done 2026-11-23: the state a table of the device layer's, `Devices`; the events split by meaning, numbered apart; the pure machines in `device` beside their glue; left: `ModelStats` still counts what the device layer does, so `/stats` is unchanged): `ModelDevice` and `Model` lose `Interview`, `BindRound`,
   `ItemRead`, the requests, the read tick, the send counts, the learnt nodes, the DDF
   pointers; `ModelEvent` loses its bind, stray and request members, which become
   `device`'s events. Done when `model.h` includes no machine. Cost: `ModelStats`
   splits, and with it what `/stats` shows (`stats_json.c`).
5. **Generic resources and items**: the descriptor, the kinds, the read-only view;
   REST and the web app read through the view only. Done when `model` is below `ddf` in
   the audit's order.
6. **`keep`**: `model_keep`, `model_restore` moved. Done when the model knows no table.
7. **`aps_router`, `aps_scheduler`, `zcl_server`**: the routing of `Device_OnIndication` and
   `Device_OnConfirm`, the budgets, the OTA answer. Done when a frame reaches `device` and
   `zcl_server` through `aps_router` alone, and every request leaves through `aps_scheduler`.
8. **`core`**: `model_actor` moved and renamed. Done when nothing above `core` names the
   model's actor.

**Later, each a module where its seam already is:** `rule_action` where REST's writes now
call the model's actor, one function an intent; `group`, `alarm`, `rule`, `schedule`,
`gateway` as behaviours on the model's events; `http_client` beside the http actor. Legacy's
couplings to keep in sight when they come (the survey of 2026-11-23): a set item's
`lastupdated`, ETags and save; `config/group`'s bindings and groups; a group's
`any_on`/`all_on` from its lights, and lights from group commands and scene recalls;
scenes and memberships on the devices, read back; OTA starving polls and saves; the
alarm system writing onto keypads; vendor hacks as a table keyed by DDF, not inline.
