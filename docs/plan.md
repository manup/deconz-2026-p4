# deCONZ next: goals and building plan

2026-11-15. A living document: it starts with the goals and grows into the
building plan, so that each prototype is built better than the last, until one
becomes the actual application. This copy, in prototype 4's tree, is the one
maintained; the first draft was `deconz/tmp/deconz_next.md`.

## 0. Why

Prototypes 1–3 (their plans are `deconz/tmp/zbstack.md`, `zbstack_02.md` …
`zbstack_07.md`, untracked in the deCONZ tree) run legacy deCONZ on Phoscon RCP firmware and the host-side stack `phoscon_zbstack`.
Their purpose is to gather experience. The goal they move towards is a cleaner
deCONZ, written new, that keeps what users and integrations depend on and
drops what holds the legacy code back.

Prototype 4 is the first of these: a completely new project from scratch in
`~/src/deconz-2026-p4` (deCONZ prototype 4, 2026). More prototypes will follow.

Anything below about the legacy code that hasn't been checked against the code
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
- **G4 REST API and WebSocket 100 % compatible with legacy deCONZ.** Same
  resources, attributes, value ranges, error codes and event shapes, so existing
  apps (Phoscon App, Home Assistant, ioBroker, …) work unchanged. There are two
  API surfaces (D6):
  - the **legacy resources** (`/lights`, `/sensors`, `/groups`, …), kept
    compatible;
  - the **general `/devices` path**, which will be extended in future (commands,
    better abstraction, robustness).
- **G5 Full DDF support.** Existing DDF files and bundles load and behave as in
  legacy deCONZ, including the DDF JavaScript expressions (G12). Device-specific
  behaviour lives in DDF/JS, not in code (D6).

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

### Code

- **G8 C99.** Plain C99 throughout, like `net_core` in prototype 3.
- **G9 Full platform abstraction.** One narrow layer for everything the OS
  provides: serial ports, sockets, files, time, timers, threads, entropy,
  and process lifecycle. Nothing above it calls the OS or libc directly.
- **G10 Own base libraries.** Internally the code uses only its own functions and
  the owner's `U_*` libraries (strings, streams, threads, …; D15). External
  libraries are reached only through an abstraction, which keeps them replaceable.
- **G11 Static memory.** No general-purpose heap in steady state. Memory is
  sized up front: static tables, memory arenas and bump allocators with clear
  lifetimes (per request, per event, per DDF load, …). Limits are explicit and
  visible, and running out is a handled, logged condition, not a crash.
- **G12 TLS and JavaScript behind interfaces.**
  - **TLS:** the SSL backend is abstracted as in legacy deCONZ, so it can be
    switched. OpenSSL is the default.
  - **JavaScript for DDF:** instead of an external JS engine as in legacy deCONZ,
    consider our own minimal interpreter, which only needs to cover what DDF
    scripts use (D5). It would fit G10 and G11 (no hidden heap).
- **G13 A high-quality test harness.** Maintained throughout the project, and
  kept structured instead of growing into a pile of random tests. Each test has
  a reason to exist and a place in the structure (unit tests of state machines
  and libraries, simulated network and devices, REST/WebSocket compatibility
  against legacy deCONZ, DDF behaviour, hardware-in-the-loop on the bench).
- **G14 Very clean architecture.** Small components with one job each, clear
  ownership of data, defined interfaces between them and dependencies in one
  direction only. A newcomer can find where something happens.

## 2. Decisions

The owner's answers (2026-11-15) to the first open questions. D*n* answers Q*n*.

- **D1 Zigbee stack: `phoscon_zbstack`.** It has similar goals and style, and its
  development is in our hands. It is a separate, general project, not coupled to
  deCONZ: deCONZ uses its interfaces and doesn't reach into it, and what deCONZ
  needs from it is asked of the stack project, not patched locally. It aligns with the
  Zigbee specification, not with deCONZ (the owner, 2026-11-15): a need is put to it as
  what the specification asks of a stack, with the clause, never as a deCONZ need.
- **D2 Platforms:** Linux, macOS and Windows first tier; BSDs and others easy to
  port (G3).
- **D3 Persistence: zll.db is kept.** It has the more modern tables, such as
  `devices` and the resource items, but also historical cruft. Existing
  installations keep their database.
