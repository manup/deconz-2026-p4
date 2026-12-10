# The REST API and WebSocket: their foundation

2026-11-18. Written for the owner to decide on, as `ddf-js-survey.md` was, and decided
the same day: §8 holds the owner's answers. **After reading** you know what
deCONZ v2 does on the wire, the shape of M5's http actor and REST layer, how HTTPS
and a reverse proxy fit it, and the steps.

deCONZ v2 is deCONZ `d35ca41` and de_web `ebb7216` (2026-11-14), paths below relative to
`deconz/src`. What was read is marked with its file and line; the five claims the
design rests on were read twice (§1, ✓).

## 1. What deCONZ v2 does

| Subject | deCONZ v2 | |
| --- | --- | --- |
| HTTP | a Qt `QTcpServer` (`zm_http_server.h:37`), port `--http-port` or `config.ini`'s `http/port`, compiled default 8080 (80 on Windows), the systemd units pass 80; a port that fails tries 80, 8080, 8090, 9042; bound to `--http-listen`, default `0.0.0.0`, IPv4 only | |
| HTTPS | a port of its own, `--https-port` (443), `--https-cert`, `--https-key`, else `<appdata>/cert.pem` and `key.pem`, made self-signed when missing (RSA 4096, CN=localhost); libssl opened at run time; served by a thread of its own that **relays every TLS client in plain text to `127.0.0.1:<httpPort>`** (`zm_http_server.cpp:212`); its bind ignores the address (`n_tcp_unix.c:130`) | ✓ |
| WebSocket | `QWebSocketServer`, non-secure; `--ws-port`, **default 0: the upgrade is taken on the HTTP port**, any path, no auth, no Origin check; `wss` only through the relay; incoming messages ignored; every event to every client; no server ping | |
| `websocketport` | the ws port, or **the HTTP port when it is 0** (`rest_configuration.cpp:1128`); `websocketport_wss` the HTTPS port | ✓ |
| Phoscon's socket | `ws://` or `wss://` by the page's scheme, then `host + ":" + websocketport`, no path; **`websocketport_wss` is not read** (`build-p3/pwa/js/websocket.js`, a build) | ✓ |
| Requests | the head found by peeking for CRLFCRLF in 8 KB; a head of 2048 octets or more 431, a URL over 160 characters 414, more than 10 path parts 431; methods GET PUT POST DELETE PATCH OPTIONS HEAD; **`HttpHead` and `HttpOptions` are both 6** (`lib/deconz/qhttprequest_compat.h:41`), so a HEAD gets the CORS preflight answer; no chunked body, no `Expect`; the body is everything buffered (`de_web_plugin.cpp:15715`), **so a pipelined request is swallowed into the one before** | ✓ |
| Answers | `HTTP/1.1`, `Access-Control-Allow-Origin: *`, `Content-Type: application/json; charset=utf-8`, `Content-Length`, an `ETag` of an MD5; kept alive, 10 s idle; a malformed request a bare status line and a close; OPTIONS for any path: 200, CORS headers, `Gateway-Name`, `Gateway-Uuid` | |
| JSON | `Json::serialize` of a `QVariantMap` (`json.cpp:117`): **keys in QMap order, sorted**; errors `[{"error":{"type","address","description"}}]` | |
| Routes | `/api…` split on `/`, the key `path[1]`; unauthenticated: `POST /api`, `GET /api/challenge`, `GET /api/config`, `GET /api/<any>/config`; `/description.xml`; anything else a static file of the web app (`--http-root`), whose `.js` and `.html` get a session hash written in, which Phoscon needs | |
| Authorisation | the peer address only, `peerAddress()` (`authorisation.cpp:134`): **127.0.0.1 is `ApiAuthLocal`**; a key made with the link button, or from 127.0.0.1 with a `Host` of localhost and `--allow-local` (default on), or HTTP Basic (`delight:delight` by default), or an HMAC over a challenge | ✓ |
| Proxies | no `Forwarded` or `X-Forwarded-*`; `Host` read only when a key is made; addresses in `/config` and `description.xml` from the interfaces or the socket a client reached, never the request's `Host` | |
| Limits | none on connections, bodies or clients; the idle timer restarts on every read, so a trickling client is never cut off | |

What follows from it:

