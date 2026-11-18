# The web app: a live overview, first

The owner, 2026-11-18: "lets also plan a minimal webapp which is served via our http
server. it should also have a good architecture build with vanilla javascript and has
the design from ../phoscon_designsys/ initially we only need to see the stats from
deconz like memory usage for the various arenas, devices, by default it should be
served on port 3700. we'll extend the webapp later on for actual users for now it's
just for me to have a real time overview." And: "the webapp should be reachable by
listening on 0.0.0.0 I'll be looking at it from another pc".

So: one page, read only, for the owner, that shows what p4 holds and uses while it
runs, from the http actor of `http-plan.md` on a port of its own. It is the start of
the web app that `http-plan.md` §8 left for later, not Phoscon's: the REST API on the
HTTP port stays legacy's, and this page uses none of it. What is still open is in §9.

## 1. What it shows

Every value from a counter p4 already keeps, or one added for the page; nothing is
estimated or animated (the design system's "progress driven by real data only").

| Card | What | From |
| --- | --- | --- |
| Status | the version, the uptime, the network (up, channel, PAN), the process's resident memory and its peak | the supervisor, `Net`, the platform (new: `Pl_ProcessMemory`) |
| Memory | each fixed region: its size, used and peak, and the allocations it refused | the table below |
| Counters | each layer's counters as they stand | `NetStats`, `ModelStats`, `StoreStats`, `RtStats`, the stack's `Mac_Counters` |
| Devices | each device: IEEE, short address, manufacturer and model, its DDF, its interview's state, last heard, its items' count | the model's table |

The regions, each with its owner and the constant that sizes it:

| Region | Thread | Size | Kept today |
| --- | --- | --- | --- |
| the runtime's messages and allocations | any (the service's lock) | `RT_MEMORY_BYTES`, 1 MiB | used, peak, refused (`RtStats`) |
| the DDFs and their scripts | filled before any actor runs, read only after | `MAIN_DDF_ARENA_BYTES`, 32 MiB | used, peak, refused (`Arena`) |
| a DDF script's scratch | core | `MODEL_SCRATCH_BYTES`, 64 KiB | used, peak, refused (`Arena`) |
| devices, sub-devices, items, learnt addresses | core | `MODEL_DEVICE_MAX` 64, `MODEL_RESOURCE_MAX` 256, `MODEL_ITEM_MAX` 2048, `MODEL_LEARNED_MAX` 128 | used; peak new |
| the atom table | its lock | `DcAtoms` pool and slots | `DcAtomStats` |
| SQLite's heap | store | 8 MiB | used, peak (`SqlStats`) |
| the stack's layers | net0 | `sizeof(Zb_Layers)`, 74 480 bytes | fixed: size only |
| the http actor's connections and body slots | io | 64 connections, 32 × 16 KiB and 4 × 1 MiB (`http-plan.md` §2) | new, with the actor |

## 2. Collecting across threads

The counters live on five threads, and an `Arena`'s `used` is a plain field: a read
from another thread is a data race, which the thread sanitizer build refuses. So no
one reads another actor's state. A **stats actor** on the core queue asks, and each
owner answers with a copy:

```
 stats actor (core)                       each owner: model, net0, store, the runtime,
   every 1 s, only while a page            the http actor; the supervisor for the status
   is open, or for one GET   ── STATS_M_ASK ──►
                             ◄─ STATS_M_REPORT ── a fixed record by value: up to 16
   the devices by function call,              regions {name, size, used, peak, refused}
   as the rest actor reads them               and 32 counters {name, value}
   JSON once, to the http actor  ── HTTP_M_EVENT ──► every subscribed WebSocket
```

- A record is a value: names are static strings, no pointer into the owner's state.
  It is copied once into the message and nowhere else.
- Asked only while someone watches: with no page open, the cost is nothing. The tick
  is one timer of the timer actor.
- An owner that has not answered by the next tick is shown as **not answered** for
  that source, with its last values greyed; the page never waits on a slow thread.