- **D4 Concurrency: actor model and `U_thread`, for now.** As in prototype 3's
  `net_core`. Threads let slow work run without blocking the others, for example
  writing the database. The architecture of actors, their messages and who owns
  which data is a central part of this plan.
- **D5 JavaScript subset: to be found out.** DDFs generally use only rather
  simple JS. A survey of the DDF bundle decides what an interpreter must cover.
- **D6 Compatibility: measured by tests**, and by comparing against a live
  network and legacy deCONZ side by side. Two things make it more than a copy:
  - the legacy REST API (`/lights`, `/sensors`, …) and the general `/devices`
    path, which will be extended in future (G4);
  - legacy deCONZ has many device-specific quirks in its C++ code. The new code
    handles all of them via DDF/JS, so we must find out what DDF needs to be
    extended with (G5).
- **D7 Firmware: Phoscon RCP only.** No legacy deCONZ firmware protocol.
- **D8 A completely new project from scratch:** `~/src/deconz-2026-p4`. The
  legacy code is not rewritten piece by piece. More prototypes will follow, each
  built on what this document has learned by then.

Second round (2026-11-15), D*n* answers Q*n*:

- **D9 zll.db: the modern part is what the `devices` / resource items code uses.**
  The boundary between new and old tables is blurry. Everything in legacy deCONZ
  that works with the `devices` and resource items tables counts as the more
  modern approach and is the reference. That code sometimes also collects
  information from the legacy tables, and those reads are part of the reference too.
- **D10 Legacy quirks: later.** First come the many devices that already work
  fully via DDF; they must be supported before anything else. The C++ quirks are
  spread all over the legacy code and are investigated later. They can usually be
  found by their heavy use of modelid and manufacturer code checks.
- **D11 DDF JS: to be surveyed.** All DDFs are in the legacy tree under
  `src/plugins/de_web/devices/` (761 `.json` and 53 `.js` files on 2026-11-15).
- **D12 `/devices` extension: later.**
- **D13 Compatibility setups.** Bench setups are built with a live network and
  legacy deCONZ. To start, the bench network of prototypes 1–3 is used.
- **D14 Actor layout:** recommendations in §3, for the owner to decide. Prototype 4
  builds on them as the working assumption (§5); that does not decide Q14.

Third round (2026-11-15), the owner's notes while prototype 4 started:

- **D15 The U_ libraries are the owner's, general and not coupled to deCONZ.** The
  tree vendors them unmodified; what it needs beyond them is added as D18 says
  (`docs/status.md` §3 lists what is still open). The tree's own modules take prefixes of
  their own (`docs/internals/coding-rules.md` §2).
- **D16 Clean, rather boring code**, with phoscon_zbstack's style as the model; no
  overuse of the conditional operator (the tree uses none, and the source audit
  checks it).
- **D17 libFuzzer is part of the test harness**, for robustness
  (`docs/internals/testing.md` §4).
- **D18 Extending a U_ library** (2026-11-15): first in an `_ex` module of this
  tree's own, which includes the upstream header and adds to it, as deCONZ's
  `u_sstream_ex` does; only what that cannot do goes to a feature branch of the
  library, the last resort. The old prototypes' deCONZ may be stopped (it was).
- **D19 JSON: the CJ library** (2026-11-15), `git.sr.ht/~cryo/cj`, maintained by
  the owner like the u_* libraries, so D15 and D18 apply to it. It is vendored when
  the first JSON is parsed (DDF files, REST bodies; M4, M5). Legacy deCONZ already
  carries a copy in `src/plugins/de_web/cj/`. Vendored 2026-11-15 from upstream v0.9.2
  (4cc1d88), cloned to `~/src/cj`: legacy's `cj.h` is the same, its `cj.c` an older one.
- **D20 Review of the approach** (2026-11-15), the owner on the weak spots found:
  - the supervisor gets restart policies per component, Erlang-like, before the
    components multiply (kept in mind, not built yet);
  - one address space without isolation between actors is fine for this use;
  - the hand-written message codecs are to become more manageable, still testable
    and on the same foundation, before the model's and the REST API's messages;
  - the actor service is improved on a feature branch of a local clone
    (`~/src/actor_model`, `git.sr.ht/~cryo/actor_model`), for general use, so that
    it can go upstream.
