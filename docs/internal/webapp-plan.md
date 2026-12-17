# The web app: a live overview, first

The owner, 2026-11-18: "lets also plan a minimal webapp which is served via our http
server. it should also have a good architecture build with vanilla javascript and has
the design from ../phoscon_designsys/ initially we only need to see the stats from
deconz like memory usage for the various arenas, devices, by default it should be
served on port 3700. we'll extend the webapp later on for actual users for now it's
just for me to have a real time overview." And: "the webapp should be reachable by
listening on 0.0.0.0 I'll be looking at it from another pc". And, of its look: "I have
a reluctance to "cards" lets to poper layout and typography. use the design system
just as inspiration its still in development, lets start we'll iterate on it later".

The owner, 2026-11-20, of the port: "ideally this could all run on the same port,
webapp, rest api and websocket, do you see any problem?", and, on the proposal to put
the page on the HTTP port at `/` with `--webapp-port` kept for a port of its own,
none by default: "ok proceed on your own recommendations to make it happen, it's good
to just expose minimal ports". So the page is served on the REST API's port, 8080,
beside it, since 2026-11-20; 3700 is no longer its default.

So: one page, read only, for the owner, that shows what p4 holds and uses while it
runs, from the http actor of `http-plan.md` on a port of its own. It is the start of
the web app that `http-plan.md` §8 left for later, not Phoscon's: the REST API on the
HTTP port stays deCONZ v2's, and this page uses none of it. What is still open is in §9.

## 1. What it shows

Every value from a counter p4 already keeps, or one added for the page; nothing is
estimated or animated.

| Section | What | From |
| --- | --- | --- |
| Status | the version, the uptime, the network (up, channel, PAN, extended PAN `extpan`, the seconds joining stays open, `permitjoin`), the process's resident memory and its peak | the supervisor, `Zigbee`, the platform (new: `Pl_ProcessMemory`) |
| APS | one line under the status: frames received and sent, each its total, its count in the last minute and a bar a frame of it, and those that failed | `ZigbeeStats` (`apsReceived`, `apsSent`, `apsDelivered`, `apsFailed`), on zigbee0 |
| Memory | the block: each region of bytes in cells, filled as it is (§5); then each fixed region: its size, used and peak, and the allocations it refused | the table below |
| Counters | each layer's counters as they stand | `ZigbeeStats`, `ModelStats`, `StoreStats`, `RtStats`, the stack's `Mac_Counters` |
| Devices | each device: its IEEE over its short address, its model over its manufacturer (its interview's state under them while not done), its state, its controls with what it reported in this run that none of them shows (on, brightness, a temperature, a battery, …: §5), last heard, its APS frames in and out (`rx`, `tx`, `txFailed`) | the model's table and its items |

The regions, each with its owner and the constant that sizes it:

| Region | Thread | Size | Kept today |
| --- | --- | --- | --- |
| the runtime's messages and allocations | any (the service's lock) | `RT_MEMORY_BYTES`, 2 MiB | used, peak, refused (`RtStats`) |
| the DDFs and their scripts | the generic part before any actor runs, then each DDF on the core thread when a device first asks for it, read only after | `MAIN_DDF_ARENA_BYTES`, 8 MiB | used, peak, refused (`Arena`) |
| a DDF script's scratch | core | `DEVICE_SCRATCH_BYTES`, 64 KiB | used, peak, refused (`Arena`) |
| devices, sub-devices, items, learnt addresses | core | `MODEL_DEVICE_MAX`, `MODEL_RESOURCE_MAX`, `MODEL_ITEM_MAX`, `DEVICE_LEARNED_MAX`, the memory configuration's | used; peak new |
| the atom table | its lock | `DcAtoms` pool and slots | `DcAtomStats` |
| SQLite's heap | store | 8 MiB | used, peak (`SqlStats`) |
| the stack's layers | zigbee0 | `sizeof(Zb_Layers)`, 74 480 bytes | fixed: size only |
| the http actor's connections and body slots | io | 64 connections, 32 × 16 KiB and 4 × 1 MiB (`http-plan.md` §2) | new, with the actor |

