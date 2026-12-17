# deCONZ next: goals and building plan

2026-11-15. A living document: it starts with the goals and grows into the
building plan, so that each prototype is built better than the last, until one
becomes the actual application. This copy, in prototype 4's tree, is the one
maintained; the first draft was `deconz/tmp/deconz_next.md`.

## 0. Why

Prototypes 1–3 (their plans are `deconz/tmp/zbstack.md`, `zbstack_02.md` …
`zbstack_07.md`, untracked in the deCONZ tree) run deCONZ v2 on Phoscon RCP firmware and the host-side stack `phoscon_zbstack`.
Their purpose is to gather experience. The goal they move towards is a cleaner
deCONZ, written new, that keeps what users and integrations depend on and
drops what holds the deCONZ v2 code back.

Prototype 4 is the first of these: a completely new project from scratch in
this repository (deCONZ prototype 4, 2026). More prototypes will follow.

Anything below about the deCONZ v2 code that hasn't been checked against the code
is marked **unverified**.

## 1. Goals

Numbered so later sections and decisions can refer to them.

### Product

- **G1 One application.** A single headless program. No GUI, no plugin split
  between the application and the REST plugin, and no separate helper processes
  needed for normal operation.
- **G2 No Qt.** No dependency on Qt, neither for the event loop, containers,
  strings, networking, SQL nor JavaScript.
- **G3 Cross platform.** Linux, macOS and Windows are first tier. Others, such as
  the BSDs, should be easy to port. The same code base builds and runs on every
  platform; differences live only behind the platform abstraction (G9).
- **G4 REST API and WebSocket 100 % compatible with deCONZ v2.** Same
  resources, attributes, value ranges, error codes and event shapes, so existing
  apps (Phoscon App, Home Assistant, ioBroker, …) work unchanged. There are two
  API surfaces:
  - the **deCONZ v2 resources** (`/lights`, `/sensors`, `/groups`, …), kept
    compatible;
  - the **general `/devices` path**, which will be extended in future (commands,
    better abstraction, robustness).

  The deCONZ v2 resources are mapped on top of `/devices`, and every write is a state
  change in the model (the owner, 2026-11-19: "the legacy api should ideally be mapped
  on top of the modern /devices api which aims for a clean implementation but needs to
  be extended with commands and similar functionality";
  `docs/internal/state-change-parity.md`).
- **G5 Full DDF support.** Existing DDF files and bundles load and behave as in
  deCONZ v2, including the DDF JavaScript expressions (G12). Device-specific
  behaviour lives in DDF/JS, not in code.
  Commands are a new part of the format, defined as items are, in JSON and
  JavaScript, a generic default per command and a DDF's changes (the owner,
  2026-11-19; `docs/internal/state-change-parity.md` §7).

Compatibility is measured by tests, and by comparing against a live network and
deCONZ v2 side by side (the owner, 2026-11-15), on bench setups built for it, the
bench network of prototypes 1–3 first. deCONZ v2 has many device-specific quirks in its
C++ code; the new code handles them through DDF/JS, so what DDF must be extended with
is found out. They come later: first the many devices that already work fully through
DDF. The quirks are spread over the deCONZ v2 code and are found by its heavy use of
modelid and manufacturer code checks. `/devices` is extended first, with writes and
commands, as the deCONZ v2 resources stand on it (2026-11-19, G4).

### Zigbee

- **G6 Robust coordinator and device handling.** The network keeps running, and
  recovers on its own, through RCPs restarting, devices rejoining, address
  changes, lost frames, misbehaving firmware and power cuts. Device handling (interview,
  binding, configuration, polling, OTA) converges to the right state without
  user action.
- **G7 Strong focus on state machines.** Every component with a lifecycle (the
  network, each device, each request, the RCP link, the interview, OTA, …)
  is an explicit state machine: named states, defined events, all transitions
  in one place and observable in the log and tests. No hidden state spread over
  flags and timers.

