# Status

What is built, what is not, and what the tree still needs from the libraries it
vendors. Updated with every milestone (`docs/internal/plan.md` §5.1). 2026-11-23: M1 to M3, M4 but
what §2 lists, M5 begun, and M6's runs on the bench's RCP.

## 1. Built

| Part | State |
| --- | --- |
| Platform layer | POSIX: monotonic time, entropy, console, stop signals, thread names (`u_threads_ex`); TCP (`pl_net.h`, architecture §6): non-blocking sockets over IPv4 and IPv6, listen, accept, connect, read, write, one poll over up to 256 sockets with a timeout, a peer's close a status and never SIGPIPE; nothing uses it yet (M5). A shared library opened at run time; a file written whole, beside it and renamed over, a private one mode 0600. Compiled and run on macOS only (§2). Windows: a stub |
| Base | byte primitives, the arena, build-time assertions; text as views and counted fields (`dc_str`), the atom table (`dc_atom`), SHA-1 (`dc_digest`, FIPS 180's examples and RFC 6455's handshake), times (`dc_time`), texts in slots (`dc_text_pool`, the rules' and the schedules'), ids held (`dc_id_set`, the rules', the schedules' and the resource links', and the load's of their tables), and what u_sstream, u_bstream and u_base64 lack (`u_sstream_ex`, `u_bstream_ex`, `u_base64_ex`, which keeps text from outside from the octets u_base64's decode table does not cover), every module's text and frames built and read with them (coding rules §8) |
| TLS | `src/tls/` (architecture §6): OpenSSL 4 or 3 opened at run time (on the bench Homebrew's `openssl@4`, 4.1.0, and `openssl@3`, 3.5.9, the suites on each), sessions over memory buffers, a server's from a PEM certificate and key, a client's trusting the certificates it is given and checking the host name, each session keeping its own failure's text; a self-signed certificate made as deCONZ v2 makes one, its serial random where deCONZ v2's is the time, its name a subjectAltName too, which OpenSSL 4 needs, its key mode 0600. Run back to back in memory only; no socket or HTTP uses it yet (M5) |
| JSON | `src/json/` (`json_write.h`): JSON written as deCONZ v2's `Json::serialize` writes a QVariant, octet for octet on 733 cases deCONZ v2 answered under Qt 6.11.1 (`test/fixtures/json/`): keys in a QMap's order, refused out of it; text as `fromUtf8` reads it; doubles in fixed notation, the fewest digits; but controls as `\u00xx` and NaN and the infinities as `null`, where deCONZ v2 writes no JSON (`http-parity.md`). Nothing uses it yet |
| Log | ring of 256 lines, a writer thread, dropped lines counted and reported |
| Runtime | the actor service on a 1 MiB static arena; named threads; the timer actor; the lifecycle protocol |
| Supervisor | start in order, stop in reverse, deadlines, failure handling |
| Network | one coordinator network on phoscon_zbstack v0.7.1 (`eb53a8b`, public; pinned, unpatched; the measurements below on an RCP were made on 480b138): forms on an RCP or on a caller's radio, takes APS requests (32 at once, each confirmed exactly once), reports state, indications, joins, departures, address changes and its children's polls; its actor is a supervisor component |
| Store | SQLite 3.54.1 on an 8 MiB static heap behind `sql.h`; the store actor, the supervisor's first component, running lent jobs in batches with a savepoint each |
| Kept network | in prototype 3's `net_*` tables: loaded at start (a new network with a drawn seed when none is kept, a failed start when the kept one cannot be read, or when a network key's counter has no room left for the jump and the bank before 2^32, told: its key must be switched), every network key's outgoing frame counter moved on by 8192 before the stack's bank of 256 at each start of a kept network (`ZIGBEE_START_COUNTER_JUMP`), told once in the log, so a restart comes back past the frames a run sent while its saves failed: an outage of failing saves up to some 8000 frames, about two hours at the case's rate, and past that the log says so, "network 0's frame counter passed what a restart comes back to", an ERROR once until a save is written, watched once the run's first save is answered or out 10 s; link keys' counters, moved only by joins and key exchanges, a few frames each, take the bank alone; saved when it comes up, as the policy says while it runs, and before it stops; a failing save told once with the store's status, and its end, "network 0 is saved again", a failing last save before the stop told as that alone, `saves` and `savesFailed` in `/stats` (2026-12-02, `unit.zigbee_save`, `unit.zigbee_db_sync`, `integration.zigbee_store.second`, `.spent`, `sim.zigbee`) |
| `deconz` | runs the store and, when it has an RCP, network 0, from its options or their defaults (`deconz --help`); `--permit-join` opens joining once the network is up (architecture §7); stops on SIGINT or SIGTERM; exit 0, 1 after a failure, 2 for an option refused. deCONZ v2's options are accepted |
| RCPs | ConBee I, II and III found over USB by deCONZ v2's rule and named by serial number; a named one looked up for its baud |
| Channel choice | a new network with no `--channel` scans 11, 15, 20 and 25 (`Zb_StackEnergyScan`, 15.36 ms x 17 a channel) and forms on the quietest, within 3 dB preferring 15, 20, 25, then 11; nothing measured, or a radio without the scan, leaves 15. The levels and the choice are logged |
| Model | network 0's client (`src/model/`): a device that announces enters its table (64) and is interviewed, at most 4 at once, each step with bounded attempts: node descriptor, active endpoints, every simple descriptor, and the Basic cluster's manufacturer and model on the first endpoint serving it; the outcome is logged. A device matched to a DDF without doubt gets its resources, one a sub-device, with their items typed by their generic items (pools of 256 and 2048, packed, given back when it leaves); its ZCL frames then go through each item's `zcl:attr` parse function as deCONZ v2's `parseZclAttribute` takes them (its first-frame gate and latch, cluster, manufacturer code, endpoint, a Read Attributes Response's failed records skipped) and run the item's script with deCONZ v2's host: `Item`, `Attr` by ZCL type, `ZclFrame`, `R.item()` of the sub-device falling back to the item itself, `SrcEp`, `ClusterId`. A `xiaomi:special` item (its function file's script since 2026-11-27, `ddf-function-scripts.md`) takes a Xiaomi special report, the hourly one a Xiaomi sleeper sends with a poll (on the bench, lumi.sensor_ht's battery set 212 ms after its poll), as deCONZ v2's `parseXiaomiSpecial` takes it: a Report of Basic or of Lumi's 0xFCC0, whatever its manufacturer code, from any endpoint unless the DDF names one, its `Attr` the element its `idx` tags in the frame's first special attribute (0xff01, 0xff02 or 0x00f7, which `at` does not choose), walked as deCONZ v2's `parseXiaomiZclTag` walks it on all 616 cases of `test/fixtures/zcl/xiaomi.txt`. An item set by p4's own rules of what each datatype takes (`item-definitions.md` §4), its definition read from the generic item files built in, its range the file's or narrower where its DDF says so for a device, a value outside refused and logged, a time held in milliseconds and written in its file's format (one of local time not yet), lastseen, lastannounced and lastupdated stamped on the events their files name; a request's value held to the same rules; a change is an event, and logged. Once the network is up and names the coordinator, such a device's DDF bindings are made and its reports configured in rounds an hour apart, as deCONZ v2's binding sub-state machine runs them (`src/device/bind_round.h`), a round that failed tried again after 5 s, twice as long after each that fails in a row, an hour at most. A request sets a sub-device's items as deCONZ v2's StateChange does (`src/device/state_change.h`, `state-change-parity.md`): each target checked before any is sent, written by its item's `zcl:attr` write function, APS acknowledged, the values waited for 5 s, one not at its value written again, one not heard read, finished when all are heard at their values, failed after 180 s, refused at a write the device refuses; its id the model's, a later one of the same items replacing it, cancellable, its end told once and then forgotten; sent before reads, one send of a device's at a time, a sleeper's when it is awake. A request may be of commands (`ddf-commands.md`): this tree's `on`, `off`, `toggle`, `bri` and `ct`, built in, a user's of the same id in their place, offered to a sub-device by the items they require and changed by its DDF; each checked, its targets computed from the items as they are to be, its On/Off frame sent as deCONZ v2's `ZCL_SendCommand` sends one and its target verified. Nothing makes a request yet but `sim.model`: the REST face comes with the rest actor. Its items are read as deCONZ v2's device tick polls them (`src/device/item_read.h`, `read-parity.md`): from 8 s after the network is up, a device a second whose receiver is on and that is reachable, a sleeper when it is awake, while fewer than 4 requests wait for their confirm; each item with a `zcl:attr` read due when nothing came from the device within its refresh interval (30 s when it gives none), read in turn, three attempts, an attribute answered unsupported not read again; a device unreachable after 17 failed confirms in a row until heard; where deCONZ v2 reads on, a device that answers nothing has its reads rest 5 s, twice as long after each quiet visit, an hour at most: its binding table read, a binding made when missing or older than 1800 s, each report read back and configured when not as the DDF has it, at most 4 rounds at once, a sleeper's only when it is heard; and a binding to the coordinator its DDF no longer names removed (`binding-parity.md`). A groupcast binding binds to the group its sub-device's `config/group` names, allocated as deCONZ v2's `DEV_AllocateGroup` allocates it (`src/model/model_group.h`); a group binding of its cluster to another group is removed, as deCONZ v2 removes it. A binding to a device the network does not know (not the coordinator, no device of the table, none of the network's children or link-key holders, no learnt address, no device that left in the run) is removed as deCONZ v2 removes it, while the kept devices were read whole and no node found no room. Answers are taken as deCONZ v2's dispatcher takes them, so a device answering from another endpoint, or reading back with a sequence number of its own, is configured; one that refuses the read-back is configured each round, and one answering a configure with a Default Response is taken at its status, where deCONZ v2 fails both. Each outcome is set against deCONZ v2's in `docs/internal/binding-parity.md`. In the sim the model binds the plug and configures its six reports, an hour later reads them back and changes nothing, and its On/Off reports drive `state/on` both ways. Devices are kept between runs in deCONZ v2's own tables of zll.db (`src/model/model_db.h`), written as deCONZ v2's `database.cpp` writes them: `devices`, `device_descriptors`, `sub_devices`, and each sub-device's `attr/manufacturername`, `attr/modelid` and `config/group` in `resource_items`, and the groups allocated in `groups`, a row as deCONZ v2's. The actor reads them before it reports started, so before the network comes up. A kept device is known without an interview, matched, given its resources, and its first round starts at once, as deCONZ v2's do at startup; a sleeper's starts when it is next heard. One kept without names is interviewed, receiver on as the network comes up, a sleeper when it is heard; and a device never seen to announce is added on its first frame, when the network knows the sender's IEEE address, and interviewed then, where deCONZ v2's core adds a node it learns from routers' neighbour tables, which p4 does not read; an interview that failed starts again when the device is next heard (`docs/internal/interview-parity.md`); a child's poll, its MAC Data Request, counts as heard, as deCONZ v2 takes it for awake (Z7), a device's first in a run logged and all counted at the stop. `zcl_server` (`zcl-server-plan.md`) answers a device as the coordinator: its endpoint is deCONZ v2's, the server of Basic, On/Off, Time, OTA and IAS ACE and the client of Power Configuration, Poll Control, IAS Zone and IAS WD; the OTA query is answered without an image, Basic's and Time's attributes read, a keypad's Arm and Get Panel Status "not ready" as without an alarm system, a zone's Enroll Request, and a zone enrolled as deCONZ v2 enrols it; and a unicast ZCL frame from a device is given its Default Response as the Cluster Library's 2.5.12.2 asks (`answer-parity.md`): SUCCESS when taken and asked for, UNSUP_COMMAND, UNSUPPORTED_CLUSTER or MALFORMED_COMMAND for an error, asked for or not; counted by status. A ZCL character string becomes the text deCONZ v2's `Attr.val` holds (`ZclCodec_StringText`): UTF-8 as Qt's `fromUtf8` makes it, Latin-1 where deCONZ v2's walk fails, else `0x` and hex, as all 442 cases of `test/fixtures/zcl` measured on deCONZ v2 and Qt 6 say; an octet string (`ZclCodec_OctetText`) as deCONZ v2's own walk takes it, else `0x` and every octet in hex, as its 359 cases measured the same way say (the IKEA bulbs' `attr/productid`, Basic's ProductCode). |
| DDFs | read at the start from `--ddf-root` (deCONZ v2's option; `/usr/share/deCONZ/devices` by default on Linux, none known elsewhere) and the user's `<appdata>/devices`, which wins: each one's manufacturer and model pairs, status, sleeper flag, matchexpr and its file's length and hash indexed; one compiled the first time a device's match asks for it, on the core thread, its sub-devices, items, functions and bindings, with every generic item merged in as deCONZ v2 merges them, and kept until the stop (2026-11-30, `ddf-load-plan.md`); an interviewed device is matched by deCONZ v2's rules, of the Gold DDFs as deCONZ v2 enables by default, each matchexpr evaluated against the device as deCONZ v2's `DeviceDescriptions::get` evaluates it, what it reads of the device asked in the interview (2026-11-23, `interview-parity.md`). All 484 deCONZ v2 DDFs are indexed in 75 ms; compiled, as `ddfscan` compiles them all, they take 12.2 MB, none refused, one 18.7 KB at the median and 50 KB at the 90th percentile, in an arena of 8 MiB beside the generic part's 0.2 MB; 9 malformed reports are left out as deCONZ v2 leaves them out (`docs/internal/ddf-fixes.md`); every device on the bench matches its own |
| DDF JavaScript | p4's own interpreter (`ddf-js-survey.md`): ES5 statements and operators without functions, the built-ins and host objects the DDFs use, completion values as results, deCONZ v2's `padStart`; bounded in steps, depth and memory. It gives what deCONZ v2's Duktape 2.7.0 gives on all 176 cases of `test/fixtures/js` (number to string, ToInt32, `==`, `Math.round`, ASI, hoisting, `switch`, dates as UTC, `padStart`, `R.item()` as a value), and on every one of the 408 distinct scripts of deCONZ v2's DDFs against 18 scripted hosts, 7344 runs (`unit.js_corpus`: results, `Item.val` and `R.item()` writes); every one of the 2294 evals, scripts and matchexprs of deCONZ v2's DDFs compiles into the DDF arena with its DDF (item names, datatypes and sub-device types are atoms, 1438 with the pairs' in 22 593 bytes when every DDF is compiled). Parse, write and command scripts run (Model), and matchexprs choose a device's DDF |
| Simulated devices | `test/devices/` (testing §2) on the loopback radio, a Zigbee 3.0 joiner that takes a link key of its own, or with `keepJoinedLinkKey` an older device that does not: the LEDVANCE PLUG EU EM T, with the bench plug's active endpoints and simple descriptor octet for octet and its manufacturer code (the node descriptor's other fields are the stack's); it answers Read Attributes, Configure Reporting, Read Reporting Configuration, On/Off and Identify, its stack the binding commands, answers every cluster it advertises, reports through its bindings, and comes back from its captured state without a join (`sim.devices`). Its quirks, set by a test, play devices that answer about reporting from another endpoint, read back with a sequence number of their own, refuse the read-back, or answer Configure Reporting with a Default Response. Heimgard's HC-SLM-1 door lock, its Lock State turned by Lock Door and Unlock Door and reported (`sim.model`). On an RCP: `devsim` (`test/devices/dev_main.c`), which joins only the network and channel it is named and keeps its state in p4's own tables |
| Web app | the page of `webapp-plan.md` (`webapp/`), in pages switched by the address and the digit keys, from a list of pages: status and a line of APS frames received and sent on each; Stats: memory (a block of each region's cells, filled as it is, and a table), counters; Devices: the devices with what each reported in this run (on, brightness, temperature, battery, …, as `stats_json.c` picks them and `values.js` reads them) and their frames in and out; live over a WebSocket, a snapshot each second, with polling behind a proxy; read from `--http-root` on every request, p4's own installed in the data directory by default (`src/http/http_root.h`), and served on the HTTP port, `/stats` from the stats actor (`src/webapp/`): every owner's regions and counters copied on its own thread, the devices, the process's resident memory; `unit.stats_json`, `unit.pl_process`, seen with made-up values (`test/tools/webapp_preview.py`); `unit.http_root`, `fuzz.http_root`, `integration.process.root`, `webapp.js`, `audit.webapp` |
| vgor | the graphic tools in C, a program of their own (`tools/vgor/`, `vgor-plan.md`), linked with the platform layer and its base alone: the format's reader, writer and check (`grph`), and `vgor check`, which says every fault or problem a file has on a line, with its name; the text form (`grph_text`), `vgor compile` and `vgor decompile`, which write the octets and the text `text.mjs` wrote, a fault said at its line and column; `vgor render`, a still picture as the browser paints it, through the pose (`pose`), the painter (`paint`), a rasteriser (`raster`), Inter in three weights (`font`) and a PNG writer (`png`), within a tolerance of Chrome's pictures; held to the format's page, its conformance cases and poses, and the library's files and texts; `vgor.*` |
| HTTP | the request head's reader, the answer head's writer and the connection machine (`src/http/`, RFC 9112, `http-parity.md`): pipelined requests answered in order, deadlines from each state's start, bodies sent from where they lie; the http actor on the io thread, serving the web app and the REST API on one port, 8080 (`--http-port`, `--http-listen`; no port of the page's own since 2026-11-25), IPv4 and IPv6, a request its site's by its path and each site's events its own; WebSockets (`http_ws.h`, RFC 6455): the handshake, frames read and refused, pings, a handler's events queued per socket when they must arrive, or the newest sent, a slow reader skipping and holding no other back; answers and events of any length as objects of one store of 2 MiB (`http_store.h`, http-plan.md §9, 2026-11-23), sent from it in pieces, the slots holding requests' bodies only; no HTTPS or REST routes yet; `unit.http_ws`, `unit.http_events`, `unit.http_store`, their fuzz targets, `integration.http_store`, `integration.http_actor`, `integration.process.webapp` |
| REST API | begun (`http-plan.md` §7 step 7, 2026-11-20): the http actor's API site on `--http-port`, 8080, the web app's beside it on the same port, every path not the page's the API's, every method with its body, deCONZ v2's preflight and CORS origin, a request local only from the loopback naming no proxy (`http_view.h`); the rest actor on core: its router, deCONZ v2's errors, the keys of zll.db's `auth` table, `POST /api` from this host, `GET /api/<key>/devices` and a device's GET in deCONZ v2's shape (`http-parity.md`); a sub-device's commands listed and asked for, a request's state and its cancel (`ddf-commands.md` §10); a request's handled event on a WebSocket of `/api/<key>/devices/requests`, a stream of its own that the deCONZ v2 stream never has (2026-11-20, `state-change-parity.md` §7); `PUT /config`'s `permitjoin`; on `feature/lights` (2026-11-25, `lights-plan.md`), `/lights` as a face of `/devices`: deCONZ v2's ids from `nodes`, `GET /lights` and a light's GET in deCONZ v2's shape, `PUT …/state` of every key deCONZ v2 takes but the vendors' effects, `gradient`, `music_sync`, `speed` and `ontime` (2026-11-29); on `feature/sensors` (2026-11-27, `sensors-plan.md`, `groups-plan.md`, `rules-plan.md`): `/sensors` with virtual sensors and a sensor's delete, `/groups` with their lights kept on the lights, the action as a groupcast and scenes, `/schedules` and `/rules`, their actions and every write of the API's through `api_write`, `GET /config` and the full state, the basic config without a key, `devicename`, `fwversion` from the radio's text and the bridge id kept in `config2` (2026-11-30, `homebridge-plan.md` step 1), every key of a group's action (step 2), `PUT /lights/<id>/config` (step 3) and a light's name (`PUT /lights/<id>`, 2026-12-01), a window covering's and a warning device's state (step 4), a door lock's `config/lock` by its commands, a presence or a vibration back to false after `config/duration` and an offset applied at once to the temperature and humidity, each for every DDF device by its items (step 9, 2026-12-02), the deCONZ v2 WebSocket's `changed` events of lights, sensors and groups, its `added` and `deleted` of lights and sensors; on `feature/resourcelinks` (2026-11-30, `resourcelinks-plan.md`): `/resourcelinks`, the links kept in zll.db's `resourcelinks`, their count the memory configuration's (500 in the 64 MB one); on `feature/alarmsystems` (2026-12-01, `alarm-plan.md`): `/alarmsystems`, deCONZ v2's system 1 kept in its tables, its code hashed by OpenSSL's scrypt as deCONZ v2 hashes it, its devices' triggers, keypads by IAS ACE and its `changed` events. Not yet: Basic, the challenge, `/touchlink`, a scene's light state, webhooks, a rule's condition of an alarm system |
| Suites | 92 unit, 26 integration, 3 sim, 34 fuzz, 5 audit, 2 webapp: 162, and `unit.tls` again on each OpenSSL major found (two on the bench): 164, green in the plain, `address` and `thread` builds (2026-12-02) |

Measured on macOS 27 (arm64):
- On the simulated network a router joins at 740 ms of simulated time and answers a
  Node_Desc_req; the whole `sim.zigbee` suite runs in about 10 ms.
- The runtime's memory peaks at 539 952 of 1 048 576 bytes with the core and timer
  queues at 64 messages each.
- SQLite's heap peaks at 360 512 of 8 388 608 bytes saving and loading one network.
- A restored coordinator, its link to the router settled before the capture, is
  answered by the router at once and without a rejoin (`sim.zigbee`).
- On a copy of the bench's zll.db, p4 reads the network p3 left (state version 2,
  channel 12, the bench's PAN, 6 link keys, 1 child, 8 frame-counter windows) and
  restores it to up on a loopback radio. The copy was deleted after the check.
- On the bench's stick (ConBee II, phoscon_zbstack 480b138), p4 took over the network
  p3 left, from a copy of its zll.db: up 28 ms after the start on channel 12 and the
  bench's PAN, with no scan and no formation; saved once up and again at the stop, exit 0.
  In 272 s it sent a link status every 15 s (its NWK sequence number advanced by 19)
  and accepted fresh secured frames from 4 of the 8 senders it keeps windows for
  (their saved incoming counters advanced). Every outgoing counter it saved is ahead
  of p3's: the network key's by 274, one bank of 256 taken at the start and 18 frames
  sent; each link key's by one bank.
- In that run the runtime's memory peaked at 943 936 of 1 048 576 bytes, against
  539 952 in the suites (§2).
- The simulated LEDVANCE plug on air, on a XIAO ESP32-C6 with phoscon_rcp's RCP image
  and phoscon_zbstack 480b138: it joined the bench network through `deconz
  --permit-join`, came back from its saved state in a second run without a join, after
  joining had closed, and the coordinator kept its incoming window at exactly the
  plug's saved outgoing counter, so the restored run was not taken for a replay. The
  plug in turn heard the coordinator, the real plug and both bulbs. No ZCL was
  exchanged on air: p4 had no client to send any yet.
- The model on air: the simulated plug, rejoined afresh on XIAO #2 after phoscon_rcp's
  EUI-64 fix (now 10BDA3FFFEAFDF4C), was interviewed by p4 over the bench network in
  116 ms, from its announcement to its manufacturer and model. Restored later from its
  state, with an announcement, it was not asked again; whether the announcement reached
  the model the log of that run cannot show (it logs one since). The sim's interview of the same plug runs in
  simulated time; `integration.core_actor` drives the actor's messages on real threads.
- And the match on air: restored with its announcement, the plug was interviewed by a
  fresh p4 in 111 ms and matched to `ledvance/ledvance_plug_eu_em_t.json` of the 484.
- Bindings on air (2026-11-16, phoscon_zbstack d802f86): the plug, restored on XIAO #2
  with its announcement, was interviewed in 140 ms, and in the next 210 ms p4 read its
  binding table, made its 3 bindings and configured its 1 + 1 + 4 reports. The 6 reports
  the configure set off were lost on the plug's side (Z5); the periodic ones 300 s later
  set `state/on`, `state/consumption` (1234), `state/voltage` (230), `state/current`
  (21) and `state/power` (40, then 4 once the divisor 10 was read). p4 stopped with
  exit 0, its memory peak as before. Z5 is in since (d026794): in the sim the restored
  plug's reports now all arrive at once, and on air too (2026-11-16, 134 s): the six
  reached the items 0.9 to 1.1 s after the configure, none lost.
- Kept devices on air (2026-11-16, two runs of 150 s and 120 s on the bench's zll.db):
  - **The load:** p4 knew the 7 devices deCONZ v2 had kept before the network came up,
    6 of them matched to their DDFs, the coordinator's own row left out.
  - **The simulated plug:** interviewed in the first run and kept. In the second it
    was known when it announced, so it was not asked again, and it was bound and
    configured anew: its binding table does not survive devsim's restore.
  - **Real devices:** these were the first binding rounds p4 ran on them.
    - The real plug read back all 6 reports as configured.
    - Both IKEA bulbs read back 7, and in each run took one Configure Reporting, of
      Basic's 0x4000: they keep no such configuration to read back, so deCONZ v2
      configures it each round too.
    - Nothing was bound or unbound on them.
    - The Xiaomi sensor, asleep, and the repeater, gone and with no DDF bindings, were
      asked nothing.
  - **A failed first round:** the first round of each real device failed when its
    first request's confirm came back failed 10 s after the network came up, in both
    runs. The next try, 5 s later, went through. the phoscon_zbstack project's reading of R23.1,
    from the code and the spec with no capture behind it:
    - A restored coordinator knows no router neighbours (3.6.9 keeps none), and the
      routers aged it out while p4 was stopped.
    - So they discard its route request (3.6.4.5.2), and the discovery ends at
      nwkcRouteDiscoveryTime, 10 s.
    - The first link statuses, about 15 s in, clear it.
    The round's retry meets it, as deCONZ v2's does.
  - **zll.db:** p4 added only the new plug's rows. None of deCONZ v2's rows changed.
- Groups on air (2026-11-16, 45 s, p4 alone): p4 read deCONZ v2's one group (All,
  0xFFF0) with the devices, and changed no row. No bench device has a groupcast
  binding, so only the sim allocates and binds a group. In a run of 90 s with the
  removal of bindings to unknown devices in, no real device held one: nothing was
  unbound. Two later runs (60 s and 25 s) count the 7 nodes of the network's own
  state as known too, and log the removal armed ("every node known"): again nothing
  was unbound.
- On phoscon_zbstack v0.6.0 and Phoscon RCP 0.3.0 (2026-11-17, 152 s, p4 alone, with
  the interview on a first frame in): up 11 ms after the start on channel 12 and the
  bench's PAN, from the kept state; the 8 kept devices known, none to interview; the first
  rounds failed at 10 s and were done by 17 s, as on the older pins; the real plug's
  and the GU10's reports reached their items; exit 0, the memory peak as before. Every
  device heard was kept, so no device was added on its first frame: only the sim
  shows that.

## 2. Not yet

- **The interpreter's strings are byte strings**, where Duktape counts UTF-16 code
  units: a string with non-ASCII text from the host differs in `.length`, `.slice` and
  indexing. Every literal in the DDFs is ASCII (`ddf-js-survey.md` §7.8), so only host
  strings could meet it. A script a DDF takes from a generic item is compiled once per
  DDF (`tuya_swversion.js` 119 times); a cache could share them.
- **The corpus runs hold the engine, not deCONZ v2's host.** `unit.js_corpus` gives both
  engines the same scripted host, so what deCONZ v2's C++ host does is not yet held by
  anything, and is the host binding's to meet first (`ddf-js-survey.md` §4, §7.5, §7.8):
  an `R.item()` of an item the resource lacks falling back to the current item;
  `Item.val` read by the item's type (Int64 and UInt64 as a string, Double and Array a
  TypeError); `.val` of an unknown item throwing in a matchexpr; strings crossing as
  Latin-1. The fallback, the read by type and the matchexpr's ReferenceError are now met
  in the model; Latin-1 is still open. Which branches the 18 hosts reach is not measured: all but 5 scripts give
  more than one outcome across them, which says little of, say, `fc03_state.js`'s two
  `switch`es.
- **The parse is `zcl:attr`, `zcl:cmd`, `ias:zonestatus` and the scripted functions only.**
  `numtostr` and `time` items are skipped. `zcl:cmd` (2026-11-27,
  `ddf-function-scripts.md` step 1) is parsed, read and written as deCONZ v2's
  `parseZclAttribute`, `sendZclCommand` and `writeZclCommand` take it. Every other
  function name is a scripted function's (step 2), its function file's in
  `devices/generic/functions/`: `xiaomi:special`, deCONZ v2's walk on every golden case, and
  `tuya`, parsed, read and written as deCONZ v2's (`unit.function_scripts`, `unit.model`).
  `ias:zonestatus` (2026-11-27, `zcl-server-plan.md` step 4) takes a Zone Status Change
  Notification or ZoneStatus read or reported from its endpoint, as deCONZ v2's
  `parseIasZoneNotificationAndStatus`; its bits the item's mask, alarm1, alarm2, tamper,
  battery or test, else its generic item's, where deCONZ v2 chooses tamper, battery and test
  by the item's name and gives an alarm item without a mask none.
  A group p4 makes has no device membership and the device's model for a name, until
  the REST API gives sub-devices ids and names (M5). deCONZ v2 does not add the membership
  when it reads such a group back by its id either; it adds one only when it makes the
  group, finds it by uniqueid, or the sub-device's `config/group` changes. The
  coordinator hears no group frame, so `config/group` is not taken from what a device
  is heard sending to; deCONZ v2 checks that inside its button events, which come with
  the `zcl:cmd` parse and the button maps. Time items (ISO 8601
  timestamp) are not served: deCONZ v2 formats them by name and in local time, so a script
  reading one gets a TypeError where deCONZ v2 gives a text. `Attr.val` of an octet string,
  of a signed 40-bit value and of the types deCONZ v2's getter does not list is undefined
  here, since it is the deCONZ library's `toString`, which is not on the bench. The
  clock (`new Date()`) reads 0. `R.hasCluster` takes no third argument (the client side).
- **The setter's rules are p4's, not Qt's** (`item-definitions.md` §4): a value deCONZ v2's
  Qt converted (a string into a Bool, a number past an integer's datatype) is refused, a
  number into a String written without an exponent. None of these is set by a DDF's
  script on a real device (§3).
- **DDF matching: what a matchexpr reads comes from the interview, the OTA query or what is
  kept.** Matchexprs are evaluated; the device's zone type is read in its interview, before
  the match (the owner, 2026-11-23, `interview-parity.md`), and its OTA version taken from
  its Query Next Image Request, which is answered with no image; both are kept in
  `dev_resource_items`, `zcl_values` the fallback and a copy for deCONZ v2. A changed OTA
  version matches the device again; nothing else does yet (a bundle, a DDF set over REST),
  and after the interview p4 parses no frame into the device's own items. A restored
  device whose zone type was never kept, one deCONZ v2 kept without its row, is matched with
  0, as in deCONZ v2: only the interview reads it. Bundles (`.ddb`), signatures and `attr/ddf_policy` are not read; the status filter
  is deCONZ v2's default (Gold), not `config.ini`'s `ddf-filter`. A compiled DDF makes
  resources, items, `zcl:attr` and `xiaomi:special` parses and unicast bindings (Model); an item's `values`
  and a sub-device's `meta`, buttons and button events are skipped (180 in the corpus).
- **The core queue carries every indication now**, beside the supervisor's lifecycle
  messages, at 64 slots: a burst of reports could fill it, and a lifecycle message lost
  fails the supervisor. To be sized in each memory configuration (`docs/concepts/memory.md`) as the model grows.
- **Items kept as deCONZ v2 keeps them, with three deviations** (2026-11-23,
  `db-parity.md`): an unchanged item's row time is not written again; at the stop
  every item marked is written, its store delay or not; a string is written as UTF-8
  once. The older `sensors` and `nodes` tables give no item values. The flush at the
  stop is held by no suite; on the bench, two restarts on 2026-11-23 wrote and read back
  the rows as deCONZ v2 keeps them. A device that left for good stays kept, as deCONZ v2 keeps
  the repeater's row.
  A sleepy end device is simulated only in `sim.devices`, the RODRET's profile polling
  its parent (Z7); the model's suites still give it a sleeper's frames and polls
  by hand.
- **Non-ASCII text of an item is kept once encoded, where deCONZ v2 encodes it twice.**
  A script's string reaches deCONZ v2's `setValue` as `QString(QLatin1String(octets))`
  (`DJS_SetItemVal`), which `toUtf8()` then writes to zll.db and the REST API: UTF-8
  read as Latin-1 and encoded again. p4 keeps the script's octets as they are and
  writes them to zll.db so (the owner, 2026-11-23: "strings are supposed to be utf8").
  The DDF match is not touched by it for the ASCII names all of deCONZ v2's corpus has but
  two (IKEA's `WS\ufffdclear` and `WS\ufffdopal`, which date from before deCONZ v2's
  Latin-1 fix and do not match there either).
- **The energy scan has run only in the sim** (scripted levels on the loopback
  radio); not on an RCP yet, here or in phoscon_zbstack.
- **The runtime's arena is sized for the bench**: 2 MiB, its peak 54 % in the bench's runs of
  2026-12-02 with 16 devices. It is sized again for a network of 150 devices
  (`release-plan.md` §1.4), in each memory configuration (`docs/concepts/memory.md`).
- **The bench's defaults.** On this bench `deconz` is never started
  without `--appdata` and `--dev`: its defaults would open deCONZ v2's own
  zll.db in `~/Library/Application Support/dresden-elektronik/deCONZ` and the first
  ConBee found, which is another session's, and form a network on a channel the
  bench does not allow. The suites always pass a directory of their own and
  `--dev=none`.
- **RaspBee I** is not found by the search for an RCP: on its UART it is named by `--dev` and
  `--baudrate`, as the Linux run below.
- **Linux: built and run, 2026-11-25**, on a Raspberry Pi 5 (skynet11, Debian 13,
  aarch64, GCC): every suite green but the web app's (no Node there). What GCC found is
  fixed (a group's uniqueid buffer, four suites), and two things the Pi taught: Linux's
  peak resident size lags its current one, and SQLite's first write on an SD card took
  2.3 s, past the model's old 1 s start deadline. A RaspBee I on its UART at 57600 baud
  (`--dev=/dev/ttyAMA0 --baudrate=57600`) formed a new network on channel 11 / PAN 0x4B1D
  in 70 ms (`--channel=11 --pan=0x4b1d`) and came back from zll.db on it; nothing joined.
  An x86_64 Linux and a RaspBee II are not run yet.
- **Windows**: `pl_win32.c` and `u_threads_ex_win32.c` answer `DC_ERR_UNSUPPORTED`
  or 0. No Windows toolchain is on the bench, so nothing Windows-specific has been
  compiled. Linux, a RaspBee on its UART and a Windows build are to be tested before a
  public release (the owner, 2026-11-25: "I don't expect problems we can't fix easily,
  we'll test this before a public release also windows build").
- **libFuzzer on macOS**: Apple's clang has no libFuzzer runtime, so
  `DECONZ_FUZZ=ON` needs Linux or Homebrew's llvm. The replay driver runs every
  target in the meantime.
- **Fuzz corpora**: none kept yet.
- **A failure not reproduced, again**: `integration.zigbee_actor` failed once more on
  2026-11-23 with all suites at `-j6`, after the zigbee actor's order was put right that
  day (`docs/internal/plan.md` §5.5): that race was real but not the only cause. Its output was
  lost to the rerun; it passed alone 5 times and in 3 full runs after. Suites are run
  with `--output-on-failure` now, so the next failure keeps its output.
- **Polling**: the timer thread wakes every 10 ms and the network's every 5 ms, since
  a queue cannot be waited on with a timeout (§3, R1).
- **SIGINT in the background**: a shell that starts the process in the background
  non-interactively sets SIGINT to ignored, and the process keeps it so; SIGTERM
  stops it there.

## 3. Open needs

How each is to be met: a u_* library by an `_ex` module here first, a feature branch the
last resort (coding rules §1); the actor service on its branch `feature/deconz-p4` of
`actor_model`, local and unpushed, meant for upstream; phoscon_zbstack by asking
it (`docs/internal/plan.md` §1).

| # | Library | Need | Route | Until then |
| --- | --- | --- | --- | --- |
| R1 | actor service | waiting on a queue with a timeout, `AM_WaitMessageQueue` with a limit | the branch: its queue and semaphore are private to `am_service.c`, so no `_ex` module reaches them | the timer and network threads poll their queues (§2) |
| R2 | u_threads | naming the calling thread | **done**: `U_thread_set_name_self` in `src/platform/u_threads_ex.h` | |
| R3 | u_threads | an opaque handle in `u_threads.h` instead of `pthread_t` and friends | a branch of u_threads, the header being the library's | the platform types reach every module that includes it (`coding-rules.md` §1 deviation) |
| R4 | actor service | an application hook for `AM_ErrorHandler`, which `am_service.c` defines and leaves empty | the branch | a full queue or an unknown destination is seen only as `send_message` returning 0, counted in `RtStats.sendsFailed` |
| R5 | actor service | a response timeout per request (`AM_DEFAULT_RESPONSE_TIMEOUT`, 400 ms at build time) | the branch | slow operations are notifications with the timer as deadline |
| R6 | actor service | its repository | **done**: `git.sr.ht/~cryo/actor_model` | |
| R7 | actor service | `AM_SERVICE_VERSION_*` in a header rather than from its CMake | the branch | the tree's CMake defines them (0.11.9) |
| R8 | actor service | `send_message` saying whether a message was queued (upstream answers 1 for a full queue too) | **on the branch** (3f77db8, prototype 2's fix, with a test in d013a10); not upstream yet | |
| R9 | u_bstream | a stream over const octets, as a received frame is (`U_bstream_init` takes `void *`) | **done**: `U_bstream_init_read` in `src/base/u_bstream_ex.h` | |
| R10 | u_sstream | a stream over const text; a char and a slice put; hex of an integer in a width and a case; unsigned 64-bit numbers in base 2 to 16; deCONZ v2's own `U_sstream_put_mac_address` and `U_sstream_get_hex_byte`, under its names and contracts | **done**: `src/base/u_sstream_ex.h` | |
| R11 | u_base64 | its decode reading past its table for an octet 0xff (`b64_decode` has 255 entries, indexed with `& 0xff`), and writing its terminator before it checks an `outlen` of 0; both found under the sanitizers, 2026-11-18 ; also a refused decode leaving the octets it had decoded | **done** in u_base64 8442b4d (the owner's, 2026-11-18), pinned; this tree's guard retired | `unit.base`, `fuzz.u_base64_ex` |
| Z1 | phoscon_zbstack | its sanitizers off when it is embedded | **done** in 0b3703e (`ZB_SANITIZE`) | |
| Z2 | phoscon_zbstack | an energy-detection scan before formation, levels per channel to the application | **done** in dd5bb34 (`Zb_StackEnergyScan`, D-298 there: the peak in dBm, a flag for unmeasured channels) | |
| Z3 | phoscon_zbstack | a sleepy end device, as the specification defines one: macRxOnWhenIdle 0, capability bit 3 clear, polling its parent with MAC Data Requests | asked of it; the owner wants it (2026-11-15); planned (phoscon_zbstack's `tmp/2026-11-15-sleepy-end-device-plan.md`: medium, about 1 000 lines and as many of tests, no firmware change for the base case); the owner's go 2026-11-16; **done** in d802f86 (pinned): `Zb_StackConfig.sleepy`, `pollIntervalMs` (0: 7.5 s), `hearsWhileAsleep` (frames between polls kept, for debugging; discarded by default), `Zb_StackPoll`; 250 ms polls while attaching; every end device's capability octet now follows R23.1 2.3.2.3.7 (0x84 sleepy, 0x8c receiver on). The Ack's Frame Pending bit is measured only on the AT86RF233 (ConBee II): on a ConBee III or XIAO C6 run with `hearsWhileAsleep` until the stack's bench run measures it. On air (2026-11-16): a sleepy child on a XIAO C6, with `hearsWhileAsleep`, joined p4 on a ConBee II, and p4 interviewed it through its 2 s polls in 817 ms | p4's simulated devices are not sleepy yet, and a restored sleeper must be given the same config, as `Zb_State` does not keep it |
| Z5 | phoscon_zbstack | a device restored from `Zb_State` resolving its bindings' IEEE destinations at once: it keeps `trustCenterIeee` but not its address map, so a report bound to the coordinator is confirmed with APS status NO_SHORT_ADDRESS (0xa9) and never sent, until a later frame teaches the map the coordinator's pair | asked of it on 2026-11-16, with the sim's reproduction (`sim.model`); **done** in d026794 (pinned): a restore maps the pairs the state names, the trust centre at 0x0000, an end device's parent, each child; the map itself is still not kept (3.6.9 does not list it), other destinations learnt from traffic | |
| Z4 | phoscon_zbstack | a joiner's own Request-Key and Verify-Key, the trust-centre link key update Zigbee 3.0 asks of a joining device (R23.1 4.7.3.8) | **done** in 831a05f (pinned since, now d802f86): a joiner asks by default, `keepJoinedLinkKey` makes an older device; `sim.devices` holds both against p4's coordinator | |
| Z7 | phoscon_zbstack | a parent telling its application that a child polled it: the MAC Data Request command (IEEE 802.15.4, Table 7-11's 0x04, which extracts an indirect transaction, 10.22.3) is how a sleeper says it is awake, which deCONZ v2 takes as an awake event (`handleMacDataRequest`); `ZB_EVENT_POLLED` is an end device's own poll only | **done** in f3cc472, v0.7.0 (`ZB_EVENT_CHILD_POLL`, D-303 there): one event per Data Request from an end-device child, its NWK address, its IEEE when known, whether a frame was held for it; asked 2026-11-17, pinned the same day | the model takes each as an awake (`Device_OnPolled`); `sim.devices` sleeper polls |
| Z6 | phoscon_zbstack | its rename of "stick" to "RCP" in the public API (D-302 there): `ZB_EVENT_RCP_LOST` and `_BACK` (values 6 and 7 as before), `Zb_Stack.rcp`, the `rcp*` counters; no aliases, no change in behaviour or layout | **done**: pinned at b8d8f23, whose sources differ from d026794's by the rename alone; `src/zigbee/zigbee.c` takes the events' new names | |
| Z8 | phoscon_zbstack, and p4 | a device that was reset joining again without anyone editing the saved state: the stack sends the network key under the link key it kept from the device's earlier join (`Aps_TransportKeyRequest`, by `Security_FindKeyPairByIeee`), which a reset device no longer has, so it never gets the network key (seen 2026-11-24 with a zb_mesh end device, `ZB_ERR_NOT_FOUND`; the LEDVANCE plug taken for reset that night was not, but unpowered); and its frame counter starts from 0 again under the window kept for it, so its frames would be dropped as replays. The stack leaves it to the application (its D-299: the global key only where no pair is kept): `Zb_CoreForgetLinkKey(core, ieee)` before the device joins again (phoscon_zbstack's `docs/guide.md`, beside `Zb_CoreRemove`), so the fix is p4's: when it forgets a device's pair and window without a person doing it by hand is open; the stack doing it itself would reopen D-299, its user's to decide. The owner, 2026-11-24: "also record that we need a automatic solution for that later on, since users would face this as well" | answered by the phoscon_zbstack project the same day: p4's, through `Zb_CoreForgetLinkKey`. Built 2026-11-27 (`delete-plan.md`): `DELETE /devices/<uniqueid>` and the web app's Delete forget the device's link key, a device the network alone knows too. Its NWK frame counter window: a new join through the coordinator clears it (the stack's D-219); one through a router waits for `Zb_CoreForgetDevice`, which phoscon_zbstack proposes to its owner | on the bench, with the owner's yes: p4 stopped, the device's `net_keypair` and `net_window` rows deleted by its IEEE, a copy kept beside zll.db |
| Z9 | phoscon_zbstack | an accessor of the stack's radio, as `Zb_StackCore` is of its core: p4 reads the firmware's `NCP_VERSION` text through `RcpRadio_VersionText(&stack.rcp, …)`, a member of `Zb_Stack` | asked of it | the member read directly, in `zigbee.c` alone |
| Z10 | phoscon_zbstack | a ceiling the application sets on each outgoing frame counter, or a restore bank the application names, either of which would replace p4's own jump: on the bench (2026-12-02) zll.db was held by another program for 43 minutes, no save of the network was written, and a restart moved the counter on by `ZB_STATE_COUNTER_BANK` (256) alone, thousands short of the last frame sent, so devices dropped the coordinator's frames as replays for some 15 minutes. p4 moves every kept network key's counter on by 8192 at each start before the stack's bank (`ZigbeeSave_Jump`), which covers an outage of failing saves up to some 8000 frames, about two hours at the 65 frames a minute of that one; past it p4 logs "network 0's frame counter passed what a restart comes back to" | a nicety, not to be asked now: the owner, 2026-12-02, "I'd prefer to not touch zbstack for this" | p4's jump |
| Z11 | phoscon_zbstack | a frame for a sleepy child secured when it is taken from the queue for the child's poll, not when it is queued: `Nwk_TxIssueAttempt` protects it before `Mac_IndirectRequest`, so a frame the parent sends meanwhile with a higher NWK frame counter, such as a broadcast relayed, makes the held one a replay the child drops. In `sim.devices` (2026-12-03), once a permit broadcast moved the timing, the sleepy RODRET dropped the trust centre's two answers (`rxFrameCounterRejects` 2) and its key exchange ran again 1.3 s later | to be asked of it | a sleeper that drops a held frame asks again, as the RODRET's key exchange did; `Sim_InitAir` restarts the suites' entropy, so a case's timing no longer depends on the cases before it |