## 2. Collecting across threads

The counters live on five threads, and an `Arena`'s `used` is a plain field: a read
from another thread is a data race, which the thread sanitizer build refuses. So no
one reads another actor's state. A **stats actor** on the core queue asks, and each
owner answers with a copy:

```
 stats actor (core)                       each owner: model, zigbee0, store, the runtime,
   every 1 s, only while a page            the http actor; the supervisor for the status
   is open, or for one GET   ── STATS_M_ASK ──►
                             ◄─ STATS_M_REPORT ── a fixed record by value: up to 16
   the devices by function call,              regions {name, size, used, peak, refused}
   as the rest actor reads them               and 32 counters {name, value}
   the snapshot once, into the slot the http actor lent (HTTP_M_EVENT_SLOT)
                             ── HTTP_M_EVENT ──► every WebSocket, from that slot
```

- A record is a value: names are static strings, no pointer into the owner's state.
  It is copied once into the message and nowhere else.
- Asked only while someone watches: with no page open, the cost is nothing. The tick
  is one timer of the timer actor.
- An owner that has not answered by the next tick is shown as **not answered** for
  that source, with its last values greyed; the page never waits on a slow thread.
- The stats actor is on core beside the model, as the rest actor is, so the device list
  is read on the thread that owns it, with no copy and no snapshot.
- **Built 2026-11-18 as one frame**: each second the whole snapshot, the same JSON as
  `GET /stats`, devices among it, so a change shows within a second and a page that
  connects has everything with its first frame. A devices frame of its own, on a
  change only, waits until the snapshot is too large to send each second (64 devices
  at their longest fit the 64 KiB slot). The pull keeps the cost where §2 wants it: a
  slot is lent only while a socket is open, one at a time. The snapshot replaces the
  last, so a page that reads slowly skips to the newest and holds no other page back
  (`http-plan.md` step 6).

Library and layer: `deconz_webapp`, a layer above model beside rest, holding the stats
actor and the page's routes on the HTTP port; it knows the http actor's message header, the http
actor knows no route of it. The records and their JSON are pure (`stats.c`), the actor
thin (`stats_actor.c`), as the coding rules ask.

## 3. On the wire

A site of the http actor on the HTTP port, 8080, beside the REST API's (`http-plan.md`
§3), plain HTTP. Its routes are `/stats` and the files of its web root, after `/api` and
every path under it; every other path, method and upgrade is the API's:

| Route | What |
| --- | --- |
| `GET /`, `GET /<file>` | the page's files, read from its web root (§4) |
| `GET /stats` | one snapshot as JSON: status, regions, counters, devices |
| `GET /stats` with `Upgrade: websocket` | the same snapshot as a text frame each second, live |

A frame is one JSON object, its kind first among keys as the writer orders them. p4
sends one kind, the `snapshot` of `GET /stats`, on the WebSocket too. The page read two
more, `stats` and `devices`, kept for a split if the snapshot outgrew a second's frame
(§2); nothing sent them, and they were dropped (the owner, 2026-11-25, of what writing
the documentation found: "lets fix what you found"). The snapshot's parts:

```
{"kind":"snapshot","regions":[{"name":"runtime","peak":943936,"refused":0,"size":1048576,
  "source":"runtime","used":412160}, ...],"counters":[...],"status":{...},"t":12345}
  (a region of a fixed size, the stack's layers, is {"fixed":true,"name":..,"size":..}:
   used whole from the start, it has no used or peak; an allocator's, SQLite's heap,
   carries "heap":true: its used is an amount, and where it lies is not said)
  "devices":[{"ieee":"0x00158d00010ffd66","items":7,
  "lastheard":12001,"manufacturer":"LUMI","model":"lumi.weather","nwk":"0x9ce6",
  "rx":12,"state":"done","tx":5,"txFailed":1,
  "values":[[["state/temperature",-1250],["config/battery",87]],
            [["state/humidity",4520],["config/battery",87]]]}, ...],"t":12345}
  (values: each sub-device's, [name, value] pairs, an array and not an object so no
   order of keys binds them)
```

