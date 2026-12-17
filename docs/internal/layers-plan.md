# The layers p4 grows into

Where every responsibility of deCONZ v2 lands, so a feature added later is a module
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
| `zcl`, `zdp` | ZCL frames, and ZDP frames, bytes both ways, peers | anything above, and each other |
| `model` | **all the data, passive:** resources of every kind (a device, a sub-device, a group, a virtual sensor, the config) and their items, each item with its definition, read from the item files (name, type, access, range, values); setters, change events, a read-only view | the network, DDFs, scripts, REST |
| `apsde` | every APSDE-DATA.request of the core thread through one send, tagged with the owner its confirm goes back to; the ZCL and ZDP sequence numbers; the count of requests out every sender keeps below `APSDE_REQUESTS_OUT_MAX`. Still to come: pacing to one device, a sleeper's held until it is awake, priority, and the per-device budgets (`DEVICE_INTERVIEWS_AT_ONCE`, `DEVICE_BINDINGS_AT_ONCE`) | behaviour |
| `api_path` | deCONZ v2's API paths: a path split as deCONZ v2 splits a request's, and what it names for a method, the one table a client's call and a rule's action are routed by | the model's data, behaviour |
| behaviours, peers | `device` (interview, DDF match, bindings, reads, requests and commands, the DDF functions on frames), `zcl_server` (the coordinator answering devices: OTA, Time, Basic, IAS enrolment, Poll Control), later `group`, `alarm`, `gateway`, `rule`, `schedule` | each other: they meet in the model's events |
| `api_state` | what the API reads of the core, and the object a route names found in it: a GET's, a client's and a rule's | REST |
| `api_write` | a write as deCONZ v2 has one, an address, a method and a body, made a typed action once and given to the behaviour that owns it: REST's, a rule's, a schedule's | REST |
| `core` | the core thread's actor: owns the model and turns the behaviours; one deadline for all | |
| `db` | the model and zll.db, every table, on the store's thread | behaviour |
| `rest`, `webapp` | the API, a module a resource; the page and `/stats`. Read the view; write through `api_write` | the model's insides |
| `http_client` | the HTTP requests p4 makes of other hosts, on the io thread: webhooks, the OTA index, phoscon.de's discovery | |
| `graphics` | the graphic files: a file's structure checked, the library of them, low so that `ddf`'s bundles may use it (2026-12-01) | everything above |
| `discovery` | how a client on the LAN finds the gateway: SSDP on its own thread and `/description.xml`, the identity asked of `rest` (2026-11-30, `homebridge-plan.md` step 5) | the model |