- **D22 Defaults and the channel** (2026-11-15): without options `deconz` runs on
  reasonable defaults (legacy deCONZ's data directory, the first ConBee found, by
  its serial number as phoscon_zbstack's locator names it). A new network's channel
  is chosen by an energy-detection scan among the primary channels 11, 15, 20 and
  25, which Phoscon RCP measures; the scan is the stack's (asked of the zbstack
  session), the choice deCONZ's. Legacy deCONZ's command-line form (`--name=value`)
  and its options are kept, those not used yet accepted.
- **D21 SQLite 3.54.1** (2026-11-15), the release current then, not legacy deCONZ's
  3.42.0: the file format is the same, and the releases between carry security
  fixes. It is fetched from sqlite.org and checked against the published hash.
- **D23 Memory budget** (2026-11-15): the complete application may take 32 MiB, even
  64 MiB, at least. The runtime's 1 MiB arena, at 90 % on the bench's stick, is not
  to be tuned or chased yet; it is sized again as the model and the REST API arrive.
- **D24 Simulated devices** (2026-11-15): real devices are imitated by small, throwaway
  applications on phoscon_zbstack, end devices or routers built from a device's DDF and
  later from sniffer logs too. They run on ConBee sticks or XIAO boards over USB and
  send real Zigbee traffic, so that test cases are made against devices that behave
  like real ones; any of the bench's hardware may carry them. (Working assumption, not the owner's: the same application also runs
  on the sim's loopback radio, so a suite has the device without hardware.)