`t` is milliseconds since p4 started, the clock the log uses, so a frame and a log line
can be put side by side. A key, a network key or a link key is never in any of it;
the source audit learns to refuse those field names in `src/webapp/`.

## 4. The files

- **Read from a directory**, the user's own or the shipped one alike (the owner,
  2026-12-07, in the README: "The provided web app should be seen as an example [...] you
  create your own web app in whatever style and complexity you like [...] Point deCONZ via
  `--http-root=<path>` to your custom static web app"; and "it would also be good then the
  shipped web app also isn't compiled from files but read same as a custom webapp does").
  `--http-root` names the directory; by default it is `webapp/` as an install puts it, in
  the data directory the program is built for (`DECONZ_DATA_DIR`, by default
  `<prefix>/share/deconz-p4`), its suites left out. None there: a warning naming the option,
  a page's path 404, the REST API as ever.
- **p4's own paths first**: `/stats`, `/description.xml`, and `/api` with every path under
  it are never a file's, asked for in any case or escaped, nor is a WebSocket's upgrade. `/` is `index.html`, and so is a
  directory's path; no directory is listed.
- **Contained** (`http_root.c`): the path decoded once; `..`, `.`, a segment starting with a
  dot, an empty one but a last, a backslash, a colon, NUL and every control octet refused;
  a file whose real path, its links resolved, leaves the root's real path, or has a segment
  there starting with a dot, not served, and that checked again on the file opened, so a
  directory turned into a link meanwhile leads nowhere. Only a regular file is opened,
  never a pipe, and at most 64 MiB of it (`HTTP_ROOT_FILE_BYTES_MAX`). A root that holds
  the data directory, where zll.db and its keys lie, is not served.
- **Read on every request**, on the io thread, and sent in pieces as a handler's file is,
  so an edit shows at the next reload. Answered with `Cache-Control: no-cache` and an ETag
  of the file's number, change time and size, so a reload is a 304 until the file changes
  and no file is read to make its tag. A file cut short while it is sent ends its
  connection.
- **Content types** by extension, of any case: `.html`, `.css`, `.js` and `.mjs` as
  `text/javascript` (modules need it), `.json`, `.map`, `.webmanifest`, `.txt`, `.svg`,
  `.png`, `.jpg`, `.jpeg`, `.gif`, `.webp`, `.ico`, `.woff`, `.woff2`, `.wasm`; anything else
  `application/octet-stream`, every one with `nosniff`.
- **The page's own stylesheet**, `webapp/css/app.css`. The Phoscon design language
  is the inspiration, not a dependency (the owner,
  2026-11-18: it is still in development): nothing of it is vendored or served.

## 5. The page

Vanilla JavaScript, ES modules as browsers load them: no framework, no npm, no
bundler, no build step, nothing from another host. One shell, small modules, one
direction of data:

