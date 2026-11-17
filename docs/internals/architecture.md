# Architecture

What the tree is made of, how its parts talk and in which order they start and
stop. The plan behind it is `docs/plan.md` (§3 for the actor layout, §5 for the
milestones). **After reading** you know where something happens and where a new
part goes. The same in one picture, without the detail: `docs/module-map.html`.

## 1. Layers

Each layer is one CMake library and links only the layers below it; the source
audit fails on an include that goes upwards.

| Layer | Library | Holds |
| --- | --- | --- |
| app | `deconz_app` | the supervisor (`sup.c`, its pure state machine; `supervisor.c`, its actor), the options (`args.c`) and what they and their defaults settle (`app_setup.c`), and `main.c` in the executable |
| model | `deconz_model` | the devices and what they are (`model.c`, turned by its caller like `Net`), each one's interview (`interview.c`, a pure state machine), its DDF's bindings and reporting in rounds (`model_bind.c`, a pure state machine), what is kept of it between runs in legacy's tables (`model_keep.c`, run on the store's thread), the groups its `config/group` names (`model_group.c`, pure), legacy's uniqueids (`model_uid.c`), the device profile and Cluster Library codecs they ask and read with (`model_zdp.c`, `model_zcl.c`), a device's resource items as legacy reads and sets them (`model_item.c`), its frames through the items' parse functions and their scripts (`model_parse.c`), and its actor (`model_actor.c`), network 0's client |
| js | `deconz_js` | the DDF JavaScript (D26): its tokens (`js_lex.c`), its tree (`js_parse.c`), its values and conversions (`js_value.c`), its run (`js_run.c`) and its built-ins and host objects (`js_native.c`), all pure; the host answers for Item, Attr, R and ZclFrame through `JsHost` |
| ddf | `deconz_ddf` | the DDFs: each one's identity and the match of a device to it (`ddf_index.c`, pure), each one compiled with the generic items merged in, into an arena (`ddf_compile.c`, pure), JSON read with CJ (`ddf_json.c`, `cj_ex.h` its `_ex` module), and the scan of a directory tree through the platform's file calls (`ddf_scan.c`) |
| net | `deconz_net` | a network (`net.c`) on phoscon_zbstack, its request table (`net_flow.c`), its messages (`net_msg.c`), its tables (`net_state_db.c`), its save policy (`net_save.c`) and keeper (`net_keeper.c`), and its actor (`net_actor.c`) |
| store | `deconz_store` | the database seam (`sql.c`, the only file that sees SQLite) and the store actor (`store.c`) |
| runtime | `deconz_runtime` | the actor runtime (`rt.c`), the id registry (`rt_ids.h`), the timer actor (`timer.c`) and its table (`timer_table.c`), the lifecycle protocol every component speaks (`lifecycle.h`) |
| tls | `deconz_tls` | TLS behind one interface over memory buffers, no socket of its own (`tls.h`; G12, D35, D36): OpenSSL 4 or 3 opened at run time, its functions looked up by name (`tls_openssl.c`); a server's context and sessions, a client's that check the server's certificate and host name, self-signed certificates as legacy makes them |
| log | `deconz_log` | the process log and its ring |
| platform | `deconz_platform` | `pl.h`: time, the console, stop signals, files, the C library's numbers (`pl_math.c`) and paths joined (`pl_path.c`), both on every platform; `pl_posix.c`, `pl_win32.c` (a stub); `pl_net.h`: non-blocking TCP sockets, numeric addresses and one poll over many sockets (D35), `pl_net_posix.c`, `pl_net_win32.c` (a stub) |
| base | `deconz_base` | `DcStatus`, the byte primitives, the arena, text as views and counted fields (`dc_str.h`, D30), the atom table over the caller's storage, its lock the owner's (`dc_atom.h`, D31), the additions to u_bstream and u_sstream (`u_bstream_ex.h`, `u_sstream_ex.h`, D30) |
| vendor | `u_bstream`, `u_sstream`, `u_threads`, `am_service`, `cj` | the owner's libraries, pinned (`vendor/MANIFEST`) |

Later layers go between model and app as they come (`docs/plan.md` §5.1): the
http actor a library of its own, linked by app. The model uses only `net_types.h`
of the net layer's headers, so no type of the Zigbee stack reaches it.

The net layer splits in two, as every actor with real work does: `Net` (`net.h`) is
the network, turned by its caller with the time and reporting through a sink, with
no actor, thread or clock; `net_actor.c` turns it on its thread and translates
messages. A simulation turns the same `Net` beside simulated devices on one thread
(`test/sim/`).

## 2. Actors and messages

The actor service (`vendor/actor_model`) delivers messages between actors. Each
actor belongs to one message queue, and each queue is served by one thread.
Every id is in `src/runtime/rt_ids.h`.

| Thread | Queue | Actors |
| --- | --- | --- |
| main | none | the process (`RT_ACTOR_PROCESS`): sends, never receives; waits for signals |
| core | `RT_QUEUE_CORE` | the supervisor and the model, which arms one timer for its next deadline |
| timer | `RT_QUEUE_TIMER` | the timer actor |
| net0 | `RT_QUEUE_NET0` | network 0's actor, which also turns its `Net` every 5 ms |
| store | `RT_QUEUE_STORE` | the store actor, the only owner of the database connection |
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
- **Memory**: `AM_Alloc` is an arena of `RT_MEMORY_BYTES` (`rt.c`). The service
  allocates each queue once (`capacity × 4096` bytes) and its message pool up to
  the most messages being built at once, then recycles them; `Rt_Shutdown`
  releases it all. `RtStats` counts what did not fit and what was not delivered,
  and `main.c` logs it at exit.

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

- **The store knows no table.** An actor lends it a job (`StoreJob`: a function and
  its context) with `Store_Submit`; the job runs on the store's thread against the
  connection, and `STORE_M_JOB_DONE` answers it. Until then the requester does not
  touch what it lent.
- **Batches**: the jobs that arrive together run in one transaction, each in a
  savepoint, so one that fails takes back only its own writes; the answers go out
  after the commit, so DC_OK means written.
- **Order**: the store is the supervisor's first component. It opens before any
  actor asks it, and every job queued before its stop runs before it closes.
- **A network** is kept in prototype 3's tables (`net_state_db.c`). Its keeper
  (`net_keeper.c`) loads it at the start, saves it as `net_save.c` decides (a change
  of identity at once, counters within a quarter of the stack's bank, anything else
  within 10 minutes) and once more before the stop.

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