- The stats actor is on core beside the model, as the rest actor is, so the device list
  is read on the thread that owns it, with no copy and no snapshot.
- The model's device table changing (a device added, interviewed, its DDF matched) is
  an event from its sink, as for the rest actor. The devices go out when they change,
  at most once a second, and to each page as it connects; the stats go every second.

Library and layer: `deconz_webapp`, a layer above model beside rest, holding the stats
actor and the routes of port 3700; it knows the http actor's message header, the http
actor knows no route of it. The records and their JSON are pure (`stats.c`), the actor
thin (`stats_actor.c`), as the coding rules ask.

## 3. On the wire

A listener of its own in the http actor, port 3700, plain HTTP, the same pipeline as
the HTTP port (`http-plan.md` §3), with its own routes:

| Route | What |
| --- | --- |
| `GET /`, `GET /<file>` | the page's files, embedded in the program (§4) |
| `GET /stats` | one snapshot as JSON: status, regions, counters, devices |
| `GET /stats` with `Upgrade: websocket` | the same as frames, live |

A frame is one JSON object, its kind first among keys as the writer orders them:

```
{"kind":"stats","regions":[{"name":"runtime","peak":943936,"refused":0,"size":1048576,
  "source":"runtime","used":412160}, ...],"counters":[...],"status":{...},"t":12345}
{"kind":"devices","devices":[{"ddf":"...","ieee":"0x00158d00010ffd66","items":7,
  "lastheard":12001,"manufacturer":"LUMI","model":"lumi.weather","nwk":"0x9ce6",
  "state":"done"}, ...],"t":12345}
```

`t` is milliseconds since p4 started, the clock the log uses, so a frame and a log line
can be put side by side. A key, a network key or a link key is never in any of it;
the source audit learns to refuse those field names in `src/webapp/`.

## 4. The files

- **Embedded at build time**: a CMake script turns `webapp/` into a C table of
  `{path, type, octets, length, etag}`, the ETag the file's SHA-1, computed by CMake.
  The program needs no directory at run time, the io thread reads no file, and the
  page is always the program's own. Answered with `Cache-Control: no-cache` and the
  ETag, so a reload is a 304 until the program changes.
- **Content types** by extension: `.html`, `.css`, `.js` as `text/javascript`
  (modules need it), `.svg`, `.json`. Anything else is not embedded: the script refuses.
- **The design system** is vendored unedited as `vendor/phoscon_designsys/`
  (`tokens.css`, `base.css`, `components.css`, `phoscon.js`) and embedded under
  `/ds/`. Its README says single-file apps inline them; this page is served, so it
  links them instead, which caches them and keeps the vendored files as they are.
  What the page adds is in its own `webapp/css/app.css`, naming only the system's
  roles and tokens. The design system's session (2026-11-18): nothing in the four
  assumes it is inlined (no `@import`, no relative `url()`); the stylesheets load in
  that order, then the page's own; `print.css`, `figure.css` and `spec.css` are not
  needed. It has no repository, tag or licence yet, and is a draft still changing, so
  it is pinned by each file's SHA-256 and the date, and re-pinned as the page needs.

## 5. The page

Vanilla JavaScript, ES modules as browsers load them: no framework, no npm, no
bundler, no build step, nothing from another host. One shell, small modules, one
direction of data:

```
webapp/
  index.html        the shell: titlebar and four cards, the stylesheets, one module
  css/app.css       the page's layout, in the system's tokens
  js/main.js        wiring: live → state → views
  js/live.js        the WebSocket: connect, reconnect (1, 2, 5 s), stale after 3 s
                    without a frame; the one source of data
  js/state.js       pure: a frame in, the state out; derives what views show
  js/format.js      pure: digits grouped with a space, bytes as KiB and MiB, durations
  js/dom.js         h(tag, attrs, children): elements and textContent, never innerHTML
  js/views/status.js, memory.js, counters.js, devices.js
                    each create(root) → {update(state)}, changing only what changed
  test/*.test.js    state.js and format.js under node --test
```