- **D25 Joining opened from the command line** (2026-11-15, the owner: "feel free to do
  anything needed to proceed"): `--permit-join=<seconds>` opens joining for that long
  once the network is up, 0 to 254, closed by default, so a simulated device can join
  before the REST API exists. It adds to legacy deCONZ's options (D22), which open
  joining only through the API.
- **D27 What phoscon_zbstack is asked to add** (2026-11-15, the owner on Z3 and Z4):
  - sleepy end devices are to be supported, so they can be tested; planned first, with
    an estimate of the code it takes, and decided on that plan before any is written
    (planned 2026-11-15 in phoscon_zbstack's `tmp/2026-11-15-sleepy-end-device-plan.md`;
    the owner's go, on that plan as it stands, 2026-11-16);
  - a joining device's own Request-Key and Verify-Key, the trust-centre link key update
    of Zigbee 3.0, must be supported; devices that never make it, older ones, keep
    working as they do;
  - a parent's application told when a child polls it with a MAC Data Request, as
    legacy's `handleMacDataRequest` takes a sleeper's awake (Z7; the owner, 2026-11-17:
    "Sleeper polls are also a nice addition").
- **D28 Unbinding stays in the binding rounds** (2026-11-16, the owner: "unbind has a
  reason to be there, if a ddf is updated and changes bindings"; confirmed the same
  day: "the DDF is the ground truth of what should be configured"). A round ends by
  removing a device's binding to the coordinator that no binding of its DDF names by
  cluster, source and destination endpoint, as one an updated DDF dropped or moved;
  only from a table read whole in that round, at most 16 between two rounds done. A
  binding to another device or a group is not the DDF's to judge: one a user made,
  a switch bound to a light, is kept. Legacy keeps such a
  binding: it removes only a group binding to another group, and a binding to a
  device its core does not know. Those two wait: the first until p4 allocates groups,
  the second until devices are kept between runs, or p4 would unbind devices it has
  not heard from yet.
- **D29 Bindings at least as robust as legacy's** (2026-11-16, the owner: "for the
  bind/unbind machinery it should work at least as good as the legacy device.cpp
  since it was very robust"). Every outcome legacy's binding sub-state machine
  handles, p4 handles at least as well, each held by a test; where p4 does otherwise
  it is a recorded deviation that is no weaker (`docs/internals/binding-parity.md`).
  Answers are matched no stricter than legacy matches them, except a Read Reporting
  Configuration Response, which must be of the binding's cluster. Legacy's removals and groupcast bindings come in the order
  that keeps them safe: devices kept between runs, then groups allocated and kept,
  then groupcast bindings and the two removals. Met for the binding rounds on
  2026-11-16 (M4 steps 7 to 9), but for two rows of the table: a group's device
  membership and name, which wait for the REST API's ids (M5), and `config/group` taken
  from heard groupcasts, which comes with button events.
- **D30 Text: atoms, counted fields, shared primitives** (2026-11-16, the owner: "why
  not use atom Ids for them? at least for any text that doesn't change at all, for
  dynamic text fields we could use the char array, zero terminated with leb128 length
  at the beginning"). Text that never changes once made, a DDF's names and values, a
  device's manufacturer name, model and uniqueids, is an atom id, as legacy deCONZ's
  atom table keeps it (`atom_table.c`); text that changes, a group's name, an item's
  value, a path, is a `char` array holding a LEB128 length, the text and a
  terminator, written only through its module, refused rather than cut when too
  long. Text is built and parsed with `U_SStream`, frames with `U_BStream`; what
  they lack is added in `_ex` modules (D18). The byte, digit and number primitives
  exist once; the functions that answer as Qt or Duktape does stay, thin, over them.
  Text is UTF-8 (the owner, the same day: "all text is 99.9% utf8 encoded", one IKEA
  device sending its modelid in Latin-1). A ZCL character string becomes text in one
  place, as legacy's `ZclAttribute::readFromStream` makes it (`zcl.cpp`): trailing
  NULs dropped; UTF-8 kept; else, when every octet is a printable Latin-1 one, turned
  into UTF-8, a no-break space made a space and a soft hyphen a minus; else kept as
  octets. The additions to u_sstream take the names legacy's own `u_sstream_ex.h`
  gives them (`U_sstream_put_mac_address`, `U_sstream_get_hex_byte`). Met on 2026-11-16
  (coding rules §8, lessons §5.6): frames on U_BStream, text on U_SStream and its
  additions, one set of primitives, device names, DDF pairs, item names, datatypes and
  sub-device types atoms, changing text in DcText fields; the audit fails on a walk to
  a terminator. Confirmed by the owner on 2026-11-17 ("that's ok let's go with this
  for now"): setup paths stay `char` arrays written by `Pl_PathJoin` only; a group's
  uniqueid is a DcText field, as it is rewritten; DDF static string values, `numtostr`
  texts and the index's constants stay in the arena and the pool; the names the model
  looks up are ids it adds at its init, not compile-time constants; a kept device's
  names are DcText in the store's job, atoms in the model.
- **D31 The atom table is the process's, and never frozen** (2026-11-16, the owner:
  "the atom table is a general thing not just for DDFs I wouldn't freeze it"). Any
  module may add an atom at any time, from any thread; an atom is never removed, so
  an id stays valid for the run; the table is static, refuses when full and counts
  it.
- **D32 DDFs reload without a restart** (2026-11-16, the owner: "legacy deCONZ
  supported hot reload of DDFs in order to update/add them without having to restart
  the application, this should be supported too"). As legacy's
  `DeviceDescriptions` reloads them (`DDF_ReloadWhat`, a debounce of 2 s, the
  devices of a reloaded DDF told to take it again, a DDF handle that knows a stale
  reload). Not built yet; the DDF arena and the devices' references into it are
  designed for it (§4 Q17).
- **D33 The RCP, not a stick** (2026-11-16, the owner: "we should also rename stick
  to rcp to be more true and consistent"), as phoscon_zbstack named it in D-302: the
  radio co-processor is the RCP in every name (`net_rcp.c`, `NetRcp`,
  `Net_WaitsOnRcp`, the log and `--help`), a RaspBee being no stick. "Stick" stays
  where a sentence means the USB device itself, and older entries keep the names of
  their time.
- **D34 phoscon_zbstack from its public repository** (2026-11-17, the owner: "we'll
  use the public version from now on but can also have the private clone … as remote
  if needed (for changes which aren't public yet)"): the stack is pinned from
  https://github.com/dresden-elektronik/phoscon-zbstack by tag and commit, v0.5.0
  (`dfd7846`) first, v0.6.0 (`ce7948c`) since 2026-11-17, v0.7.0 (`f3cc472`) the same day. Its history starts anew there, so older entries' commit ids name
  the private branch of their time. A change not public yet may come from the owner's
  clone, `~/src/phoscon-zbstack-public`, until the public repository has it.
- **D35 Sockets and TLS: our own platform layer, legacy's N_* the inspiration**
  (2026-11-17, the owner: "We wont use deconz-lib directly N_* is just a inspiration
  for our own platform abstraction"). TCP is `src/platform/pl_net.h`: non-blocking
  sockets, numeric IPv4 and IPv6 addresses, one poll over many sockets with a timeout,
  for the http actor's io thread (A6), which cannot wait on its queue (R1). Kept from
  legacy's `n_tcp`, `n_ssl` and `n_ssl_openssl` (deconz-lib 46b6999): the TLS
  backend behind an interface (G12), its state over memory buffers and apart from the
  socket. Not kept: blocking reads, writes and accepts, a zero-timeout `select` per
  socket, fd 0 as "none", a bind that ignores its address, and a client that checks
  no server certificate. Legacy ignores SIGPIPE for the whole process (`main.cpp`);
  p4 asks each socket not to raise it, leaving the process's signals as they are.
- **D36 TLS: OpenSSL 4 or 3 loaded at run time, its heap a stated deviation** (2026-11-17,
  the owner's choices of three; OpenSSL 4 the same day: "OpenSsl 4 support yes"):
  OpenSSL is opened at run time by its versioned name, as legacy opens it, with the few
  types and constants p4 uses declared by p4, so a build needs no OpenSSL and a system
  without one runs HTTP without HTTPS, logged. OpenSSL 4 (`libssl.4`) or 3 (`libssl.3`),
  of two in one place the newer; 1.1.1 is out of support since 2023, and a system on it
  runs without HTTPS. Only functions and constants both majors have are used, and the
  suites run on each the machine has. OpenSSL 4 matches a host name against a
  certificate's subjectAltName alone, no longer its CN, so the self-signed certificate
  carries its name as both (legacy's has the CN only; browsers have ignored the CN for
  years). OpenSSL's own heap is allowed as a deviation of G11, bounded by a fixed number
  of TLS connections, its failures counted. The TLS state lives in memory buffers apart
  from the socket (D35), so a suite runs a server and a client back to back without
  one.
- **D26 The DDF interpreter: a minimal one of our own** (2026-11-15), covering what the
  DDFs use (`docs/internals/ddf-js-survey.md`): ES5 statements and operators without
  functions, about 30 built-ins and the host objects. The quirks some DDFs depend on
  are reproduced and listed briefly in `docs/internals/ddf-fixes.md`, so those DDFs
  can be corrected later; correcting them is not the prototypes' work.

The owner's answers (2026-11-18) to the questions of the REST API's plan,
`docs/internals/http-plan.md` §8 (Q18 to Q23):

- **D37 The REST API's shape, as the plan proposes** (Q18, the owner: "as you suggest,
  I like the plan so far"): an http actor on an io thread doing TCP, TLS, HTTP/1.1 and
  WebSocket in one pipeline, TLS ended there and not relayed; a rest actor on the core
  queue beside the model, which reads the model's tables by function call; a request a
  notification with the http actor's deadline, not an AM request (R5); answers in body
  slots lent by the http actor (4096-octet messages); JSON written in legacy's key
  order. That answers Q16 (no snapshot unless measured) and Q14 for the io thread (A6).
- **D38 Local is decided on the request's public view** (Q19, the owner: "as you
  recommend, we can change later if it is a problem"): forwarding headers are read
  only from named trusted proxies, none by default; a request is local only when its
  client, through them, is the loopback, so an HTTPS client and a same-host proxy's
  client are no longer local as legacy takes them (http-plan §4).
- **D39 IPv4 and IPv6** (Q20, the owner: "both ipv4 and ipv6"): the listeners take
  both families by default, where legacy's `0.0.0.0` takes IPv4 alone.
- **D40 nginx on the bench** (Q21, the owner: "nginx is fine"): installed with Homebrew
  when the bench step or its fixtures need it, the request heads it sends captured as
  fixtures.
- **D41 The backup behind authorisation** (Q22, the owner: "behind auth is better"):
  legacy's `…deCONZ.tar.gz` is served to anyone; p4 serves it only to an authorised
  request.
- **D42 No web app in p4** (Q23, the owner: "ignore web ap for now, we'll make a new one
  on our own later on"): Phoscon's files are not served; a new app is made later, so
  static files and the session hash are not M5's.

## 3. Recommendations: actor layout

Not decided yet (D14). Based on prototype 3, where `net_core` already runs as
actors on the actor model library (deCONZ's `src/3rdparty/actor_model`, on
u_threads and u_library), and on the rules there (`zbstack_07.md` §2).

```
  thread main                         thread net/<n>, one per network
   model actor                         net actor
    devices, resource items,            phoscon_zbstack, RCP serial link,
    groups, scenes, rules, schedules,   APS queue and flow control,
    device state machines, DDF JS       parameters, network state
        ▲   │                               ▲   │
        │   └──── actor messages only ──────┘   │
        │                                       ▼
  thread io                           thread store
   http actor: HTTP, WebSocket, TLS    store actor: the only zll.db connection
   discovery actor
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
- **A4 One net actor per network**, as `net_core` in prototype 3. It owns the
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
  `NET_APS_CAPACITY` in prototype 3. Large payloads (a compiled DDF, OTA image
  blocks) are handed over by arena ownership, not copied. (Prototype 4 uses the
  actor service's encoded messages, up to 4096 bytes, rather than C structs:
  `docs/internals/architecture.md` §2.)
- **A9 Each actor has a lifecycle state machine** (starting, running, stopping)
  under one startup order: store loads, model, ddf, net, http. Shutdown runs in
  reverse, with the store flushing last.
- **A10 Timeouts are messages.** Timers (`U_timer`, its actor in deconz-lib)
  deliver timeouts to state machines as events, so no state machine polls a
  clock (G7).
- **A11 The actor boundaries are the test seams (G13).**
  - Each actor runs alone, driven by scripted messages.
  - A simulated net actor, with the same messages and simulated devices, drives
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
  snapshot for GET requests (A6)? Answered by D37: the rest actor beside the model,
  no snapshot unless a measurement asks for one.
- **Q17 DDF reload (D32).** The compiled DDFs share one arena, rewound only as a
  whole, and a device holds pointers into it. How is one DDF replaced while devices
  run on the old one: an arena per DDF from a pool of slots, or the whole set
  compiled into a second arena and swapped, and a device's references as handles
  checked against the DDF's reload count, as legacy's are?

## 5. Prototype 4

The tree is `~/src/deconz-2026-p4`. Its rules are `docs/internals/coding-rules.md`,
its shape `docs/internals/architecture.md`, its suites `docs/internals/testing.md`,
and what is built `docs/status.md`.

### 5.1 Milestones

Each milestone ends with every suite green, the audits clean, and this section
updated with what it taught.

- **M1 Foundation** (done 2026-11-15): the platform layer (time, console, stop
  signals), the base library (byte primitives, arena), the log, the actor runtime
  on static memory, the timer actor, the supervisor and its lifecycle protocol,
  the harness with unit, integration, fuzz and audit suites, and sanitizer builds.
- **M2 A network on a simulated radio** (done 2026-11-15): phoscon_zbstack pinned
  and unpatched (D1); the network (A4) as a `Net` turned by its caller and an actor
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
  (A7), and the JavaScript survey of D11 that decides the interpreter (G12). In steps,
  each ending green:
  1. a simulated device of D24, the bench's LEDVANCE plug from its DDF and the
     descriptors legacy deCONZ kept of it, on the loopback radio first; its frames
     written as bytes from the ZCL tables, not with the model's codec, so a codec bug
     cannot cancel out (done 2026-11-15: in the sim, `sim.devices`, and on air on a
     XIAO ESP32-C6, joined and restored on the bench network);
  2. the model as the network's first client: the device table (IEEE and NWK, node
     and simple descriptors) and the interview, a pure state machine and its actor,
     driven in the sim until it holds the plug's manufacturer and model (done
     2026-11-15: `sim.model`, `integration.model_actor`, and on air, the simulated
     plug interviewed over the bench network; devices are not kept between runs yet,
     and one that never announces while p4 runs is only counted);
  3. CJ vendored (D19) and the DDF loader, a pure module over an arena, then the
     match of a device to its DDF and its resource items (in part, 2026-11-15: CJ
     v0.9.2, every DDF's identity read and a device matched by its manufacturer and
     model, on air too; every DDF compiled, with the generic items merged in; the
     matchexpr and bundles to come, and the resources made from a compiled DDF);
  4. beside them, the JavaScript survey, a document for the owner to decide G12 on
     (done 2026-11-15: `docs/internals/ddf-js-survey.md`; decided as D26, and the
     interpreter built: Duktape's answers on 176 cases and on every DDF script against 18
     scripted hosts, every DDF's JavaScript compiled).
  5. the host binding (2026-11-16): a matched device's resources and items, its frames
     through each item's `zcl:attr` parse function and script as legacy's
     `parseZclAttribute` and `DeviceJs` take them, the item set as legacy's `setValue`
     under Qt; in the sim the plug's On/Off reports reach `state/on`. `xiaomi:special`
     since 2026-11-18, as legacy's `parseXiaomiSpecial`: a Xiaomi sleeper's hourly
     special report, which comes with its poll. The other parse functions, read and
     write are to come.
  6. bindings and reporting (2026-11-16): a device's DDF bindings made, its reports
     read back and configured, in rounds an hour apart, as legacy's binding sub-state
     machine runs them (`src/model/model_bind.h`), with the removal of D28; in the sim
     the model binds the plug and configures its six reports, and an hour later finds
     them as it left them.
  7. devices kept between runs (2026-11-16), the first of D29's steps: in legacy's own
     tables of zll.db as its `database.cpp` writes them (`src/model/model_keep.h`), read
     before the network comes up, so that a kept device is matched and bound at startup
     as legacy's are. On air, the bench's real devices got their first rounds from p4,
     and the rows legacy wrote came back unchanged.
  8. groups and groupcast bindings (2026-11-16), D29's second step: `config/group`
     allocated as legacy's `DEV_AllocateGroup` does (`src/model/model_group.h`) and kept
     in legacy's `groups` and `resource_items`; groupcast bindings made to it, and a
     group binding to another group removed. In the sim a RODRET dimmer is bound to its
     group, and a restart finds it as it was. No bench device has a groupcast binding.
  9. legacy's removal of a binding to a device the network does not know (2026-11-16),
     D29's last removal: only while every node is known, the kept devices read whole
     and nothing refused room since. On air no real device held such a binding.
  10. interviewing a device the model first hears from (2026-11-17): added on its first
     frame when the network knows its IEEE address, where legacy's core adds one from
     routers' neighbour tables (a deviation, `docs/internals/interview-parity.md`), and a
     kept one without names asked, a sleeper once heard (`docs/internals/interview-parity.md`);
     a sleeper's MAC Data Requests seen as awake events since v0.7.0 (Z7), as legacy's.
  Later in M4: the DDF match beyond the manufacturer and model: DDFs have finer
  ways to tell devices apart.
- **M5 The REST API:** the http actor (A6), the legacy resources and `/devices`,
  compared against legacy deCONZ on the bench (D13). Its foundation and steps are
  `docs/internals/http-plan.md` (D37 to D42, 2026-11-18).
- **M6 The bench:** the same on a real RCP. The bench is free since the old
  prototypes' deCONZ was stopped (D18). Done towards it: the options and their
  defaults (D22); the store and network 0 run from them; a new network's channel
  chosen by the stack's energy scan; the first run on the bench's RCP
  (2026-11-15), which took over the network p3 left without a re-pairing.

### 5.2 Lessons from M1

- The actor service is usable on static memory as it is: it allocates its queues
  once and grows its message pool to the peak in flight, then recycles. Its
  limits and what it lacks are in `docs/status.md`, as requests to its maintainer.
- Its request tracking answers any request after 400 ms with a timeout. Anything
  slower (starting a component) is a notification answered by a notification,
  with the deadline on the timer actor.
- A process started in the background by a non-interactive shell inherits SIGINT
  ignored; the stop signal for a service is SIGTERM, and it works.

### 5.3 Lessons from M2

- `Zb_Stack` takes a radio of the caller's own (`Zb_StackConfig.radio`), so the one
  `Net` runs on a stick or on phoscon_zbstack's loopback radio unchanged. A caller's
  radio has no port, so the network needs entropy handed to it, or it fails.
- Splitting the network into a `Net` that its caller turns and an actor around it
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
  one table (`net_flow`) made it a fuzz invariant rather than a hope.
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
  requests until the next exchange (the zbstack session's reading, R23.1 3.6.3.5.1).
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
  539 952. Within the budget of D23 that is a sizing input, not a problem.
- A simulated device's descriptors are worth checking octet for octet against the real
  one's: the stack sets only the manufacturer code of the node descriptor, and a
  device that answered UNSUPPORTED_CLUSTER for clusters it advertises would mislead an
  interview. The real values are in legacy deCONZ's `device_descriptors` table.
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
- What legacy does is best taken from the engine and the library it runs on, not from a
  reading of them. Legacy's own Duktape, run over every DDF script, found four `padStart`
  and `R.item()` edges p4 had wrong; the bench's Qt contradicted what would have been
  written from memory (0.1 is false as a bool, a half rounds away from zero, 100000 is
  `"1e+05"` as text); and reading the code it runs showed that no generic item's range is
  ever checked (`ddf-fixes.md`).
- A recursion limit is sized from the stack of the thread that runs it, in the
  sanitizer build: the run's 256 levels of expression fitted the core queue's 512 KiB
  without ASan and overflowed with it; the corpus needs 12, and 64 is kept.
- A fuzz target over a path behind gates needs real inputs to damage: random frames
  reached a script 13 times in 20 000, damaged real ones 13 903 times.
- Legacy's "first DDF read wins" depends on the order its directory listing gives;
  p4 reads each directory in byte order, so the first is the same on every system.
- A DDF item is half of itself: legacy completes it from the generic item of its name
  (its functions unless static, its refresh interval, access, visibility and default),
  so compiling a DDF needs `generic/items` first. Compiling all of them at the start is
  63 ms and 6.2 MB for legacy's corpus, which keeps the disk off the model's thread.
- Legacy leaves a malformed report out of a binding and keeps the DDF; reading its code
  found that it also leaves out a report whose change is written as a JSON number. p4
  does the same, and such DDFs are listed to be fixed, not worked around.
- An interpreter checked against itself proves nothing: its expected values come from
  legacy's own Duktape 2.7.0, built outside the tree as a throwaway oracle, so that what
  the survey had to leave open (number to string, completion values, `==`) was settled
  by the engine the DDFs were written against.
- Legacy reads a script after merging the generic items, relative to the DDF, so a
  generic item's script is named relative to whichever DDF takes it; and `let` works
  only through a textual rewrite. p4 does both as legacy does; both are listed to fix.
- Legacy's binding rounds lean on its core's state: the core adds a binding to its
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
- Legacy's tolerance of odd answers is in its dispatcher (`de_web_plugin.cpp`), not in
  `device.cpp`: there a Bind_rsp is any ZDP response of the sequence number, and a Read
  Reporting Configuration Response any one of the device's. Read off `device.cpp` alone,
  p4 had matched cluster, endpoint and sequence number. A device answering from another
  endpoint would have stalled every round where legacy carried on.
- Legacy keeps a device's manufacturer and model only as its sub-devices' items: its
  write of device-level items is commented out. A device with no DDF, so no
  sub-device, comes back without them and is interviewed again, in legacy and in p4.
- A suite that talks to an actor before the supervisor started it hides what the
  actor needs at its start: the model's actor suite did, until the model loaded kept
  devices at its start. The scripted network is now a component, started after the
  model, as the real one is.
- A log line has 160 characters: a kept device's line lost its DDF's path at the end
  until the sub-device types moved to the resources line. A long line is cut, not
  wrapped.
- A group has two spellings in legacy's file: `groups.gid` in hex (`0x4E20`), and
  `config/group` in decimal (`20000`, `Group::id()`), compared as text. A group row
  needs a name, or legacy's load skips it.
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
- A DDF's parameters are not all read: legacy's `xiaomi:special` checks neither `mf`
  (75 of its 161 items name one) nor `at` (its walk takes the frame's first special
  attribute, so three items naming 0xff07 read 0xff01's tags), and its endpoint is any
  where `zcl:attr`'s is the sub-device's. Only its code says so: the DDFs read as if
  each were checked.

### 5.6 Lessons from the text refactor (D30, 2026-11-16)

- A rewrite of a codec held against the old one, both linked into a throwaway driver
  over millions of random inputs, finds what the suites do not: it was the same for
  ZDP, but for ZCL it showed a cap the old code got wrong, and for config/group that
  its cut of each entry to 15 octets had hidden that the list's 64 could overflow.
- Legacy's reading of text is only learnt by measuring it. Its UTF-8 walk takes
  `C5 44` as valid, Qt's `fromUtf8` makes a U+FFFD of a lead alone (not of a maximal
  subpart), and the DDFs carry the result (IKEA's `WS\ufffdclear`). A throwaway oracle
  running legacy's code on Qt gave `test/fixtures/zcl`, 442 cases.
- Legacy trims a device's manufacturer and model (`Item.val = Attr.val`, then
  `setValue`); p4 read them past the item and kept a padding space, which would have
  matched no DDF.
- A counted field declared `char[]` compiles where a C string is due and is read from
  its length octet: the sim did so. Declared `uint8_t[]`, the compiler refuses it.
- An atom table without a freeze needs its rule where text enters: only kept text is
  added, a name from outside is looked up. Otherwise a script or a request could fill
  the table, which never shrinks.