**The stack is phoscon_zbstack** (the owner, 2026-11-15): it has similar goals and
style, and its development is in our hands. It is a separate, general project, not
coupled to deCONZ: deCONZ uses its interfaces and doesn't reach into it, and what
deCONZ needs is asked of the stack project, not patched locally. It aligns with the
Zigbee specification, not with deCONZ: a need is put to it as what the specification
asks of a stack, with the clause, never as a deCONZ need. It is pinned from its public
repository, https://github.com/dresden-elektronik/phoscon-zbstack, by tag and commit
(the owner, 2026-11-17: "we'll use the public version from now on but can also have
the private clone … as remote if needed"); a change not public yet may come from the
owner's public clone. Its history starts anew there, so
older notes' commit ids name the private branch of their time. What it was asked for
and when is `docs/internal/status.md` §3.

**The firmware is Phoscon RCP only** (the owner, 2026-11-15): no deCONZ v2
firmware protocol.

### Code

- **G8 C99.** Plain C99 throughout, like `net_core` in prototype 3.
- **G9 Full platform abstraction.** One narrow layer for everything the OS
  provides: serial ports, sockets, files, time, timers, threads, entropy,
  and process lifecycle. Nothing above it calls the OS or libc directly.
- **G10 Own base libraries.** Internally the code uses only its own functions and
  the owner's `U_*` libraries (strings, streams, threads, …). External
  libraries are reached only through an abstraction, which keeps them replaceable.
- **G11 Static memory.** No general-purpose heap in steady state. Memory is
  sized up front: static tables, memory arenas and bump allocators with clear
  lifetimes (per request, per event, per DDF load, …). Limits are explicit and
  visible, and running out is a handled, logged condition, not a crash.
- **G12 TLS and JavaScript behind interfaces.**
  - **TLS:** the SSL backend is abstracted as in deCONZ v2, so it can be
    switched. OpenSSL is the default.
  - **JavaScript for DDF:** instead of an external JS engine as in deCONZ v2,
    our own minimal interpreter, which only covers what DDF scripts use; it fits
    G10 and G11 (no hidden heap). Decided on the survey,
    `docs/internal/ddf-js-survey.md`.
- **G13 A high-quality test harness.** Maintained throughout the project, and
  kept structured instead of growing into a pile of random tests. Each test has
  a reason to exist and a place in the structure (unit tests of state machines
  and libraries, simulated network and devices, REST/WebSocket compatibility
  against deCONZ v2, DDF behaviour, hardware-in-the-loop on the bench).
- **G14 Very clean architecture.** Small components with one job each, clear
  ownership of data, defined interfaces between them and dependencies in one
  direction only. A newcomer can find where something happens.

## 2. Where decisions are kept

A decision the owner takes is written, with its date and the owner's words where they say
more than the rule, into the document it concerns, unnumbered: there is no index of
decisions (2026-11-18).
Decisions grow and lose their value once the code holds them, so a record is made leaner
or dropped over time (2026-11-28). Where to look:

| Subject | Document |
| --- | --- |
| the stack, the firmware, compatibility, the bench setups | this plan, §1 |
| actors, the store and zll.db, sockets and TLS, the options and their defaults | `docs/internal/architecture.md` §2, §4, §6, §7 |
| the layers p4 grows into, what lands where | `docs/internal/layers-plan.md` |
| the vendored libraries and extending them, style, naming, memory, text and atoms | `docs/internal/coding-rules.md` |
| the memory configurations | `docs/concepts/memory.md` |
| simulated devices, fuzzing | `docs/internal/testing.md` |
| the DDF interpreter | `docs/internal/ddf-js-survey.md`, `ddf-fixes.md` |
| when a DDF is compiled, the DDF arena | `docs/internal/ddf-load-plan.md` |
| bindings and their removal | `docs/internal/binding-parity.md` |
| the interview, the match of a device to its DDF | `docs/internal/interview-parity.md` |
| what p4 answers to a device's frames, the ZCL Default Response | `docs/internal/answer-parity.md` |
| the coordinator's endpoint, its server and client clusters: Basic, Time, IAS Zone, IAS ACE | `docs/internal/zcl-server-plan.md` |
| deleting a device, forgetting its link key | `docs/internal/delete-plan.md` |
| items' definitions, what may be set on one | `docs/internal/item-definitions.md` |
| what is kept in zll.db of a device's items | `docs/internal/db-parity.md` |
| the REST API and WebSocket | `docs/internal/http-plan.md` §8 |
| writes, state changes, the deCONZ v2 resources on `/devices`, the tree | `docs/internal/state-change-parity.md` |
| commands in DDFs, their format | `docs/internal/ddf-commands.md` |
| a DDF's vendor functions as JavaScript, `zcl:cmd` for items | `docs/internal/ddf-function-scripts.md` |
| vendor quirks, what the coordinator answers a device unlike every other | `docs/internal/ddf-quirks.md` |
| the web app | `docs/internal/webapp-plan.md` |
| the documentation, its site | `docs/internal/docs-plan.md` |
| `/lights` on top of `/devices` | `docs/internal/lights-plan.md` |
| `/sensors` on top of `/devices` | `docs/internal/sensors-plan.md` |
| `/groups` and scenes | `docs/internal/groups-plan.md` |
| rules and schedules | `docs/internal/rules-plan.md` |
| `/resourcelinks` | `docs/internal/resourcelinks-plan.md` |
| homebridge-deconz on p4, the order of its gaps | `docs/internal/homebridge-plan.md` |
| Home Assistant's deCONZ integration on p4, its gaps and bench steps | `docs/internal/homeassistant-plan.md` |
| the web app's network map, neighbours, frames | `docs/internal/network-map-plan.md` |
| graphics: their file, the library, what p4 serves of them | the local graphics plan, untracked (2026-12-07); `AGENTS.local.md` says where |
| what is asked of phoscon_zbstack and the u_* libraries | `docs/internal/status.md` §3 |
| the public release, what parity still lacks | `docs/internal/release-plan.md` |

## 3. Recommendations: actor layout

Concurrency is actors on `U_thread` (`docs/internal/architecture.md` §2); the layout
below is the working assumption, not decided as a whole (Q14), the io thread's part
settled for the REST API (`docs/internal/http-plan.md`). Based on prototype 3, where `net_core` already runs as
actors on the actor model library (deCONZ's `src/3rdparty/actor_model`, on
u_threads and u_library), and on the rules there (`zbstack_07.md` §2).

```
  thread main                         thread net/<n>, one per network
   model actor                         zigbee actor
    devices, resource items,            phoscon_zbstack, RCP serial link,
    groups, scenes, rules, schedules,   APS queue and flow control,
    device state machines, DDF JS       parameters, network state
        ▲   │                               ▲   │
        │   └──── actor messages only ──────┘   │
        │                                       ▼
  thread io                           thread store
   http actor: HTTP, WebSocket, TLS    store actor: the only zll.db connection
  thread discovery
   discovery actor: SSDP, description.xml
  thread ddf                          thread log
   ddf actor: loads and checks DDFs    log writer
```

- **A1 Actors own data; threads only host them.** Each piece of data has exactly
  one owning actor. Others get copies in messages or immutable hand-overs, never
  shared pointers. Threads are chosen by what blocks (serial, disk, sockets,
  heavy parsing), not by domain, and one thread may host several actors.
- **A2 One model actor owns everything the REST API shows:** devices, resource
  items, groups, scenes, rules, schedules. These are closely linked: an item
  change drives rules, groups and WebSocket events in one step. Split over
  actors, each of those would be a message round trip. The model actor never
  blocks: no disk, socket or serial I/O of its own. It can be split later if
  measurements call for it.
- **A3 Device state machines live in the model actor, one per device, not one
  actor per device.** Hundreds of actors with their own queues cost static
  memory for nothing. As in prototype 3 (R3), the device state machine is the
  only one that decides what to query and when. The model also holds what
  prototype 3's node_store held: node descriptors and the IEEE↔NWK map.
- **A4 One zigbee actor per network**, as `net_core` in prototype 3. It owns the
  stack and the RCP and never sees devices (p3 R1). Its interface is what
  prototype 3 proved:
  - APS requests and confirms, with capacity-based flow control;
  - indications;
  - network state, joins, departures and address changes;
  - stats.
- **A5 The store actor is the only owner of the zll.db connection.**
  - Writes are messages, batched into transactions, so no other thread waits on
    the disk.
  - Reads happen at startup, before the other actors start. At runtime the
    owners hold their data in memory, so runtime reads are avoided.
  - Network state that must not be lost (frame counters, keys) is written with
    priority and is the last thing flushed at shutdown. Prototype 3 showed the
    cost of a lost frame counter: replay rejects.
- **A6 The http actor does HTTP, WebSocket and TLS on the io thread.**
  - A REST request is parsed and checked there and sent to the model as a
    message; the model's answer comes back as a message and is written as JSON
    by the http actor.
  - The model publishes changes as event messages; the http actor fans them out
    to the WebSocket clients.
  - This keeps socket I/O and TLS latency away from the model, at the price of
    one round trip per request.
- **A7 The ddf actor loads DDFs off the main thread.** Reading and checking
  hundreds of JSON files and bundles is slow. The result is an immutable,
  compiled DDF in an arena, whose ownership is handed to the model. JS is
  evaluated in the model, since it needs the items and runs within item
  handling, with a bump arena reset after each evaluation (G11).
- **A8 Messages have a fixed maximum size**, come from a fixed pool and travel on
  bounded queues. A full queue is a handled condition with backpressure, like
  `ZIGBEE_APS_CAPACITY` in prototype 3. Large payloads (a compiled DDF, OTA image
  blocks) are handed over by arena ownership, not copied. (Prototype 4 uses the
  actor service's encoded messages, up to 4096 bytes, rather than C structs:
  `docs/internal/architecture.md` §2.)
- **A9 Each actor has a lifecycle state machine** (starting, running, stopping)
  under one startup order: store loads, model, ddf, net, http. Shutdown runs in
  reverse, with the store flushing last.
- **A10 Timeouts are messages.** Timers (`U_timer`, its actor in deconz-lib)
  deliver timeouts to state machines as events, so no state machine polls a
  clock (G7).
- **A11 The actor boundaries are the test seams (G13).**
  - Each actor runs alone, driven by scripted messages.
  - A simulated zigbee actor, with the same messages and simulated devices, drives
    the model without hardware.
  - Message logs recorded on the bench can be replayed.
- **A12 Logging never blocks.** Each thread writes into its own ring buffer and the
  log thread writes them out.

## 4. Open questions

- **Q14 Actor layout.** Owner's decision on the recommendations in §3.
- **Q15 Model split.** Should rules, groups or scenes ever be actors of their own,
  and what would we measure to decide (A2)?
- **Q16 REST round trip.** Is one message round trip per REST request fast enough
  for bursts from apps, or does the http actor need a published read-only
  snapshot for GET requests (A6)? Answered with the REST API's shape
  (`docs/internal/http-plan.md` §8): the rest actor beside the model, no snapshot
  unless a measurement asks for one.
- **Q17 DDF reload.** DDFs reload without a restart (the owner, 2026-11-16: "legacy
  deCONZ supported hot reload of DDFs in order to update/add them without having to
  restart the application, this should be supported too"), as deCONZ v2's
  `DeviceDescriptions` reloads them: `DDF_ReloadWhat`, a debounce of 2 s, the devices
  of a reloaded DDF told to take it again, a DDF handle that knows a stale reload. Not
  built yet. The compiled DDFs share one arena, rewound only as a
  whole, and a device holds pointers into it. How is one DDF replaced while devices
  run on the old one: an arena per DDF from a pool of slots, or the whole set
  compiled into a second arena and swapped, and a device's references as handles
  checked against the DDF's reload count, as deCONZ v2's are?

## 5. Prototype 4

This tree's rules are `docs/internal/coding-rules.md`,
its shape `docs/internal/architecture.md`, its suites `docs/internal/testing.md`,
and what is built `docs/internal/status.md`.

### 5.1 Milestones

Each milestone ends with every suite green, the audits clean, and this section
updated with what it taught.

- **M1 Foundation** (done 2026-11-15): the platform layer (time, console, stop
  signals), the base library (byte primitives, arena), the log, the actor runtime
  on static memory, the timer actor, the supervisor and its lifecycle protocol,
  the harness with unit, integration, fuzz and audit suites, and sanitizer builds.
- **M2 A network on a simulated radio** (done 2026-11-15): phoscon_zbstack pinned
  and unpatched (§1); the network (A4) as a `Zigbee` turned by its caller and an actor
  around it, a supervisor component; its messages and their codec; the sim level,
  where a simulated router joins the coordinator and answers it, on one thread.
- **M3 The store** (done 2026-11-15): SQLite on a static heap behind one seam; the
  store actor, which runs the jobs actors lend it, batched, each in a savepoint, and
  answers after the commit; the network kept in prototype 3's tables, saved by a
  policy that keeps every outgoing counter within the stack's bank, and once more
  before a stop; proven in the sim (a restored coordinator talks to its router at
  once, without a rejoin) and on a copy of the bench's zll.db (p4 reads and restores
  the network p3 left).
- **M4 The model and DDF:** devices and resource items (A2, A3), the DDF loader
  (A7), and the JavaScript survey that decides the interpreter (G12). In steps,
  each ending green:
  1. a simulated device (`docs/internal/testing.md` §2), the bench's LEDVANCE plug from its DDF and the
     descriptors deCONZ v2 kept of it, on the loopback radio first; its frames
     written as bytes from the ZCL tables, not with the model's codec, so a codec bug
     cannot cancel out (done 2026-11-15: in the sim, `sim.devices`, and on air on a
     XIAO ESP32-C6, joined and restored on the bench network);
  2. the model as the network's first client: the device table (IEEE and NWK, node
     and simple descriptors) and the interview, a pure state machine and its actor,
     driven in the sim until it holds the plug's manufacturer and model (done
     2026-11-15: `sim.model`, `integration.core_actor`, and on air, the simulated
     plug interviewed over the bench network; devices are not kept between runs yet,
     and one that never announces while p4 runs is only counted);
  3. CJ vendored and the DDF loader, a pure module over an arena, then the
     match of a device to its DDF and its resource items (in part, 2026-11-15: CJ
     v0.9.2, every DDF's identity read and a device matched by its manufacturer and
     model, on air too; every DDF compiled, with the generic items merged in; the
     matchexpr since 2026-11-23 (step 11), bundles to come, and the resources made from a compiled DDF);
  4. beside them, the JavaScript survey, a document for the owner to decide G12 on
     (done 2026-11-15: `docs/internal/ddf-js-survey.md`; decided there, and the
     interpreter built: Duktape's answers on 176 cases and on every DDF script against 18
     scripted hosts, every DDF's JavaScript compiled).
  5. the host binding (2026-11-16): a matched device's resources and items, its frames
     through each item's `zcl:attr` parse function and script as deCONZ v2's
     `parseZclAttribute` and `DeviceJs` take them, the item set as deCONZ v2's `setValue`
     under Qt; in the sim the plug's On/Off reports reach `state/on`. `xiaomi:special`
     since 2026-11-18, as deCONZ v2's `parseXiaomiSpecial`: a Xiaomi sleeper's hourly
     special report, which comes with its poll. Reads since 2026-11-19, as deCONZ v2's
     device tick polls (`docs/internal/read-parity.md`): `zcl:attr` read functions, so
     a restart's state comes within seconds. The other parse functions, the `zcl:cmd`
     and `tuya` reads, and write are to come.
  6. bindings and reporting (2026-11-16): a device's DDF bindings made, its reports
     read back and configured, in rounds an hour apart, as deCONZ v2's binding sub-state
     machine runs them (`src/device/bind_round.h`), with the removal `binding-parity.md` states; in the sim
     the model binds the plug and configures its six reports, and an hour later finds
     them as it left them.
  7. devices kept between runs (2026-11-16), the first of `binding-parity.md`'s steps: in deCONZ v2's own
     tables of zll.db as its `database.cpp` writes them (`src/model/model_db.h`), read
     before the network comes up, so that a kept device is matched and bound at startup
     as deCONZ v2's are. On air, the bench's real devices got their first rounds from p4,
     and the rows deCONZ v2 wrote came back unchanged.
  8. groups and groupcast bindings (2026-11-16), `binding-parity.md`'s second step: `config/group`
     allocated as deCONZ v2's `DEV_AllocateGroup` does (`src/model/model_group.h`) and kept
     in deCONZ v2's `groups` and `resource_items`; groupcast bindings made to it, and a
     group binding to another group removed. In the sim a RODRET dimmer is bound to its
     group, and a restart finds it as it was. No bench device has a groupcast binding.
  9. deCONZ v2's removal of a binding to a device the network does not know (2026-11-16),
     `binding-parity.md`'s last removal: only while every node is known, the kept devices read whole
     and nothing refused room since. On air no real device held such a binding.
  10. interviewing a device the model first hears from (2026-11-17): added on its first
     frame when the network knows its IEEE address, where deCONZ v2's core adds one from
     routers' neighbour tables (a deviation, `docs/internal/interview-parity.md`), and a
     kept one without names asked, a sleeper once heard (`docs/internal/interview-parity.md`);
     a sleeper's MAC Data Requests seen as awake events since v0.7.0 (Z7), as deCONZ v2's.
  11. the DDF match by matchexpr (2026-11-23), the step the owner asked for ("lets proceed
     with m4"): each DDF's matchexpr evaluated as it is found, against the device's own
     resource, as deCONZ v2's `DeviceDescriptions::get` does (`docs/internal/interview-parity.md`),
     its OTA version and zone type as deCONZ v2's `zcl_values` keep them; in the sim the
     SNZB-03 gets its motion or water leak DDF by its kept zone type.
  12. what a matchexpr reads asked in the interview (2026-11-23, the owner: "yes I'd do
     that during interview, we need to determine the "needs to be read as well" from the
     DDF"): each item of the device's own a candidate DDF's matchexpr names, read after
     Basic by its generic item's read, the zone type; the OTA version from the device's
     Query Next Image Request, answered with no image, and a changed one matching the device
     again; both kept in `dev_resource_items` (the owner: "the dev_resource_items and
     resource_items tables should be used further and are the more modern approach"),
     `zcl_values` the fallback and a copy for deCONZ v2.
  13. items kept between runs (2026-11-23, the owner: "the dev_resource_items and
     resource_items tables should be used further"): each sub-device's items in deCONZ v2's
     `resource_items`, written as its `DB_StoreSubDeviceItem` writes them, read back with
     the device, a restored item heard at its row's time (`docs/internal/db-parity.md`).
  Later in M4: the device's own items parsed from its frames, and its DDF matched again
  when they change; bundles; the other parse functions.
- **M5 The REST API:** the http actor (A6), the deCONZ v2 resources and `/devices`,
  compared against deCONZ v2 on the bench (§1). Its foundation and steps are
  `docs/internal/http-plan.md` (decided 2026-11-18).
- **M6 The bench:** the same on a real RCP. The bench is free since the old
  prototypes' deCONZ was stopped (the owner allowed it, 2026-11-15). Done towards it: the options and their
  defaults (`docs/internal/architecture.md` §7); the store and network 0 run from them; a new network's channel
  chosen by the stack's energy scan; the first run on the bench's RCP
  (2026-11-15), which took over the network p3 left without a re-pairing.
- **M7 The public release:** what parity with deCONZ v2 still lacks, and the release
  itself, `docs/internal/release-plan.md` (2026-11-29).

### 5.2 Lessons from M1

- The actor service is usable on static memory as it is: it allocates its queues
  once and grows its message pool to the peak in flight, then recycles. Its
  limits and what it lacks are in `docs/internal/status.md`, as requests to its maintainer.
- Its request tracking answers any request after 400 ms with a timeout. Anything
  slower (starting a component) is a notification answered by a notification,
  with the deadline on the timer actor.
- A process started in the background by a non-interactive shell inherits SIGINT
  ignored; the stop signal for a service is SIGTERM, and it works.

### 5.3 Lessons from M2

- `Zb_Stack` takes a radio of the caller's own (`Zb_StackConfig.radio`), so the one
  `Zigbee` runs on a stick or on phoscon_zbstack's loopback radio unchanged. A caller's
  radio has no port, so the network needs entropy handed to it, or it fails.
- Splitting the network into a `Zigbee` that its caller turns and an actor around it
  made the simulation deterministic and fast: the coordinator and a real router
  stack on one thread, on the suite's own time.
- Embedding the stack found two traps, both caught before any network code: its
  CMake forced its own sanitizers (fixed upstream, ZB_SANITIZE in 0b3703e), and its
  `log.h` and `Log_*` collided with this tree's (renamed `dc_log`/`DcLog_`; the
  source audit now checks every header and function name against `vendor/`).
- The lifecycle protocol is every component's, so it belongs to the runtime layer,
  not to the supervisor's.
- A request needs exactly one confirm on every path: confirmed, refused by the
  stack, expired, flushed at a stop or a failure, or not decodable. Holding that in
  one table (`zigbee_requests`) made it a fuzz invariant rather than a hope.
- The deCONZ tree's copy of the actor service was an old upstream state plus a local
  fix of prototype 2's, never sent upstream. Vendoring from upstream (v0.11.9 and
  that fix on a branch) brought upstream's rule that every message holds at least
  3 bytes, which five of this tree's messages broke; they now carry a tag, and the
  lifecycle protocol uses it to tell a late answer from the awaited one.

### 5.4 Lessons from M3

- A store that knows no table: each actor's tables are its own code, run as a job
  on the store's thread with a buffer it lends. The store stays small, and the net
  layer keeps everything about a network's rows.
- "Done" means written: the store answers after the commit, and the save policy
  compares with the last state the store confirmed, so a failed write is retried
  rather than forgotten.
- The link-key seed must be drawn by the application and kept with the network: one
  the stack draws is gone at the next run, and with it every Zigbee 3.0 device's
  link key.
- A network kept but unreadable fails the start; forming a new one over it would
  take every device off the network.
- A young link is not a settled one: a router has no outgoing cost toward the
  coordinator until the coordinator's first link status, 15 s after its start. A
  capture before that, restored, leaves the router refusing the coordinator's route
  requests until the next exchange (phoscon_zbstack's reading, R23.1 3.6.3.5.1).
  On a settled link a restored coordinator reaches its routers at once.
- p4 reads the network prototype 3 left on the bench and restores it unchanged; M6
  can take it over without a re-pairing.

### 5.5 Lessons from M6 so far

- A kept network comes up on a stick without the stick forming one: p4 hands the
  stack its saved state and the network is up in 28 ms, on its own channel, with no
  scan. Taking over a network is copying one file, and the file copied is retired
  from that moment: its outgoing counters fall behind what the devices have accepted.
- Before there is a client of the network, the saved incoming frame-counter windows
  are the evidence that devices are heard: phoscon_zbstack moves a window only after
  a frame's MIC checks, so a window that advances is a fresh frame authenticated
  under the kept key.
- The suites do not predict the runtime's memory on a stick: 943 936 bytes against
  539 952. Within the memory configuration (`docs/concepts/memory.md`) that is a sizing input, not a problem.
- A simulated device's descriptors are worth checking octet for octet against the real
  one's: the stack sets only the manufacturer code of the node descriptor, and a
  device that answered UNSUPPORTED_CLUSTER for clusters it advertises would mislead an
  interview. The real values are in deCONZ v2's `device_descriptors` table.
- A simulated device that comes back needs its own saved state as much as the
  coordinator does: the restore moves its counters a bank on, and the coordinator's
  window shows it took them.
- An interview step waits for two things, the request's confirm and the answer, and
  the answer may come first. Holding the step number in the request's tag, in the
  answer's sequence number and in the deadline makes every late event recognisable and
  harmless, which the fuzz target holds for any order.
- A restored device sends no announcement unless it is told to; a model that learns of
  devices from announcements alone sees a restart only when the device announces, as
  many products do after a power cycle.
- A DDF match is more than a manufacturer and a model (the owner, 2026-11-15): a
  matchexpr decides between DDFs that share them, and it reads the device itself
  (`R.endpoints`, `R.hasCluster`, items such as `attr/zonetype` or `attr/otaversion`),
  so the interview must have read what the matchexprs ask before the match can be
  made. Until the interpreter runs them, such DDFs are reported and not chosen.
- deCONZ v2's own order of things can leave a DDF out of reach (2026-11-23): an SNZB-03's
  zone type reaches `zcl_values` only from the parse of a device that has a DDF, and its
  two DDFs ask for a zone type, so a new one gets neither, in deCONZ v2. Reading what a
  matchexpr asks before the match is a deviation, which the owner took the same day:
  what a DDF's matchexpr reads is read as a step of the interview
  (`docs/internal/interview-parity.md`).
- An actor tells its client before its supervisor (2026-11-23). The zigbee actor reported a
  state to the supervisor and only then sent it to its client, so at a stop the
  supervisor could finish, and the process shut the runtime down, before the client was
  sent `STOPPED`: `integration.zigbee_actor` failed five times from 2026-11-17 to 2026-11-23,
  mostly under load, in all three builds. A delay put between the two made it fail every
  time, and once the client is sent the state first it passes with the delay too.
- What deCONZ v2 does is best taken from the engine and the library it runs on, not from a
  reading of them. deCONZ v2's own Duktape, run over every DDF script, found four `padStart`
  and `R.item()` edges p4 had wrong; the bench's Qt contradicted what would have been
  written from memory (0.1 is false as a bool, a half rounds away from zero, 100000 is
  `"1e+05"` as text); and reading the code it runs showed that no generic item's range is
  ever checked (`ddf-fixes.md`).
- A recursion limit is sized from the stack of the thread that runs it, in the
  sanitizer build: the run's 256 levels of expression fitted the core queue's 512 KiB
  without ASan and overflowed with it; the corpus needs 12, and 64 is kept.
- A fuzz target over a path behind gates needs real inputs to damage: random frames
  reached a script 13 times in 20 000, damaged real ones 13 903 times.
- deCONZ v2's "first DDF read wins" depends on the order its directory listing gives;
  p4 reads each directory in byte order, so the first is the same on every system.
- A DDF item is half of itself: deCONZ v2 completes it from the generic item of its name
  (its functions unless static, its refresh interval, access, visibility and default),
  so compiling a DDF needs `generic/items` first. Compiling all of them at the start is
  63 ms and 6.2 MB for deCONZ v2's corpus, which keeps the disk off the model's thread.
  Since 2026-11-30 a DDF is compiled when a device first asks for it (§5.9).
- deCONZ v2 leaves a malformed report out of a binding and keeps the DDF; reading its code
  found that it also leaves out a report whose change is written as a JSON number. p4
  does the same, and such DDFs are listed to be fixed, not worked around.
- An interpreter checked against itself proves nothing: its expected values come from
  deCONZ v2's own Duktape 2.7.0, built outside the tree as a throwaway oracle, so that what
  the survey had to leave open (number to string, completion values, `==`) was settled
  by the engine the DDFs were written against.
- deCONZ v2 reads a script after merging the generic items, relative to the DDF, so a
  generic item's script is named relative to whichever DDF takes it; and `let` works
  only through a textual rewrite. p4 does both as deCONZ v2 does; both are listed to fix.
- deCONZ v2's binding rounds lean on its core's state: the core adds a binding to its
  table on a Bind_rsp, and without that copy the round would bind again forever (the
  mutation that drops it never ends a round). And its busy mark, set on every report
  asked and cleared by any valid read, means a later round reads back only the first
  binding's reports: an hour after the plug was configured, one read in all.
- A pointer in an event into the caller's stack passed every check in the plain build
  and failed only under ASan: what an event names must outlive the call, or travel in
  it by value.
- A fuzz target over a round of many states reaches its end only if it answers what
  each state waits for: 20 000 random inputs never reached an Unbind_req until half the
  events were the awaited answer (246 then).
- deCONZ v2's tolerance of odd answers is in its dispatcher (`de_web_plugin.cpp`), not in
  `device.cpp`: there a Bind_rsp is any ZDP response of the sequence number, and a Read
  Reporting Configuration Response any one of the device's. Read off `device.cpp` alone,
  p4 had matched cluster, endpoint and sequence number. A device answering from another
  endpoint would have stalled every round where deCONZ v2 carried on.
- deCONZ v2 keeps a device's manufacturer and model only as its sub-devices' items: its
  write of device-level items is commented out. A device with no DDF, so no
  sub-device, comes back without them and is interviewed again, in deCONZ v2 and in p4.
- A suite that talks to an actor before the supervisor started it hides what the
  actor needs at its start: the model's actor suite did, until the model loaded kept
  devices at its start. The scripted network is now a component, started after the
  model, as the real one is.
- A log line has 160 characters: a kept device's line lost its DDF's path at the end
  until the sub-device types moved to the resources line. A long line is cut, not
  wrapped.
- A group has two spellings in deCONZ v2's file: `groups.gid` in hex (`0x4E20`), and
  `config/group` in decimal (`20000`, `Group::id()`), compared as text. A group row
  needs a name, or deCONZ v2's load skips it.
- A test of a restart that allocates nothing proves little when a fresh allocation
  would land on the same id: the kept id has to be one a fresh allocation would not
  choose.
- "Known to the network" is wider than the model's table: the bench's zll.db names two
  nodes in `net_child` and `net_keypair` that no `devices` row does (the Z3 run's
  sleepy child, and an old link-key holder). Without them in, the removal of bindings
  to unknown devices would have removed bindings to both.
- A test that removes a fact has to remove every other way the fact comes back: a
  router that "left" in the sim was still known through the address the stack learnt
  when it joined, so the test of the leave proved nothing until the device was one
  only the kept file named.
- A DDF's parameters are not all read: deCONZ v2's `xiaomi:special` checks neither `mf`
  (75 of its 161 items name one) nor `at` (its walk takes the frame's first special
  attribute, so three items naming 0xff07 read 0xff01's tags), and its endpoint is any
  where `zcl:attr`'s is the sub-device's. Only its code says so: the DDFs read as if
  each were checked.

### 5.6 Lessons from the text refactor (2026-11-16)

- A rewrite of a codec held against the old one, both linked into a throwaway driver
  over millions of random inputs, finds what the suites do not: it was the same for
  ZDP, but for ZCL it showed a cap the old code got wrong, and for config/group that
  its cut of each entry to 15 octets had hidden that the list's 64 could overflow.
- deCONZ v2's reading of text is only learnt by measuring it. Its UTF-8 walk takes
  `C5 44` as valid, Qt's `fromUtf8` makes a U+FFFD of a lead alone (not of a maximal
  subpart), and the DDFs carry the result (IKEA's `WS\ufffdclear`). A throwaway oracle
  running deCONZ v2's code on Qt gave `test/fixtures/zcl`, 442 cases.
- deCONZ v2 trims a device's manufacturer and model (`Item.val = Attr.val`, then
  `setValue`); p4 read them past the item and kept a padding space, which would have
  matched no DDF.
- A counted field declared `char[]` compiles where a C string is due and is read from
  its length octet: the sim did so. Declared `uint8_t[]`, the compiler refuses it.
- An atom table without a freeze needs its rule where text enters: only kept text is
  added, a name from outside is looked up. Otherwise a script or a request could fill
  the table, which never shrinks.

### 5.7 Lessons from the web app (2026-11-18)

- Every queue takes its whole ring from the runtime's memory at the start. The io
  thread's queue made five, 1 MiB of rings in an arena of 1 MiB, and the coordinator did
  not start on the bench, while every suite passed: none starts the network and the
  web app together. `main.c` now checks at build time that the rings and the message
  pool fit (`RT_MEMORY_BYTES`, 2 MiB).
- `git archive` gives a vendored tree its commit's time, older than the objects built
  before: Ninja kept objects made with phoscon_zbstack v0.7.0's headers, and a larger
  `Zb_Stack` overflowed p4's static network. A re-pin touches the files it changes
  (`vendor/MANIFEST`).
- A fuzz target's replay of random octets almost never forms a whole HTTP head: half
  its inputs are made of real pieces, and counting the outcomes showed 0.7 %, then 6 %
  whole, once the made heads carried Host and left damage to a bit of the input.

### 5.8 Lessons from the REST resources (2026-11-27)

- A suite that fails now and then on a loaded machine is told its counts when it fails,
  before its check is loosened: `integration.http_actor`'s burst failed three times under
  two loosened checks, and its counts on the fourth (one text passed, twenty replaced)
  showed the check was wrong, not the actor. The whole burst came in one read, so its
  first text was replaced as well.
- A suite's frames are made as the stack makes them. `unit.group` gave its answers in NWK
  address mode while the stack gives an indication its IEEE address beside the network
  address; the group behaviour took none of a bulb's answers on the bench, and zcl_server
  answered each with a Default Response. The APS events of the web app's stream showed it:
  a request, its answer, and a request back at the answer's time.

### 5.9 Lessons from compiling a DDF when a device asks (2026-11-30)

- Which generic items a DDF copies depended on when it was compiled. Compiled at the
  start, deCONZ v2's DDFs took only the items loaded before them; compiled on demand they
  take all, as deCONZ v2's merge after both directories gives them. `sim.model` showed it:
  the plug's `attr/swversion` gained its generic parse, and each version answered now
  runs a script in each of its three sub-devices.
- A static the memory map does not name is counted as "everything else" and makes the
  figure stale; `all.py --check` belongs in every commit's checks, not the milestone's.
- In a non-interactive shell a background job ignores SIGINT: a test run of the program
  is stopped with TERM.

### 5.10 Lessons from a database held open (2026-12-02)

- While DB Browser for SQLite held the bench's zll.db open, every save of network 0 failed
  for some 43 minutes, the last one at the stop too, and the run went on sending. Started
  again, p4 took the outgoing NWK frame counter last written and moved it on by the stack's
  bank of 256 alone, some thousands below the last frame sent: the devices dropped its
  frames as replays while it heard theirs, three in ten sends failed, reads went
  unanswered, until the counter passed the old mark by itself some 15 minutes on.
- Prototype 3's lesson (A5) held only while the store could write: nothing kept the counter
  within what was written. The owner, 2026-12-02: "yes we can move main, and then fix the
  counter in p4 as you recommended": while a save of the network fails, p4 holds its
  secured sends where the counter would pass what was written plus the bank, and says so.
- A program holding zll.db at the start still fails the network's start, as the store's
  read of it cannot commit. The owner, 2026-12-02: "refuse to start is ok for now".
- The hold covers p4's own requests, not the stack's own frames (link status, acknowledgements,
  relays), which in that outage would still have run some hundreds past the 64 left. Asked
  whether the stack's help (Z10) would have solved the case, the owner: "yes I'd prefer to not
  touch zbstack for this, so if we can improve in p4 that's good. of course we should aim for a
  practical limit we have a rough boundary from the case which happened 65K seems too much for
  me". So p4 moves the kept network key's counter on by a jump of its own before the stack's
  bank at every start, sized from the case: some 2800 frames were sent in its 43 minutes, about
  65 a minute; a jump of 8192 covers two hours at that rate, three times the case, and spends
  8192 of the counter's 2^32 a start.
- A jump by the time since the last save was weighed: a Pi without a clock of its own
  starts after a power cut at a wrong time, the time stopped counts as time sending, and a
  bound is needed anyway. A file of p4's own beside zll.db holding the counter, the larger of
  both taken at a start, would cover a lock on zll.db exactly; left for later. The owner,
  2026-12-02: "ok lets go with your recommendation", the fixed jump.
- With the jump the hold of p4's own requests was asked to move to what a restart comes back
  to. The owner: "ok do it, note I'm roughly understand the issue, but am not sure if this all
  brings more complexity to a simple problem. since we run the zbstack we are already in full
  control so actually there isn't much unknown for where the counters stand, in a clean
  restart there should be no problem". Offered instead to keep the jump, a failing save told
  once and its end, and one ERROR when the counter passes what a restart comes back to, and to
  take the hold and all it asks of the senders out, the owner: "yes".

### 5.11 Lessons from vgor's picture (2026-12-03)

- The browser's renderer was the oracle, so its poses and Chrome's pictures were kept before
  the Node renderer went: the C port was held to 50 poses and 50 pictures from its first
  build, and the browser's own suite reads the same poses, so neither side drifts alone.
- A picture is compared by a tolerance, not by its octets: two rasterisers anti-alias apart
  and macOS draws its glyphs heavier. The font is the one thing to match exactly: the
  pictures were made in Inter, so a label's width and wrapping are the browser's to the unit.
- Every loop a file drives needs a bound of its own, named, said when reached, and taken
  before the arena: review found a dashed hairline under a large scale, files placed whole in
  each other and a long label each walking for hours, none of them stopped by memory, as
  each step took none. Running out of memory is a status everywhere, never a short picture
  called done; a suite that paints at every arena size finds the place that forgets it.