```
webapp/
  index.html        the shell: the masthead, the tabs and the tools beside them (Join,
                    Unlock, the key); then a root for each page, data-page its id, its
                    sections in it
  css/app.css       the page's tokens, light and dark, its type and its grid
  js/main.js        wiring: live → state → views; the shell drawn always, of the
                    pages only the one the address names, which keeps its scroll
  js/pages.js       the pages in the order of their tabs and their keys
  js/pages/network.js, plan.js, devices.js, stats.js
                    a page each: {id, title, create(root) → {update(state)}, badge?}
  js/values.js      pure: how a device's values read, by their items' names
  js/controls.js    pure: a sub-device's controls from the commands REST lists for it
  js/api.js         the REST API with the key pasted: joining, a device, its commands, a
                    graphic's file, the lights, the sensors, the resource links
  js/plan.js        pure but its stream: a plan's bindings, its files asked at once and
                    kept by name and style, a resource's inputs, whether a device answers,
                    an event's calls, deCONZ v2's changes, the lights and sensors added and
                    deleted
  js/places.js      pure: a device's place on the plan, its pin or its mark's; the mark of a
                    device the plan's file has none for, by its type, and the devices not
                    on the plan
  js/plan-places.js the Plan page's pins and the devices its file has no mark for, read and
                    put through the REST API it is given
  js/row-drag.js    pure: a row of the devices not on the plan dragged onto it, step by step
  js/grph.js, grph-pose.js, grph-paint.js
                    a graphic's file, its pose, its painting on a canvas (docs/formats/graphics.md)
  js/camera.js      pure: where the Plan page sees its plan from, what a pinch, a wheel, a
                    drag or a key does to it
  js/theme.js       pure: the theme shown, the one switched to or the system's
  js/theme-early.js a classic script in the head: the theme switched to and the colour
                    theme's stylesheet, set before the page is drawn
  js/colour.js      pure: a colour in OKLab and back, two colours' distance
  js/colour-themes.js
                    pure: a colour theme file resolved to each mode's tokens, its materials
                    made, its stylesheet, the roles too alike
  themes/*.json     the colour themes, Clear the page as css/app.css has it
  js/route.js       pure: the address to a page ("#/devices", what follows its own),
                    the digit keys to a page
  js/live.js        the WebSocket, the one source of data: one that closed is opened
                    again after 1 s, one that never opened after 2, then 5 s; after
                    two that never opened, a GET that is answered means a proxy
                    without the upgrade, and the page polls each second
  js/state.js       pure: a frame in, the state out; derives what views show
  js/format.js      pure: digits grouped with a space, bytes as KiB and MiB, durations
  js/dom.js         h(tag, attrs, children): elements and textContent, never innerHTML
  js/views/status.js, joining.js, unlock.js, key.js, theme.js, colour-theme.js, traffic.js, tabs.js,
                    map.js, memory.js, counters.js, devices.js, network.js, plan.js, plan-rooms.js
  js/views/device-controls.js
                    a device's switch and sliders, the Devices table's and the map panel's
  js/views/device-delete.js
                    a device's Delete, asked once more in place (delete-plan.md), the same two
                    each create(root) → {update(state)}, changing only what changed
  test/*.test.js    format.js, state.js, route.js, values.js, controls.js, camera.js, places.js,
                    row-drag.js, and live.js, api.js and plan-places.js on a fake socket,
                    clock, fetch, storage and REST API, under node --test
```

Beside it, to see the page without p4: `test/tools/webapp_preview.py` serves `webapp/`,
a made-up `/stats` (no WebSocket, so the page polls, as behind a proxy) and the REST
calls the controls make, with the key `PREVIEWKEY01`; `test/tools/webapp_shoot.mjs` shoots
it in headless Chrome, light, dark and at 375 px, each page named by its address, holding
`P4_KEY`'s key when it is set.

