# Architecture in detail

What the tree is made of, how its parts talk and in which order they start and
stop. The plan behind it is `docs/internal/plan.md` (§3 for the actor layout, §5 for the
milestones). **After reading** you know where something happens and where a new
part goes. The same in pictures, without the detail: `docs/architecture.md`.

## 1. Layers

Each layer is one CMake library and links only the layers below it; the source
audit fails on an include that goes upwards. Where they go, and what lands where as
deCONZ v2's features come: `layers-plan.md`.

| Layer | Library | Holds |
| --- | --- | --- |
| app | `deconz_app` | the supervisor (`sup.c`, its pure state machine; `supervisor.c`, its actor), the options (`args.c`) and what they and their defaults settle (`app_setup.c`), and `main.c` in the executable |
| webapp | `deconz_webapp` | the web app's stats actor (`stats_actor.c`), the http actor's handler, and the snapshot's JSON (`stats_json.c`, pure); its page is read from `--http-root` (`webapp-plan.md`) |
| rest | `deconz_rest` | the REST API (`http-plan.md`): its router, which tells a key made from a resource of a key, its path split by `api_path` (`rest_route.c`, pure), deCONZ v2's answers and errors every resource gives, and one dispatch of a call api_path routes: its 404 or 405, a write carried out by api_write, a GET answered by the resource's own function from what the call reads, the core's state and the clocks at the call, the actor's (`rest_api.c`, pure), a module of each resource, the `/devices` one's calls answered from the model (`rest_devices_api.c`) and their JSON written (`rest_devices.c`, pure, its paths parsed too), deCONZ v2's keys (`rest_keys.c`, pure but for its reads and writes on the store's thread) and its actor (`rest_actor.c`), which checks the key, finds the resource by its name in its table and sends the answer from the store |
| core | `deconz_core` | the model, the device layer and the behaviours in one struct, turned by calls with the time the caller sets, sending and reporting through a sink (`core.c`, pure); the behaviours' sinks, their events handed on (`core_events.c`); api_write's sink, each write one call into the module that owns it (`core_write.c`); the core thread's actor around it (`core_actor.c`): network 0's and the store's messages decoded into its calls, the clocks read, the timer armed, its reports logged and its events given to who watches them; network 0's client; the load of zll.db at the start, each owner's restore of its rows, and the store jobs writing each row due and deleting a deleted device's or sensor's rows, at most one job with the store (`core_db_sync.c`, pure); alarm system 1's panel status on its keypads and their IAS ACE commands handed to it (`core_keypad.c`, pure); the Daylight sensor, its state from the sun's times (`core_daylight.c`, pure) |
| api_write | `deconz_api_write` | every write of the REST API's but `/devices` as deCONZ v2 makes it, an address, a method and a body, a client's and a rule's or schedule's alike (`api_write.c` a rule's address and answers, `api_write_route.c` a route's write, a file a resource, pure): what it reads and the sink of the core's calls its effects go through in one inputs struct the core gives (`core.c`), deCONZ v2's answers and status given back for REST to write (`rules-plan.md` §6) |
| api_state | `deconz_api_state` | what the API reads of the core, the model, the devices, the groups' state, the rules and the schedules, read only, and the object a route names found in it (`api_state.c`, pure): a light or a sensor, of an id or a sensor's uniqueid, a group, a scene, a rule, a schedule, which REST's GET writes and a rule's GET action asks is there; a rule condition's item and the REST id of the uniqueid it names (`ApiState_RuleItem`, `ApiState_RuleIdOf`), which the core gives the rules as their sink's `item` and `idOf` |
| api_path | `deconz_api_path` | deCONZ v2's API paths (`api_path.c`, pure): a path split as deCONZ v2 splits a request's, empty parts skipped, and what it names for a method, its ids read, the one table REST's calls and a rule's or schedule's actions are routed by, as deCONZ v2's rule actions are requests to the same handlers |
| zdp_mgmt_lqi | `deconz_zdp_mgmt_lqi` | the round of neighbour tables (`src/zdp/zdp_mgmt_lqi.c`, pure, a library and a layer of its own in its protocol's directory): the coordinator's, by its APS loopback, and each reachable router's in turn, one a minute, page by page by Mgmt_Lqi_req, a table replaced in the model once read whole (`network-map-plan.md`) |
| device | `deconz_device` | the devices' behaviour on the model's data, its state a table of its own beside the model (`Devices`, `device.h`: each device's interview, match, binding round, reads and sends, the open requests, the read tick, the nodes learnt; beside each model item its DDF item, `device_item.h`, and each resource its sub-device), one file a concern sharing `device_inner.h`, a concern's pure state machine a module beside it (`layers-plan.md`): the network's events taken and given to each concern, the turn (`device.c`); a device asked what it is, or given back as zll.db kept it (`device_interview.c`; the interview, `interview.c`, a pure state machine); its DDF chosen, and again when its OTA version changes (`device_match.c`); its bindings in rounds (`device_bind.c`; the round, `bind_round.c`, a pure state machine, `binding-parity.md`); its items read as deCONZ v2's device tick polls them (`device_read.c`; `item_read.c`, a pure state machine, `read-parity.md`); requests and commands (`device_change.c`), a request's items set and verified as deCONZ v2's StateChange does it (`state_change.c`, a pure state machine, `state-change-parity.md`); its frames through the items' parse functions and their scripts (`device_parse.c`); its time items stamped on the events their item files name (`device_stamp.c`); a sensor's items as deCONZ v2 treats them by name, a presence or a vibration back to false after its `config/duration` and a client's `config/offset` moving its temperature and humidity at once (`device_sensor.c`); the tag a request carries back in its confirm (`device_tag.c`, pure) |
| ddf | `deconz_ddf` | the DDFs: each one's identity, its file's length and hash, and the match of a device to it (`ddf_index.c`, pure), indexed at the start by the scan of a directory tree (`ddf_scan.c`); one compiled with the generic items merged in, into an arena (`ddf_compile.c`, pure), the first time a device's match asks for it, on the core thread (`ddf_load.c`); their files read through the platform's file calls (`ddf_reader.c`), their JSON with the json layer's parser, and this tree's generic commands and items built into the program (`ddf_commands.c`, `ddf_items.c`, `deconz_ddf_builtin`; `ddf-commands.md`, `item-definitions.md`) |
| js | `deconz_js` | the DDF JavaScript, an interpreter of our own (`ddf-js-survey.md`): its tokens (`js_lex.c`), its tree (`js_parse.c`), its values and conversions (`js_value.c`), its run (`js_run.c`) and its built-ins and host objects (`js_native.c`), all pure; the host answers for Item, Attr, R and ZclFrame through `JsHost`, and for a command's Param |
| apsde | `deconz_apsde` | the APS data service as the core thread uses it (`apsde.c`, pure): every APSDE-DATA.request through `Apsde_DataRequest`, tagged with the owner its confirm goes back to, `Apsde_OnConfirm`; the ZCL and the ZDP sequence numbers; the count of requests not yet confirmed that every sender keeps below `APSDE_REQUESTS_OUT_MAX`; every APSDE-DATA.indication read once, its ZCL header with it, and handed to the receivers the core adds, in their order (`Apsde_OnIndication`); the addressing of a ZDP request, a ZCL unicast and a groupcast |
| zigbee | `deconz_zigbee` | a network (`zigbee.c`) on phoscon_zbstack, its request table (`zigbee_requests.c`), its messages (`zigbee_msg.c`), its tables (`zigbee_state_db.c`), its save policy (`zigbee_save.c`) and db sync (`zigbee_db_sync.c`), and its actor (`zigbee_actor.c`) |
| model | `deconz_model` | the data, passive (`model.c`: the devices, their resources and items, the names; `model_restore.c`: the kept items given back and chosen to be kept; `model_device.c`: the device's own resource, its sub-devices nested in it, its items mirroring the device's fields as `devices/generic/resources/device.json` names them; sharing `model_inner.h`): what is kept between runs in deCONZ v2's tables (`model_db.c`, the groups' and scenes', the rules' and schedules' and the sensors' tables each a file beside it, `model_db_inner.h` what they share, run on the store's thread), the groups `config/group` names (`model_group.c`, pure), deCONZ v2's uniqueids (`model_uid.c`), an item, its definition from its item file and its value as deCONZ v2 reads and sets it (`model_item.c`), the definitions a table of the model's, its resources made from specs the device layer gives (`item-definitions.md`) |
| zcl | `deconz_zcl` | the Cluster Library's frames, made and read, bytes both ways (`zcl_codec.c`, pure), and its identifiers (`zcl_spec.h`) |
| zdp | `deconz_zdp` | the device profile's frames, made and read, bytes both ways (`zdp_codec.c`, pure) |
| graphics | `deconz_graphics` | the graphic files (`docs/formats/graphics.md`): a file's structure checked as its octets are read, its SHA-1 beside it (`graphics_check.c`, pure); the library of the shipped root and the uploads, the drawing styles' files beside it, each file's size and SHA-1, an upload taken, put and removed (`graphics_files.c`), the REST actor's, on the core thread |
| store | `deconz_store` | the database seam (`sql.c`, the only file that sees SQLite) and the store actor (`store.c`) |
| http | `deconz_http` | HTTP/1.1 as RFC 9112 asks: the request head's reader (`http_parse.c`), the answer head's writer (`http_answer.c`), the connection machine (`http_conn.c`), all pure, a head held for its caller and a body streamed out among it; files built in (`http_files.c`); a web root's files, its path rule (`http_root.c`); the http actor on the io thread (`http_actor.c`), a site's root served from disk, a body a handler takes written to a file, an answer sent from one, and its messages (`http_msg.c`) |
| runtime | `deconz_runtime` | the actor runtime (`rt.c`) and its stats protocol (`stats.h`: STATS_M_ASK and STATS_M_REPORT, each owner reporting on its own thread), the id registry (`rt_ids.h`), the timer actor (`timer.c`) and its table (`timer_table.c`), the lifecycle protocol every component speaks (`lifecycle.h`) |
| crypto | `deconz_crypto` | scrypt on the OpenSSL `openssl` opened (`Openssl_Init`), and a password's hash as deCONZ v2's `$scrypt$N=…$r=…$p=…$<salt>$<key>` text, made and checked (`crypto_scrypt.c`): an alarm system's code |
| tls | `deconz_tls` | TLS behind one interface over memory buffers, no socket of its own (`tls.h`, §6), on the OpenSSL `openssl` opened (`tls_openssl.c`); a server's context and sessions, a client's that check the server's certificate and host name, self-signed certificates as deCONZ v2 makes them |
| openssl | `deconz_openssl` | OpenSSL 4 or 3 opened at run time, libssl and its libcrypto as one pair from one installation, the functions this tree calls looked up by name into one table (`openssl.c`) |
| log | `deconz_log` | the process log and its ring |
| json | `deconz_json` | JSON written as deCONZ v2's `Json::serialize` writes it, keys in its order, for the REST API and the http actor (`json_write.h`, `http-parity.md`); and JSON parsed with CJ, for the DDFs and the REST API's request bodies (`json_parse.h`, `cj_ex.h` its `_ex` module of CJ); one object's keys typed as deCONZ v2 walks a PUT's body (`json_keys.h`); a value written again as `Json::serialize` orders it (`json_canon.h`) |
| platform | `deconz_platform` | `pl.h`: time, the console, stop signals, files, the C library's numbers (`pl_math.c`) and paths joined (`pl_path.c`), both on every platform; `pl_posix.c`, `pl_win32.c` (a stub); `pl_net.h`: non-blocking TCP sockets, numeric addresses and one poll over many sockets (§6), `pl_net_posix.c`, `pl_net_win32.c` (a stub) |
| sun | `deconz_sun` | the sun's times of a day at a place, suncalc's getTimes, a time the sun does not reach that day left out (`sun.h`, pure but for the platform's maths) |
| base | `deconz_base` | `DcStatus`, the byte primitives, the arena, text as views and counted fields (`dc_str.h`, `coding-rules.md` §8), SHA-1 (`dc_digest.h`), deCONZ v2's times, a time of day and a weekday (`dc_time.h`), texts in slots packed in the caller's memory (`dc_text_pool.h`), a set of ids of 16 bits (`dc_id_set.h`), monotonic deadlines across the clock's wrap and the monotonic time of a wall-clock second (`dc_deadline.h`), the atom table over the caller's storage, its lock the owner's (`dc_atom.h`), the memory configuration's sizes and the text limits the layers share (`dc_sizes.h`), the additions to u_bstream, u_sstream and u_base64 (`u_bstream_ex.h`, `u_sstream_ex.h`, `u_base64_ex.h`) |
| vendor | `u_bstream`, `u_sstream`, `u_base64`, `u_threads`, `am_service`, `cj` | the owner's libraries, pinned (`vendor/MANIFEST`) |

Later layers go between model and app as they come (`docs/internal/plan.md` §5.1). The http
layer sits above runtime, so the web app and the REST API above model both use it,
and it knows no route of theirs: the webapp layer hands it its files and its handler. The model uses only `zigbee_types.h`
of the zigbee layer's headers, so no type of the Zigbee stack reaches it.

The zigbee layer splits in two, as every actor with real work does: `Zigbee` (`zigbee.h`) is
the network, turned by its caller with the time and reporting through a sink, with
no actor, thread or clock; `zigbee_actor.c` turns it on its thread and translates
messages. A simulation turns the same `Zigbee` beside simulated devices on one thread
(`test/sim/`).

## 2. Actors and messages

Concurrency is the actor model on `U_thread` (the owner, 2026-11-15), as in prototype
3's `net_core`: threads let slow work, as writing the database, run without blocking
the others, and one address space without isolation between actors is fine for this
use. The owner's notes of the same day, kept in mind and not built yet: the supervisor
gets restart policies per component, Erlang-like, before the components multiply; the
hand-written message codecs are to become more manageable, still testable, before the
model's and the REST API's messages; the actor service itself is improved on a branch
of `actor_model` for general use (`docs/internal/status.md` §3).

The actor service (`vendor/actor_model`) delivers messages between actors. Each
actor belongs to one message queue, and each queue is served by one thread.
Every id is in `src/runtime/rt_ids.h`.

| Thread | Queue | Actors |
| --- | --- | --- |
| main | none | the process (`RT_ACTOR_PROCESS`): sends, never receives; waits for signals |
| core | `RT_QUEUE_CORE` | the supervisor and the model, which arms one timer for its next deadline; the REST API's actor, which reads the model by function call and watches its events (`CoreActor_Watch`); the web app's stats actor, which reads the model on the thread that owns it |
| timer | `RT_QUEUE_TIMER` | the timer actor |
| zigbee0 | `RT_QUEUE_ZIGBEE0` | network 0's actor, which also turns its `Zigbee` every 5 ms |
| store | `RT_QUEUE_STORE` | the store actor, the only owner of the database connection |
| io | `RT_QUEUE_IO` | the http actor: polls its sockets for 5 ms, then serves its queue (`http_actor.h`) |
| discovery | `RT_QUEUE_DISCOVERY` | the discovery actor: polls its SSDP socket for 20 ms, then serves its queue; the handler of `/description.xml` (`discovery_actor.h`) |
| log | none | the log writer (not an actor: it drains the ring) |

- **Messages are encoded**, not structs: the sender writes typed fields with the
  service's `msg_put_*`, the receiver reads them in the same order and checks
  `msg->status` once. A message holds up to 4096 bytes (`AM_MAX_MESSAGE_SIZE`).
  Each message id's header comment states its fields.
- **Every message holds at least 3 bytes**, the service's minimum (room for a `u16`
  tag), and one whose fields are shorter starts with a `u16` tag: the lifecycle
  commands carry the supervisor's step in it, and their answers carry it back.
- **Kinds**: a *request* starts with a `u16` tag and is answered by a *response*
  that starts with the same tag and a `u8` status. The service answers a request
  itself with `AM_RESPONSE_STATUS_TIMEOUT` after 400 ms, so requests are for quick
  answers only. Anything slower is a *notification* answered by a notification,
  with a deadline on the timer actor (the lifecycle protocol does this).
- **Ids**: `AM_MESSAGE_ID_COMMON_*` for a message every actor of a kind
  understands (`LIFECYCLE_M_*`), `AM_MESSAGE_ID_SPECIFIC_*` for one actor's own
  (`TIMER_M_*`); a receiver of a specific message checks the sender.
- **Memory**: `AM_Alloc` is an arena of `RT_MEMORY_BYTES` (`rt.c`), 2 MiB. The
  service allocates each queue once (`capacity × 4096` bytes) and its message pool up
  to the most messages being built at once, then recycles them; `Rt_Shutdown`
  releases it all. `main.c` checks at build time that the queues and a pool of
  256 KiB fit. `RtStats` counts what did not fit and what was not delivered,
  and `main.c` logs it at exit.
- **The process's footprint**: 15.5 MiB on the bench with 8 devices (2026-11-18,
  macOS's physical footprint), two thirds of it the 484 DDFs, parsed whole whatever
  the devices are. A device costs about 6.5 KiB in the model (`ModelDevice` 2 640
  bytes, its items 176 each, 200 since reads, about 21 of them), so 200 devices would come to about
  19 MiB, with the model's limits raised and SQLite's cache capped as it is. The owner,
  2026-11-18: "19MB is pretty good already, meaning we are on a good path, no change
  needed yet". When it is: only the DDFs in use parsed (about 9 MiB less), and an
  item's text kept apart from the item, which only a String item uses (200 to about
  70 bytes). The http actor's 32 connections, with the REST API (2026-11-20), are
  32 × 16 KiB of queue and 16 KiB of input: 1 MiB, from 512 KiB; its body slots 9 of 64 KiB, one more
  than the 8 before the page joined the API's port, so that each site's events have slots of
  their own and the requests keep 4. The requests' queue adds 75 KiB (2026-11-20): 32 of 2 416 bytes, each
  target a copy of its item, each command's frame made; the generic commands 48 KiB, 64
  of 768 bytes, 3 of them used.

## 3. Start and stop

```
main            log  →  runtime  →  core queue, timer, supervisor  →  threads  →  START
                ...  wait for SIGINT/SIGTERM, or the supervisor's end
                STOP (idempotent)  →  supervisor done  →  runtime shutdown  →  log shutdown
supervisor      component 0 … n-1 started in order, each within its deadline
                n-1 … 0 stopped in reverse, each within its deadline
```

- **The lifecycle protocol** (`src/runtime/lifecycle.h`): the supervisor sends a
  component `LIFECYCLE_M_START` or `LIFECYCLE_M_STOP`; the component answers with
  `LIFECYCLE_M_STATE` (started, failed, stopped). The rules of the order, the
  deadlines and the failures are `src/app/sup.h`'s, and every transition is in
  `unit.sup`.
- **Signals** reach only the main thread: `Pl_SignalsInit` blocks them in every
  thread before any starts, and `Pl_SignalWait` takes them. The supervisor's end
  wakes the main thread with `Pl_SignalRelease`.
- **Shutdown always ends**: a component that does not stop within its deadline is
  given up on and logged, and the next one is stopped.

## 4. Keeping data

- **zll.db is kept** (the owner, 2026-11-15): existing installations keep their
  database. It is extended, never migrated or replaced. Its modern part, the
  reference, is everything deCONZ v2 does with the `devices` and resource items tables,
  with the reads that code makes from the older tables; the boundary is blurry.
- **The store knows no table.** An actor lends it a job (`StoreJob`: a function and
  its context) with `Store_Submit`; the job runs on the store's thread against the
  connection, and `STORE_M_JOB_DONE` answers it. Until then the requester does not
  touch what it lent.
- **Batches**: the jobs that arrive together run in one transaction, each in a
  savepoint, so one that fails takes back only its own writes; the answers go out
  after the commit, so DC_OK means written.
- **Order**: the store is the supervisor's first component. It opens before any
  actor asks it, and every job queued before its stop runs before it closes.
- **A network** is kept in prototype 3's tables (`zigbee_state_db.c`). Its db sync
  (`zigbee_db_sync.c`) loads it at the start, saves it as `zigbee_save.c` decides (a change
  of identity at once, counters within a quarter of the stack's bank, anything else
  within 10 minutes) and once more before the stop. Every start moves a kept network
  key's counter on by `ZIGBEE_START_COUNTER_JUMP` (8192) before the stack's bank
  (`ZigbeeSave_Jump`), so a restart comes back past the frames a run sent while its saves
  failed, some two hours of them at the bench's rate; a counter without room left for it
  fails the start (the owner, 2026-12-02). A failing save is told once, and its end; a
  network key's counter past what a restart comes back to, once until a save is written,
  from each capture (`status.md` Z10).

## 5. Where a new part goes

- A pure state machine or codec: a module with a caller-owned struct, a unit
  suite and a fuzz target.
- Data an actor keeps: its own table module, run as store jobs, with a unit suite
  on a database in memory and a fuzz target for its reader.
- An actor: its own module around the pure one, an id in `rt_ids.h`, its messages
  in its header, and, if it has a lifecycle, an entry in the supervisor's
  component table in `main.c`.
- Anything that calls the operating system: a function in `pl.h`, implemented in
  each `pl_*.c`.

## 6. Sockets and TLS

Settled by the owner on 2026-11-17. TCP is the platform's (`src/platform/pl_net.h`;
"We wont use deconz-lib directly N_* is just a inspiration for our own platform
abstraction"): non-blocking sockets, numeric IPv4 and IPv6 addresses, one poll over
many sockets with a timeout, for an io thread that cannot wait on its queue. Kept from
deCONZ v2's `n_tcp`, `n_ssl` and `n_ssl_openssl` (deconz-lib 46b6999): the TLS backend
behind an interface, its state over memory buffers and apart from the socket. Not kept:
blocking reads, writes and accepts, a zero-timeout `select` per socket, fd 0 as
"none", a bind that ignores its address, and a client that checks no server
certificate. deCONZ v2 ignores SIGPIPE for the whole process; p4 asks each socket not to
raise it.

TLS is OpenSSL, opened at run time by its versioned name as deCONZ v2 opens it, with the
few types and constants p4 uses declared by p4, so a build needs no OpenSSL and a
system without one runs HTTP without HTTPS, logged. OpenSSL 4 (`libssl.4`) or 3
(`libssl.3`), of two in one place the newer ("OpenSsl 4 support yes"); 1.1.1 is out of
support since 2023, and a system on it runs without HTTPS. Only functions and
constants both majors have are used, and the suites run on each the machine has.
OpenSSL 4 matches a host name against a certificate's subjectAltName alone, so the
self-signed certificate carries its name as both CN and subjectAltName. OpenSSL's own
heap is allowed as a deviation of the no-heap rule, bounded by a fixed number of TLS
connections, its failures counted.

## 7. Options and defaults

Without options `deconz` runs on reasonable defaults (the owner, 2026-11-15): deCONZ
v2's data directory and the first ConBee found, by its serial number as
phoscon_zbstack's locator names it. deCONZ v2's command-line form (`--name=value`) and
its options are kept, those not used yet accepted. A new network's channel is chosen
by an energy-detection scan among the primary channels 11, 15, 20 and 25, which
Phoscon RCP measures: the scan is the stack's, the choice p4's (`zigbee_channel.c`).
`--permit-join=<seconds>`, 0 to 254, closed by default, opens joining once the network
is up, so a simulated device can join before the REST API exists (the owner,
2026-11-15: "feel free to do anything needed to proceed"); deCONZ v2 opens joining only
through the API. `--http-port=<n>`, deCONZ v2's 8080 by default, 0 for none, and
`--http-listen=<address>`, every IPv4 and IPv6 address by default, serve the REST API
and the web app's page on one port, and `/description.xml`. `--http-root=<dir>`, deCONZ
v2's, names the web app's directory, read on every request: by default p4's own, `webapp/`
in the data directory the program is built for (`DECONZ_DATA_DIR`, by default
`<prefix>/share/deconz-p4`), where an install puts it; a user's own by the option
(`webapp-plan.md` §4). `--graphics-root=<dir>` names the graphic files that come with the
program, by default `graphics/` there. A directory not there is warned of by its option
and p4 runs on. `--upnp=<n>`, deCONZ v2's, 0
for no SSDP, which is off too when `--http-listen` is a loopback address (`http-plan.md` §3; the owner, 2026-11-20: "it's
good to just expose minimal ports"). The page's port of its own, 3700 until then and
`--webapp-port` after, is gone (the owner, 2026-11-25: "we don't need a --webapp-port, the legacy arguments are enough and we want to serve over one port anyway"). `--pan=<0xnnnn>`, p4's own as `--channel` is, names a new network's PAN, the stack drawing
one without it; a kept network keeps its own (the owner, 2026-11-25, for the RaspBee on
skynet11, so a new network forms on channel 11 / PAN 0x4b1d as the bench allows). `--baudrate=<n>`, deCONZ v2's, sets the RCP's serial rate, one the stack's link takes (9600 to
921600); without it a ConBee I runs at 57600 and every other RCP at 115200, so a RaspBee I on
its UART needs `--baudrate=57600` (the owner, 2026-11-25: "note the baudrate is 57600"). A port that cannot be bound is logged and
left out, the rest runs.