Named as the owner asked, 2026-11-23: "if it is about rules /act should have something
with rules in it. same for tx, if it is a aps scheduler, name it like that, /ext seems
to be about web requests, here 'client' would tell me nothing about that". So
`rule_action` (a rule's or a schedule's action, which REST's writes take too, as a
rule's action is a REST write in deCONZ v2), `aps_scheduler`, `aps_router` beside it,
`zcl_server`, `http_client`; `core` is the owner's to veto.

`api_path` taken out of `rule_action` (now `api_write`), which had come to route REST's GETs too, below it and REST
both, as a review asked (the owner, 2026-11-28: "good points yes proceed with all of that").

`api_state` taken out of `rule_action`, which had come to find what a GET names too, between
the behaviours, whose rules and schedules it reads, and the writes, whose rule's GET action asks
it; and `rule_action` named `api_write`, for every client's write it carries, a rule's action
being one: `api_path`, `api_state`, `api_write` in rank order (the owner, 2026-11-28: "yes if it
makes more sense to what happens in the code lets do this").

`zdp` taken out of `zcl`, its peer: the device profile and the Cluster Library are two things
(the owner, 2026-11-28: "from a architecture perspective these should be two seperate things").

What reads and writes zll.db is named for it, `db`, not `keep` (the owner, 2026-12-16): the
layer of the model's rows is `db`, `model_keep` became `model_db`, and zigbee's `net_keeper`, which
loads the network's state at the start and saves it while it runs, became `zigbee_db_sync`; its rows
stay `zigbee_state_db`'s. `store` stays the thread and the SQL access.

The module of the Zigbee network is named for its protocol, `zigbee`, not `net` (the owner,
2026-12-17), so that a Thread or Matter network can later sit beside it under its own name.
Its APS data service keeps the specification's names: `ZigbeeApsDataRequest`,
`ZIGBEE_M_APS_DATA_CONFIRM`, `ZIGBEE_M_DEVICE_ANNCE` and their kin.

The requests of the core thread leave through `apsde`, named for the specification's APS data
entity, which phoscon_zbstack's own `aps` and `Aps_` names leave free; it takes the place of the
planned `aps_scheduler`. The neighbour tables' round left the device layer for `zdp_mgmt_lqi`
(2026-12-17, the review of the Zigbee path the owner asked for).

Code sits in the directory of the protocol it speaks, so a reader who knows the specification
finds it there; ZDO's and ZDP's code alike is in `src/zdp/` (the owner, 2026-12-17). A module of a
higher rank may share its protocol's directory with a lower one: its files are those whose names
start with its own, `zdp_mgmt_lqi` beside `zdp_codec`, and the audit's `SHARED_DIRS` names it.

A request asks for an APS acknowledgement as deCONZ v2 asks for it at the same send (the owner,
2026-12-17: roughly as v2 uses them). v2 has no one rule: its bindings, writes, a light's state,
the IAS Zone's CIE address and its OTA answer are acknowledged; its interview, reads, reporting
configuration, Mgmt_Lqi_req, the delete's Mgmt_Leave_req, Groups and Scenes commands and its
other replies are not, and a groupcast never is. Each send passes its choice to `Apsde_ZdpUnicast`
or `Apsde_ZclUnicast`.

The core's load, restore and writes of zll.db are a pure module of the core, `core_db_sync`, called
by the core actor as `zigbee_db_sync` is by zigbee's; moving `model_db` into the `db` layer stays step 6
(the owner, 2026-12-16).

scrypt is no TLS: OpenSSL's loading is `openssl` (`openssl.c`), the one pair of libssl and
libcrypto opened at run time and the table of their functions; `tls` keeps TLS on it, and
`crypto` holds scrypt and deCONZ v2's `$scrypt$` hash of an alarm code, which was `core_alarm.c`
(the owner, 2026-12-16).

The core actor's code for the rules and the alarm system moved out (the owner, 2026-12-16, on a
review's proposal): a rule condition's item and the id of a uniqueid are read through `api_state`
(`ApiState_RuleItem`, `ApiState_RuleIdOf`); a group's `any_on`/`all_on` change is detected by
`group` (`Group_OnLightState`); the alarm system's panel status on the keypads and the keypads'
IAS ACE Arm, Emergency, Fire and Panic commands are `core_keypad`, a module beside the actor.

## 2. Rules

- **The audit holds the shape.** Layers of one rank (the behaviours) include none of
  each other's headers; `model` sits below `zigbee`, `js` and `ddf` in the audit's order,
  so it cannot see them.
- **Data in the model, state of behaviour in the behaviour.** A device's identity (its
  address, descriptors, manufacturer, model, the DDF chosen) and `state/reachable` are
  data; its interview, binding round, reads, open requests, failure counts are
  `device`'s, in a table of its own keyed by the device.
- **A DDF is one producer of items, not their definition.** An item's DDF link and its
  parse, read and write functions are `device`'s, beside the item; the model's setter
  takes the model's own value.
- **The item files are the items' definition.** The generic items' JSON
  (`devices/generic/items/`) defines each item, its datatype, access, range, values and
  default; the C code holds nothing keyed by an item's name, so an item is added or
  changed without touching it. What deCONZ v2 keys by name and the files cannot yet say
  becomes a key of the item schema, or a behaviour's own. The owner, 2026-11-23: "ideally
  this should be generic, since the item json files are supposed to contain everything in
  order for the c code base to be generic and doesn't need to hard code anything here,
  this would allow us to add/modify items without having to touch the c code base".
- **No Qt conversions.** An item's value is of p4's own types, with p4's own rules of
  what each takes, written by p4's JSON writer; deCONZ v2's Qt conversions, and the fixtures
  that hold them, go. The owner, 2026-11-23: "the Qt style vonversion should go, the
  reason this was done in legacy code is to provide proper json output and internal Qt
  oddities. since we jave our own json write and parse functions, we should only care
  about the proper input/outputs". The rules are chosen from what the DDFs' scripts set (`item-definitions.md`).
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
documents that cite paths, the figures in `docs/diagrams/`.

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
5. **Generic resources and items** (under way, 2026-11-23: the item files built in and fixed, the definitions the model's, the DDF links and the reads' state the device layer's, p4's rules of what an item takes; `model` below `zigbee`, `js` and `ddf` in the audit's order, the network's state the device layer's. the two rules the owner left open decided 2026-11-24. the time items, compact inside, written and stamped as their files say, 2026-11-24. the device's own resource, its sub-devices nested in it, its items those a matchexpr reads, 2026-11-24. Left: what `src/` still names by an item, each name's place in `item-definitions.md` §5, the device's rows `model_db` writes by name going with step 6; the read-only view, which the owner put after the web app's controls, 2026-11-24, choosing "Controls first", so that it is designed knowing what they read and write): the item definitions read from the item files, the
   kinds, the read-only view; REST and the web app read through the view only. Done when
   `model` is below `ddf` in the audit's order and nothing in `src/` names an item but
   to find it. Its surveys, the rules and what is open: `item-definitions.md`.
6. **`db`**: `model_db`, `model_restore` moved; the device's rows written from the items' definitions, not by name. Done when the model knows no table.
7. **`apsde`, `zcl_server`**: the routing of `Device_OnIndication` and
   `Device_OnConfirm`, the budgets, the OTA answer. (`apsde` built 2026-12-17: every request
   leaves through `Apsde_DataRequest`, every confirm goes back to its owner, the sequence
   numbers and the count of requests out are its; the Mgmt_Lqi round a module of its own,
   `zdp_mgmt_lqi`; every indication read once by `Apsde_OnIndication`, its ZCL header with it,
   and handed to the receivers the core adds in order, zcl_server last to decide the Default
   Response. Left: pacing to one device, a sleeper's requests held until it is awake.) Done when a
   frame reaches `device` and `zcl_server` through `apsde` alone, and every request leaves through
   it.
   (`zcl_server` begun 2026-11-27, `zcl-server-plan.md`: the core gives it each frame after
   `device`, with what `device` made of it; the OTA answer and the Default Response moved
   into it; its answers go out through `device`'s budget until `aps_scheduler` holds it.)
8. **`core`**: `model_actor` moved and renamed. Done when nothing above `core` names the
   model's actor.

**Later, each a module where its seam already is:** `api_write` where REST's writes now
call the model's actor, one function an intent (built 2026-11-28: `src/api_write/`, a rank
between the behaviours and `core`, every write of the REST API's but `/devices`, a client's and a
rule's or schedule's alike, through one sink the core gives; the runner gone, `rules-plan.md` §6;
the paths of both routed by `api_path`'s one table, as deCONZ v2's rule actions are requests to the
same handlers); `group`, `alarm` (built 2026-12-01: `src/alarm/`, holding the alarm system's own
items, as deCONZ v2's alarm system is a resource of its own, `alarm-plan.md`), `rule`, `schedule`,
`gateway` as behaviours on the model's events; `http_client` beside the http actor. deCONZ v2's
couplings to keep in sight when they come (the survey of 2026-11-23): a set item's
`lastupdated`, ETags and save; `config/group`'s bindings and groups; a group's
`any_on`/`all_on` from its lights, and lights from group commands and scene recalls;
scenes and memberships on the devices, read back; OTA starving polls and saves; the
alarm system writing onto keypads; vendor hacks as a table keyed by DDF, not inline.
The C code knows no vendor: a vendor's quirk is data in its DDF, never a name or code in
`src/` (the owner, 2026-11-27: "the c code shouldn't know about Busch Jaeger or vendors
(at least as general rule) so ideally vendor specific quirks are part of the DDFs"). The
three zcl_server held (TRADFRI's application version, Legrand's 0xF000, Busch-Jaeger's OTA
ABORT) are `devices/quirks/`'s (`ddf-quirks.md`).

**Left of the refactoring, 2026-11-29** (paused there for the release plan,
`release-plan.md`): `api_path`'s `ApiRoute_` prefix beside `ApiState_` and `ApiWrite_`;
`RestGroups_Group`, which only a suite calls; the sims' raw 0x0104; `api_state` in the
core's figure and `core.md`. Done 2026-12-17: REST reads the state through
`CoreActor_State`, the core actor is `RT_ACTOR_CORE`, and `/devices`' writes go through
`api_write`. Both rules the owner had left open stay (2026-11-29, `coding-rules.md` §5
and §6).