- **`phoscon.js` is a classic script**, not a module: a plain `<script src>` in the
  head, without `defer`, so the theme is set before the first paint. It binds the theme
  buttons and builds `.matrix` elements once, at `DOMContentLoaded`: the shell holds the
  theme buttons, and what the views add later calls `Phoscon.buildMatrix(el)` itself.
  The theme choice is kept per origin, so port 3700 keeps its own. It needs no inline
  script and no `eval`, so the page is served with a strict `Content-Security-Policy`
  (`default-src 'self'`; `connect-src 'self'` takes the same port's `ws:`).
- **Pure where it can be**: `state.js` and `format.js` know no DOM and no socket, so
  they are tested as the C is.
- **No markup from data**: a device's model or manufacturer comes from the device, so
  it is only ever set as text.
- **The design system's parts**: the titlebar with the version and a lamp (`live`,
  `stale` with its word, never colour alone); a card each; in Status one readout, the
  resident memory; in Memory a meter per region (used, peak marked, the size its
  scale) with its numbers in mono; Counters as a strip per source; Devices as a ruled
  table that stacks at 375 px. The 980 px chassis, as the system gives docs, since a
  device table does not fit 780. Light and dark by the system's switch. Amber only for
  a region near its size or one that refused, the place to look.

## 6. Options

| Option | Default | What |
| --- | --- | --- |
| `--webapp-port` | 3700 | the page's port; 0 turns it off |
| `--webapp-listen` | every interface, IPv4 and IPv6 | the address it listens on, as `--http-listen` for the HTTP port |

A port that cannot be bound is logged and the page is off; p4 runs on. `--http-root`
stays legacy's, accepted and unused (`http-plan.md` §3). `architecture.md` §7 gets
both rows when they land.

## 7. Tests

- **unit**: a stats record and its JSON (`stats.c`), key order and every field; the
  embedded table (types, ETags, a refused extension); the routes of port 3700 on the
  pure connection machine (`http-plan.md` step 3): a file, a 304, a 404, a HEAD.
- **integration**: the http actor and the stats actor on loopback at a port the system
  picks: the page and a module fetched, `GET /stats` parsed by CJ, a WebSocket that has
  a stats frame within 1.5 s and a devices frame on connect; no answer from one owner
  shown as such.
- **webapp**: `node --test webapp/test/` (Node 26 on the bench), a suite of its own,
  skipped where no Node is found.
- **audit**: the source audit reads `webapp/js/` too: no `innerHTML`, no `eval`, no URL
  of another host.
- **the bench**: the page in a browser on the running coordinator, light, dark and at
  375 px, as the design system's own `tools/shoot.sh` renders its pages.

## 8. Steps

Each ends green in the three builds.

1. stats, pure: the record, each owner's report filled on its own thread (model, net,
   store, runtime), `Pl_ProcessMemory`, the JSON. Needs no http: it can come now, and the
   same records then replace the lines each layer logs at the stop.
2. the stats actor and its tick, the reports collected, a source that does not answer;
   STATS_M_ASK and STATS_M_REPORT in the module map.
3. after `http-plan.md` step 4: the embedded files, the listener on 3700, `GET /`,
   `GET /stats`; the page with polling first.
4. after `http-plan.md` step 6: the WebSocket, frames pushed, the page live.
5. the bench: the coordinator's page in a browser, the shots.

## 9. For the owner

- **Who can reach it: answered.** "the webapp should be reachable by listening on
  0.0.0.0 I'll be looking at it from another pc" (2026-11-18): every interface by
  default, IPv6 beside IPv4 as for the HTTP port (§6). Without a login, so anyone on
  the LAN sees the devices and the memory, read only; nothing secret is in it (§3). A
  login, with a REST API key, comes with the users' app.
- **The design system's licence**, and whether it becomes a repository with tags: the
  owner's; the design system's session has passed both on (2026-11-18). The pin by
  hashes (§4) does not wait for it.