- **Every HTTPS client is local to deCONZ v2**, as is every client behind a proxy on the
  same host: both reach the REST code from 127.0.0.1, and with nginx's default upstream
  `Host` (`127.0.0.1:8080`) a key can be made without the link button.
- **Behind a TLS proxy on 443, Phoscon opens `wss://host:<websocketport>`**, the HTTP
  port, which the proxy does not serve: `/config` has to say 443 to that client.
- The upgrade on the HTTP port, deCONZ v2's default, is what lets one proxied port carry
  both. It stays the default.
- `GET /<anything ending in>deCONZ.tar.gz` serves the data directory's backup without
  authorisation (`zm_http_client.cpp:722`). p4 serves it behind authorisation (§8).

## 2. The shape

```
 thread io (new)                               thread core
  http actor                                    model actor        rest actor (new)
   listeners, connections, TLS sessions,         devices, items     routes, auth, JSON,
   HTTP/1.1, WebSocket frames, the proxy  ──►    (unchanged)  ◄──── calls the model's
   rule, static files later              REST_M_REQUEST            functions: same thread
        ▲  │  lent body slot                                        events from the model's
        │  └──────────────────────────────────── REST_M_ANSWER ◄── sink, as JSON
        └─────────────────────────────── HTTP_M_EVENT (text, or a slot) ─┘
```

- **Two libraries, two layers above model** (`architecture.md` §1, rows of the audit's
  table): `deconz_http`, the transport, which knows no resource; `deconz_rest`, the API,
  which uses model and http's message header, and which model does not know. Events
  leave the model as they do now, through the sink its actor gives it (`ModelSink.event`);
  the model actor sends each one the rest layer needs as a message to the actor that
  subscribed at its start (an id, not a header), so nothing in model includes upwards.
- **The rest actor lives on the core queue beside the model**, so a GET reads the
  model's tables by function call, on the thread that owns them, with no copy and no
  snapshot (A2, A6). That is this plan's answer to Q16: one message in, one out, and
  the cost of a request is the JSON. A published read-only snapshot is not needed
  unless a measurement says so.
- **A resource is a module and a row** (the owner, 2026-11-23, of the review's route
  table: "lets get 1. and 4. first right"). The rest actor checks the key, gives the
  call the store's room, sends what was written and answers 503 or 500 when it does not
  fit or fails. Each resource under `/api/<key>/` is a row of its table, its name and its
  module: `rest_devices_api.c` for `/devices`. The module parses the paths after its
  name (`RestDevices_Route`, pure) and answers in JSON, with deCONZ v2's errors from
  `rest_api.h`. A path it has not, or a method it has not, it hands back, and the actor
  answers deCONZ v2's "not available". A deCONZ v2 resource to come is one module and one row.
- **A request is a notification, not an AM request**: the service answers requests
  itself after 400 ms (R5), and a full GET of a large network, or a write the model
  waits on the network for, may take longer. The http actor arms its own deadline per
  request (a 504 when it fires, counted), as the lifecycle protocol does.
- **Bodies are lent, never copied into messages** (4096 octets at most): the http actor
  owns a pool of body slots; a request message names the slot it lends, the rest actor
  writes the answer's JSON into it and gives it back with the answer, as `Store_Submit`
  lends a job. Two size classes, named constants: 32 slots of 16 KiB and 4 of 1 MiB,
  4.5 MiB in all, within the memory budget (`docs/concepts/memory.md`). An answer that does not fit its
  small slot is retried once in a large one; one that fits neither, or finds none free,
  is a 503 with deCONZ v2's error JSON, logged and counted. Never cut.
- **The io thread polls**: `Pl_Poll` over the sockets with a 5 ms timeout, then drains
  its queue, as net0 turns every 5 ms; 5 ms is then the worst added latency of a
  WebSocket event and the idle cost a wake-up each 5 ms. R1 on the actor service's
  branch (a queue wait with a limit, or a wake-up the poll sees) is what removes it.
- **JSON is written by a writer of our own on `U_SStream`** (`coding-rules.md` §8), as CJ only parses. Objects are written in deCONZ v2's key order, sorted as a QMap sorts its
  `QString` keys, so the compat suite compares bodies octet for octet; the writer
  refuses a key out of order in the suites. Numbers as `Json::serialize` writes them
  (to be read before step 7: its double format).