- **No inline script, no `eval`**: the page is served with a strict
  `Content-Security-Policy` (`default-src 'self'`; `connect-src 'self'` takes the same
  port's `ws:`).
- **Pure where it can be**: `state.js` and `format.js` know no DOM and no socket, so
  they are tested as the C is.
- **No markup from data**: a device's model or manufacturer comes from the device, so
  it is only ever set as text.
- **Layout and type, no cards** (the owner, 2026-11-18): one page set like a
  measured document, on one grid and one type scale. A masthead: the name, the
  version and the live state as a word (`live`, `stale`), then the status as a line of
  label-over-value pairs. Each section a heading and a hairline, not a box. Memory a
  ruled table, a row per region: name and owner in sans, used, peak, size and refused
  in tabular mono, right-aligned, with a thin bar of used and peak against the size;
  Counters as columns of name and value per source; Devices a ruled table that stacks
  at 375 px. Taken from the design language: its two grounds (warm paper, carbon), its
  one amber only where to look (a region near its size or one that refused), sans for
  prose and mono for anything measured, digits grouped with a space, hairlines and no
  shadows. Light and dark by the system's setting.
- **APS frames** (the owner, 2026-11-18: "lets add some view at the top about APS
  requests received and send. rather slim, also for each device on the bottom APS
  rx/tx counters"): a line under the status, no section of its own. Received and sent
  are the network's: indications the stack passed up, requests it took; failed, those
  it confirmed failed. The last minute is the page's own, kept in `state.js` from the
  frames it had (`apsTraffic`), started again when a counter goes down, as when p4
  restarts. A device's RX · TX column is the model's, in this run: frames from it, and
  requests to it the network confirmed, sent or failed, those failed under it in ochre.
- **The memory block** (the owner, 2026-11-18: "what I'd also want to see is some kind
  of actual memory block hat is divided into the arenas, and the arena depending on
  its size divided into suitable chunks where we can see how much is filled"): above
  the table, a band per region of bytes, its name hung left of its cells. A region is
  cut into cells of a power of two, their number growing with the square root of its
  size (16 to 256: a region 16 times another has 4 times its cells), so the 8 MiB of
  the DDFs do not hide the 64 KiB of a script's scratch; a region not a power of two
  ends in a smaller cell. A cell is filled left to right as far as the region is used,
  and tinted beyond that as far as its peak went. That is where the bytes lie for an
  arena, which hands out its room from its start (the runtime's, the DDFs', the
  scratch, the atoms' pool); SQLite's heap says only how much, so its cells are
  striped and its band says so; a fixed region is all of one middle tone. The tables
  of entries stay in the table: some have gaps, and their entries are not bytes.
  `state.js` cuts the cells (`memoryMap`), `views/map.js` draws them, a cell's fill
  set as custom properties through the style object, which the policy allows.
- **Pages** (the owner, 2026-11-19: "next I'd like the webapp to improve, what would
  you suggest to move devices to it's own sub page, I need to click quickly between
  stats and devices", then "ok do this, note the webapp needs a proper architecture, as
  we will extend it with various things, like device state and device control. since
  DDFs are rather modular and declarative we may make use of this, so the webapp
  doesn't need to be too hard coded."): one document, its pages switched by the
  address's hash, so a switch fetches nothing, the socket stays open and the APS
  line's minute is kept; back, forward and a bookmark work, and the address leaves
  room for what is a page's own (`#/devices/<ieee>`, a device's). The masthead, the
  tabs and the tools are on every page. Map holds the network map; Plan a floor plan
  with its devices moving with their state; Devices the table,
  as wide as the page, its heading above it; Stats the status line, the APS line, the
  memory and the counters. The tabs
  are links, the page shown marked `aria-current`, a title and nothing beside it (the
  owner, 2026-11-19: "yes the count next to device can be removed"). The digits
  1 to 9 open the pages in their order, unless held with a modifier (Cmd+1 is the
  browser's) or typed into a field. A page is made the first time it is shown and
  drawn only while it is: shown again, it is drawn at once and scrolled to where it
  was left. Map is the first, the one an address without a page opens.

  The owner, 2026-11-26: "lets set the Network tab (which should be MAP) as first and
  Stats as last tab entry in the top navigation bar. below the tab bar, the section with
  uptime joining, etc, takes way too much space, it should only be shown on the stats
  page. the joining and gateway unlock buttons should be on the navigation tab/tool bar
  but on the right side with minimal design." So the tabs are Map, Devices, Stats; the
  status line and the APS line are the Stats page's; Join, Unlock and the key are small
  buttons at the tab bar's right, pressed with the time left while open, the key's field
  under its button.

- **The masthead's name** (the owner, 2026-11-26): "On the very top of the webapp replace
  deCONZ overview with deCONZ Prototype".

  The owner, 2026-12-02: "we should in general use the real estate of the webapp better, the
  top margin is too big", then "header should be compact on any page. perhaps we bring it on
  just one row, remove the live label, also remove "Prototype" to safe some space".

  The pages are a list (`js/pages.js`), and the tabs, the addresses and the keys
  follow it: a page is an entry and a root in `index.html`. A page owns its root and
  makes its views of it; the views it has today find the sections' markup in
  `index.html`, and a page to come makes its own with `h()`.
- **A device's values** (the owner, 2026-11-19: "on the devices page remove the DDF
  column, instead show the actual device state like on/off brightness, temperature,
  battery etc (not all items are worth showing only what could be useful too see for
  a user)"): the table's State column, in the DDF's place; the DDF's name left the
  snapshot with it. p4 picks the items, a list by name in `stats_json.c` of what a
  user looks at (on, brightness, colour temperature, temperature, humidity, pressure,
  power, voltage, current, consumption, lux, presence, open, the alarms, the battery,
  …; not attr/, reachable, the colour mode or x and y), and sends those a device gave
  in this run, by a frame and its script (`ModelItem.isHeard`): an item's default is
  never sent, so a sensor that reports hourly shows a dash until it does, not 0 °C.
  Each sub-device's values apart, so the second of two switches is not taken for the
  first; at most 16 a device. The page says how each reads (`js/values.js`): units as
  the generic items' descriptions give them (hundredths of a degree and of a percent,
  mired shown in kelvin, Wh in kWh), the battery last, one a sub-device repeats shown
  once, an alarm that went off in ochre and bold; a name it does not know is shown by
  its name, so nothing p4 sends is lost. `unit.stats_json` writes every device of the table at
  their longest, names of 32 octets (the ZCL's longest for a manufacturer and a
  model), and holds eight such snapshots to the HTTP store.

### Where it grows: device state and control, from the DDFs

Planned with the pages (the owner's words above), built when asked for. A device's
page shows its sub-devices and their items; an item's control is not written per
device or per item but chosen by what the item is, so a DDF that brings a device
brings its page.

- **What an item is, from p4.** A DDF's item, merged with its generic item, says its
  datatype, its access (R, W, RW), whether it is public, and its range; p4 compiles
  that (`DdfItem`) and the model checks values against its range, from p4's own item
  files, which carry deCONZ v2's descriptor table's ranges (`item-definitions.md`). So the page takes an item's description from p4,
  as p4 enforces it, never from a copy of the DDF JSON: a catalogue of the items p4
  knows, `{id, type, access, public, range, values}`, fetched once, as the DDFs do not
  change while it runs. `values`, an enumeration's choices, are in 12 generic items
  (`config/alert`, `attr/mode` among them); p4 does not compile them yet
  (`ddf_compile.h`), and will for the catalogue.
- **A control by what the item is.** Read only: its value, as text in the page's
  type. Written: a Bool a switch, an integer with a range a slider and its figure, an
  enumeration its choices, a String a field. A small table keyed by item id holds
  only how a value is shown where its type alone does not say it (`state/ct` in
  kelvin beside its mired, `state/temperature` in hundredths of a degree, a battery
  as a share), and nothing else: an item it does not name is shown by its type.
- **State apart from the snapshot.** The snapshot goes out each second, the newest
  replacing the one before, from one slot, and a client's queue is 16 KiB: devices
  times items does not belong in it. The table's few values a device ride it (§5,
  bounded and tested against the slot); a device's page, all its items, does not: they
  come on asking, a request for the device its page shows, and then as changes, a
  queued event each (the model already makes an event of every change), so a change
  is never skipped as a snapshot may be.
- **Control writes with a key pasted.** A write goes through the REST API on the HTTP
  port with a key, as Phoscon's do. The owner, 2026-11-24, of how the page has one,
  choosing "Paste a key" over deCONZ v2's login (HTTP Basic with the gateway's password)
  and write routes of the page's own: the page asks for a key once and keeps it in the
  browser (`localStorage`); without one it shows the controls' place and sends nothing.
  deCONZ v2's login stays open (`http-parity.md`).
- **Where the controls are**, the owner, 2026-11-24, choosing "Devices table + header"
  over a page a device: in a light's row of the Devices table, a switch for on and off,
  sliders for brightness and colour temperature where its sub-device is offered those
  commands; opening the network for joining in the status line, on every page, with the
  seconds it stays open (since 2026-11-26 in the tab bar, above). A device's page of every item stays for later.
- **Colour themes, a trial** (2026-12-04): a pill beside the light
  and dark switch lists the themes of `themes/`, Clear until another is chosen, kept in the
  browser (`p4.colourTheme`, its stylesheet `p4.colourTheme.css`); one chosen is set at once
  as an adopted stylesheet, which the page's policy allows, and `data-colour-theme` on the
  root tells the plan and the map to read their colours again. A theme may name a drawing
  style: `graphics/styles/<style>/<kind>/<name>` stands in for the library's file of that
  name, a file it lacks the library's, each keeping what binds and moves
  (`test/styles.test.js`); the Plan page asks its files with `?style=`, which p4 serves.
- **Light and dark** (the owner, 2026-11-24: "can you also add a dark-/light mode switch
  (with the typical moon/sun symbol)"): the system's setting until the masthead's switch
  is pressed, then the theme switched to, kept in the browser (`p4.theme`); the switch
  shows a moon while light and a sun while dark, the theme a press goes to, drawn on a 24
  grid in one stroke as templates of `index.html` (the page's scripts name no other host,
  an SVG namespace among them), and names that in its label.
- **One State column** (the owner, 2026-11-24: "since we now have the controls which
  partially duplicate the state (e.g. on/off brightness) we can merge these two columns to
  get a leaner interface. also the interview and items colums can be removed [...] The
  prose under Devices isnt really needed. For IEEE and Address columns these can be merged
  and shown on two rows"): Address (the IEEE over the short address), Device (the model
  over its manufacturer, the interview's state under them while it is not done), State
  (the controls, a sub-device's switch beside its sliders stacked, then the values no
  control shows as text), Heard, RX · TX. The theme's switch and the link's state share
  the masthead's end, on one line.
- **How the controls behave** (the owner, 2026-11-24: "the lights where off and the button
  to turn them on was also labeled off. the sliders seem to jump"): a switch is a switch
  (`role="switch"`), its knob's place its state, no word on it; its state not reported
  yet a dashed track. A control holds what was asked for until the device reports it, ten
  seconds at most (`settle`, `controls.js`), so a light moving in steps or a late report
  does not move it back; meanwhile a faint mark on a slider's track shows where the
  device is. Keys move a slider and send once they rest; a press that moved nothing sends
  nothing; an error lets go of the hold and says what failed. Colour temperature runs
  warm to cool, left to right, on a track of those colours.

## 6. Options

| Option | Default | What |
| --- | --- | --- |
| `--http-port` | 8080 | the REST API's port, the page's too; 0: neither on it |
| `--http-listen` | every interface, IPv4 and IPv6 | the address it listens on |
| `--http-root` | `webapp/` in the data directory | the web app's directory (§4) |

`--webapp-port` and `--webapp-listen`, a port of the page's own besides, were removed
2026-11-25 (the owner, 2026-11-25: "we don't need a --webapp-port, the legacy arguments are enough and we want to serve over one port anyway").

A port that cannot be bound is logged and left out; p4 runs on.

## 7. Tests

- **unit**: a stats record and its JSON (`stats.c`), key order and every field; the web
  root's path rule, its types and its files on a root the suite writes (`unit.http_root`,
  `fuzz.http_root`); the page's routes on the pure connection machine (`http-plan.md`
  step 3): a file, a 304, a 404, a HEAD.
- **integration**: the http actor and the stats actor on loopback at a port the system
  picks: the page and a module fetched, `GET /stats` parsed by CJ, a WebSocket that has
  a snapshot within 1.5 s and the next a second later, its close given back
  (`integration.process.webapp`); no answer from one owner shown as such. A root the
  suite writes: types, an index, an edit at once, and nothing through a link out, a
  `..`, a hidden file, a pipe or past the size; p4's own paths though the root has their
  names; no root, a warning and the API all the same (`integration.process.root`,
  `.noroot`).
- **webapp**: `node --test webapp/test/` (Node 26 on the bench), a suite of its own,
  skipped where no Node is found.
- **audit**: the source audit reads `webapp/js/` too: no `innerHTML`, no `eval`, no URL
  of another host.
- **the bench**: the page in a browser on the running coordinator, light, dark and at
  375 px, shot with headless Chrome.

## 8. Steps

Each ends green in the three builds. Reordered on 2026-11-18, when the owner asked for
the page from the real program ("ok now lets proceed so that it can be served from the
real application"): the HTTP steps of `http-plan.md` cut down to what serves it, the
WebSocket after them, so the page polls `/stats` first.

1. **Done 2026-11-18**: an IPv6 listener IPv6 alone, so `0.0.0.0` and `::` share 3700;
   `http-plan.md` steps 2 and 3 as far as the page needs them (the head reader, the
   answer writer, the connection machine); the files built in; the http actor on the
   io thread, `--webapp-port` and `--webapp-listen`, the process serving the page
   (`integration.process.webapp`).
2. **Done 2026-11-18**: stats: the records each owner fills on its own thread (the
   store, zigbee0 and the http actor answer STATS_M_ASK; the model, the DDF arena, the atoms
   and the runtime are read on core), `Pl_ProcessMemory`, the JSON as the page reads it
   (`test/fixtures/webapp/snapshot.json`, which both sides' suites hold), the stats
   actor as the http actor's handler for `GET /stats`. The stack's own MAC counters wait
   for phoscon_zbstack to offer them; network 0's region is the `Zigbee` whole, fixed.
3. **Done 2026-11-18**: the bench: the coordinator serves the page on 3700 since
   16:31, all seven sources answering, the bench's eight devices listed.
4. **Done 2026-11-18**: the memory block (§5), the heap region kind
   (`STATS_REGION_HEAP`, `"heap":true`).
5. **Done 2026-11-18**: the WebSocket (`http-plan.md` step 6), the snapshot pushed each
   second, the page live without polling; it still polls behind a proxy that does not
   pass the upgrade.
6. **Done 2026-11-20**: one port (the owner: "it's good to just expose minimal
   ports"): the page on the HTTP port beside the REST API, its files and `/stats` its,
   the rest the API's; `--webapp-port` a port of its own besides, none by default,
   removed 2026-11-25 (§6) (`integration.process.webapp`, `integration.rest_actor`).
6. **Done 2026-11-19**: pages (§5): Stats and Devices, switched by the address and the
   digit keys, from a list of pages that device state and control will join.
7. **Done 2026-11-19**: a device's values in the table (§5), in the DDF's place; the
   tab's count gone.
8. **Done 2026-11-24**: the controls (§5): a key pasted, joining opened and closed in the
   status line (`PUT /config`), a light's switch and its brightness and colour
   temperature sliders in the Devices table (the `on`, `off`, `bri` and `ct` commands),
   what they show the device's reports. On the bench, 8080 is opened beyond loopback only
   with the owner's yes, and the page on 3700 alone has no REST API.
9. **Done 2026-12-07**: the web app read from `--http-root`, the shipped one installed
   and read as a user's is (§4); built into the program no more.

## 9. For the owner

- **Who can reach it: answered.** "the webapp should be reachable by listening on
  0.0.0.0 I'll be looking at it from another pc" (2026-11-18): every interface by
  default, IPv6 beside IPv4 as for the HTTP port (§6). Without a login, so anyone on
  the LAN sees the devices and the memory, read only; nothing secret is in it (§3). A
  login, with a REST API key, comes with the users' app.
- **The design system**: inspiration only (the owner, 2026-11-18), so neither its
  licence nor a pin of it is needed by this page.