Memory (G11), all static, sized by named constants:

| What | Size |
| --- | --- |
| connections | 64, of them at most 16 TLS (the bound on OpenSSL's heap, `architecture.md` §6); each a 16 KiB input buffer and a 16 KiB output ring |
| body slots | 32 × 16 KiB, 4 × 1 MiB |
| a request head | 8 KiB, at most 64 header lines: the 2048 octets of deCONZ v2 are short behind a proxy that adds its own |
| a request body | 64 KiB (a REST body); uploads later, streamed |
| WebSocket | an event that must arrive 16 KiB at most, copied to each client's 16 KiB queue; one that replaces the last sent from its slot, at most 4 slots the events' |

About 7 MiB in all (2 MiB of connections, 4.5 MiB of slots), besides OpenSSL's own heap.

## 3. One pipeline for HTTP, HTTPS and WebSocket

- **Listeners**, each an address, a port and whether it is TLS: the HTTP port, the
  HTTPS port, and the ws port when `--ws-port` names one. Every one takes the WebSocket
  upgrade. deCONZ v2's options and their defaults are kept (`architecture.md` §7): `--http-port`,
  `--http-listen`, `--https-port`, `--https-cert`, `--https-key`, `--ws-port`,
  `--allow-local`; the HTTP port's fallbacks as deCONZ v2's. `--http-root` names the web
  app's directory, p4's own by default, the user's by the option (`webapp-plan.md` §4). Without `--http-listen`, each port listens on IPv4 and IPv6 (§8).
- **TLS terminates in the http actor**, on the same connection as the plain one, with
  `tls.h` between the socket and the parser (`architecture.md` §6). No relay: an HTTPS client keeps
  its own address, and `wss://` on the HTTPS port works directly. No OpenSSL, no HTTPS,
  logged, as `architecture.md` §6 says; deCONZ v2's certificate files and its self-signed one when they are
  missing (`Tls_MakeSelfSigned`).
- **Each connection is a pure state machine** (`http_conn.c`, G7), time a parameter:
  TLS handshake, reading the head, reading the body, waiting for the answer, writing,
  open as a WebSocket, closing. Its timeouts are deadlines from the state's start, not
  timers restarted on every octet: 10 s for a TLS handshake and for a whole head, 10 s
  idle between requests as deCONZ v2's, 30 s for a body.
- **HTTP/1.1 as RFC 9112 asks**: requests one after another on a kept connection,
  pipelined ones answered in order; a chunked body read; `Expect: 100-continue`
  answered; HEAD answered as GET without the body; an absolute-form target taken; a
  malformed request a status with `Content-Length: 0` and a close.
- **WebSocket as RFC 6455 asks**: the handshake (SHA-1 and Base64 in base, as HTTPS may
  be off), the `Upgrade` token compared without case, frames fragmented and unmasked
  as the RFC says, close codes; a ping every 30 s, which keeps an idle socket open
  through a proxy (nginx closes one after 60 s); a client whose ring is full is closed
  with 1008, logged and counted (deCONZ v2 buffers without bound).
- **One port for the page, the API and the WebSocket**, as deCONZ v2's (the owner,
  2026-11-20: "ideally this could all run on the same port, webapp, rest api and
  websocket", then "it's good to just expose minimal ports"). Phoscon's web app is not
  served (§8); p4's own web app (`webapp-plan.md`), or the user's from `--http-root`, is a
  site of the http actor beside the API's on the HTTP port. A request is a site's by its
  path: `/api` and every path under it the API's; `/stats`, a WebSocket's too, the page's
  handler's; then a GET or HEAD of a file of the page's web root, read from the directory
  on each request; every other path, method and upgrade the API's, so a client's socket on
  `/`, as Phoscon and Home Assistant open it, is the API's. Each answer carries its
  site's headers, the page's Content-Security-Policy or deCONZ v2's CORS origin, and
  each site's events go to its own sockets from slots of its own, so the snapshot and
  the API's events do not wait for each other. The page has no port of its own
  (`webapp-plan.md` §6).
  The backup deCONZ v2 serves at `…deCONZ.tar.gz` comes with the REST routes, behind
  authorisation (§8).

## 4. Behind a reverse proxy

- **Trusted proxies are named**, `--http-trusted-proxy=<address>[/<prefix>],…`, none by
  default. Only from a peer among them are `Forwarded` (RFC 7239) and
  `X-Forwarded-For`, `-Proto`, `-Host`, `-Port` and `-Prefix` read; from any other peer
  they are ignored, as deCONZ v2 ignores them all.
- **Each request gets its public view**: the client's address, the scheme, the host,
  the port and a path prefix, from the peer and the socket, or from those headers of a
  trusted proxy. Everything that names the gateway to a client takes it from the view:
  `websocketport` (443 to Phoscon behind a TLS proxy on 443), a `Location`, later
  `description.xml`. One module, pure, with a unit suite of real proxies' heads.
- **Local is decided on the view**, not on the socket: a request is local only when its
  client is the loopback and it came neither through TLS from elsewhere nor through a
  proxy with a client elsewhere. That closes deCONZ v2's hole (§1) for HTTPS at once, and
  for a same-host proxy once it is named trusted; an untrusted peer that sends
  forwarding headers is never local (§8).
- **One port carries all**: the upgrade on the HTTP port, as deCONZ v2's default, is what a
  proxy forwards, with no second location for the socket.

## 5. Kept and changed

The full list goes into `docs/internal/http-parity.md`, begun with step 1's JSON, a row per deCONZ v2
behaviour with its file and line, as `interview-parity.md` and `binding-parity.md` are
kept. What G4 needs is the wire as clients see it; where deCONZ v2 breaks HTTP, p4 does
not, and says so:

| deCONZ v2 | p4 |
| --- | --- |
| HEAD answered as OPTIONS | answered as GET without the body |
| a pipelined request swallowed into the previous body | each answered, in order |
| a malformed request: a bare status line | the status with `Content-Length: 0` |
| a head of 2 KiB, a URL of 160 characters | 8 KiB, 2 KiB: larger, as proxies add headers |
| no limits, a timer restarted per read | the limits of §2, deadlines per state |
| `Upgrade` compared with case | without, as RFC 6455 says |
| no server ping | a ping every 30 s |
| HTTPS relayed as 127.0.0.1 | TLS in the pipeline, the client's own address |
| IPv4 only by default | IPv4 and IPv6 by default |
| the backup served to anyone | to an authorised request only |
| the web app's files, with a session hash | not served |
| JSON keys sorted, headers as deCONZ v2 writes them | the same octets for bodies; headers equal by RFC, not by octet (no space after `ETag:` in deCONZ v2) |

## 6. Tests

- **unit and fuzz** for every pure module: the request parser, the chunked reader, the
  WebSocket frames and handshake, SHA-1 and Base64 (their RFCs' vectors), the connection
  machine, the public view, the router, the JSON writer. Parsers get fuzz targets.
- **Fixtures** as the ZCL and JS ones were made: real request heads from Phoscon, Home
  Assistant, curl, and from nginx and Caddy in front, captured once, with a README.
- **integration**: the http actor on loopback sockets at a port the system picks
  (`testing.md` §2), with `pl_net.h` and `tls.h` clients: keep-alive, pipelining, TLS,
  the upgrade on each listener, slow and trickling clients cut at their deadlines, a full
  ring, every pool refused and counted.
- **compat** (the level planned for M5): the answers of deCONZ v2 on the bench,
  recorded once per route and compared octet for octet for bodies, by RFC for heads.
- **bench**: Phoscon App and Home Assistant against p4, directly and behind nginx,
  installed with Homebrew when needed (§8); none was on the bench on 2026-11-18.

## 7. Steps

Each ends green in the three builds, as M4's did.

1. base: SHA-1 (`dc_digest.h`), Base64 (the owner's u_base64, vendored); the JSON writer
   on `U_SStream`, a json layer above platform so that the http actor's own errors use
   it too (done 2026-11-18).
2. http, pure: the request parser and chunked reader, the answer writer, the WebSocket
   frames and handshake; `http-parity.md` begun. **Done 2026-11-18 but the chunked
   reader**, for the web app first (`webapp-plan.md` §8); the WebSocket's key and frames
   in `http_ws.h`.
3. http, pure: the connection machine and the public view. **The machine done
   2026-11-18**; the public view comes with the REST API.
4. the http actor, plain HTTP on loopback, a test route; its supervisor component.
   **Done 2026-11-18 for the web app's port**: files of a table, one handler, 16
   connections and 8 slots of 64 KiB; started before the network, so the page is up
   while it comes up. The REST ports, their 64 connections and two slot sizes come
   with step 7.
5. HTTPS in the same pipeline, both OpenSSL majors.
6. WebSocket on every listener: pings, fan-out of a test publisher, the full ring.
   **Done 2026-11-18**: the handshake, frames read and refused as RFC 6455 asks, a ping
   each 30 s idle, the handler's events lent a slot each (`http_msg.h`). The ring and
   the slow reader (the owner, 2026-11-18: "ok lets make the per-client queue and slow
   reader fix"): an event that must arrive, as the REST API's `changed` events will, is
   copied to each socket's 16 KiB queue (`http_ring.h`), and a socket whose queue is
   full is closed with 1008; an event that replaces the last, the web app's snapshot,
   is sent from its slot, a socket that reads slowly skipping to the newest
   (`http_events.h`), so no socket holds another back. At most 4 of the 8 slots are the
   events', the rest the requests'; a socket that takes no frame in 30 s is gone. Since
   2026-11-20 each site has its own (§3): 9 slots, the page's events 4 at most, the
   API's 1, as all of them are queued, and 4 always the requests'. Since 2026-11-23
   events and answers are objects of the store (§9): a socket's queue holds their ids,
   32 at most, and the slots, 4 of 16 KiB, hold the requests' bodies only.
7. the rest actor: the request and answer messages, the body slots, the router, the
   error shapes, deCONZ v2's `auth` table (`apikey`, `devicetype`, `createdate`,
   `lastusedate`) through the store, with the digests deCONZ v2's authorisation takes:
   SHA-256 and its HMAC for the challenge, and MD5-crypt (`$1$`), as `crypt()` makes the
   `gwpassword` kept in zll.db (`crypto/password.cpp`); `POST /api` with the link button, `GET /api/config`,
   `GET /api/<key>/config`; the compat level begun. **Begun 2026-11-20** (the owner: "lets
   do the rest actor and /devices"): the API's site on `--http-port`, 8080, every method
   with its body, deCONZ v2's preflight and origin; the rest actor on core, its router,
   deCONZ v2's errors, the keys of the `auth` table and a key made from this host
   (`http-parity.md`); `/devices` (`state-change-parity.md`). Left for later: the link
   button, Basic and the challenge with their digests, `/config`, the ETag, the 64
   connections (32 now, as the events' masks are of 32 bits), and the compat level, whose
   recordings need deCONZ v2 on the stick, so a switch-over the owner schedules.
   The page joined the API's port the same day (§3).
8. events: the model's item changes as deCONZ v2's `changed` events for lights and sensors,
   `websocketnotifyall` honoured: the WebSocket "basic". A site's events go to every
   socket of the site, and a site is known by its handler (§3), so a socket of the
   API's for a request's "handled" event would have the deCONZ v2 stream's events, and the
   deCONZ v2 stream its: a deCONZ v2 client such as pydeconz fails on an event it does not
   know. **Built 2026-11-20** (the owner: "Ok let's fix these"): a site's sockets are of
   streams, the handler naming a socket's in its 101 and each event the stream it goes
   to (`http_msg.h`), a latest event of the site's own stream alone; the rest actor
   takes `/api/<key>/devices/requests`, its key known, as the handled requests' stream
   (`state-change-parity.md` §7). No site was added, so no slot. A third site would not
   have done: it would share the rest actor as its handler, and its fixed path could
   not carry the key.
9. the bench, direct and behind a proxy.

Then `/devices` (G4) extended with writes and commands, each a state change in the
model (`state-change-parity.md`), and the deCONZ v2 resources one by one on top of it
(§8, 2026-11-19); the backup behind authorisation (§8). Discovery (`description.xml`,
SSDP) is an actor of its own since 2026-11-30 (`homebridge-plan.md` step 5).

## 8. The owner's answers (2026-11-18)

| Question | Answer |
| --- | --- |
| the shape of §2, and with it `docs/internal/plan.md` Q16 and Q14 for the io thread | as proposed: "as you suggest, I like the plan so far" |
| local, behind TLS and proxies | as §4 proposes: "we can change later if it is a problem" |
| IPv6 | "both ipv4 and ipv6" by default, where deCONZ v2's `0.0.0.0` takes IPv4 alone |
| a proxy on the bench | "nginx is fine": installed with Homebrew when the bench step or its fixtures need it |
| the backup at `…deCONZ.tar.gz` | "behind auth is better" |
| a write's answer (2026-11-19) | as deCONZ v2's, at once, its outcome told later: "Yes Rest api should keep mostly the same to not break clients. I'd internally use the StateChange fully since the concept is sound but can be improved" (`state-change-parity.md`) |
| the deCONZ v2 resources and `/devices` (2026-11-19) | "the legacy api should ideally be mapped on top of the modern /devices api which aims for a clean implementation but needs to be extended with commands and similar functionality" |
| the web app | "ignore web ap for now, we'll make a new one on our own later on": Phoscon's is not served, so its static files and the session hash are not M5's. The new one has begun as a live overview on port 3700, read only (the owner, the same day; `webapp-plan.md`) |

## 9. The store of what HTTP sends (2026-11-23)

An answer had to fit one 64 KiB slot, so deCONZ v2's full state, `/lights` and `/sensors` of
a large network would not have fitted, and slots and queues held 1.1 MB whether used or
not. The owner, after a review: "lets explore a different approach, a shared bump
allocator for http/rest/websockets"; after answers in chunks, an arena and a ring
of 64-byte chunks were weighed: "I like your approach with the linear store. I don't
care if it is done by mutex or lighter scheme, basically it needs to be solid solution, if
it can be lighter that's good", "compaction perhaps when it fails, of the ends of the used
memory is freed, I'm not opinionated here, the best performing with simple code is my
preference", "if not enough memory is available we'd need to send appropriate HTTP status,
but ideally we have our sized ready to suite real world clients, that is mostly 1-2
clients max, network up to 200 nodes (the largest I have seen with legacy deCONz was 350
devices network), on desktop PCs we have "unlimited" RAM available and can raise sizes",
and "ok lets implement this in a feature branch".

- **One store** (`src/http/http_store.h`): objects of any length, one after the other
  from its start, in chunks of 64 octets, each reached by an id that carries its entry's
  generation. A handler writes on its thread into all the room above the last object and
  keeps what it wrote; the http actor reads it out in pieces of 4 KiB into the
  connection's own buffer, as the socket takes them, and lets it go once sent or no
  longer sendable. A writer finds the freed objects at the top let go, and, when any
  below them are freed too, the live ones slid down: their ids stay, as nobody holds a
  pointer into the store.
- **Two locks**, mutexes: writers one at a time, held from the room given to the commit;
  and a short one over the entries, held by every read of a piece. The http actor never
  writes, so never waits for a writer.
- **Sizes**: 2 MiB by default, for one or two clients at once of a network of up to 350
  devices, whose full state in deCONZ v2's shape is estimated at 0.5 to 1 MB (one device of
  p4's `/devices` is 0.4 to 1.1 KB on the bench); a build may raise it
  (`DECONZ_HTTP_STORE_BYTES`). An answer that does not fit is 503 with `Retry-After: 1`.
- **In steps**, on a branch merged the same day: the store; bodies in pieces in the
  connection machine; answers in the store, the slots then holding requests' bodies and
  events only; events in the store, which takes the sockets' queues' place, and the slots
  smaller.

## 10. A request waits for a slot (2026-12-02)

Four body slots serve the handlers, and a request that found none free was answered 503
at once. A browser sends six requests at a time to a host, so the web app's Plan page lost
some of its graphics at random, and its devices with them, until a reload: the owner, "on
the webapp I have sometimes the problem that some devices aren't shown, they usually come
back sometimes after a reload". Twenty bursts of ten GETs on the bench had 42 of 200
answered 503. Proposed: the request waits for a slot, and the web app asks a GET answered
503 again. The owner: "good points yes please fix them".

- A request that finds every slot lent waits, oldest first, and none passes those already
  waiting. It is answered 503, `Retry-After: 1`, when no slot is let go in
  `HTTP_ACTOR_WAIT_MS`, 2 s. `slotsWaited` counts the requests that waited, `slotsBusy`
  those answered 503.
- The web app asks a GET answered 503 again after a second, twice at most; never a write.
  The map asks again for a pin or a name whose ask failed.
