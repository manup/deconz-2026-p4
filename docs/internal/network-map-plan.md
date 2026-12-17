# The web app's network map

The owner, 2026-11-26: "after this is done I'd like to extend the webapp with a network
map, similar to @../phoscon_analyzer/ but more in tsyle of http://192.168.40.27:5555/v21/
(the fake map here looks better with the nice animations), after step 4 is done plan this,
we likely need to expose neighbors / childs via /devices/<uuid>/neighbors and also some
lean optional websocket events for rx/tx aps requests. where delivery can be
enabled/disabled so we only receive them when needed".

## 1. The two references

- **Phoscon Analyzer** (`~/src/phoscon_analyzer`, `src/viz/`): a canvas, a force layout of
  every node a sniffer hears; a unicast `src → dst` link pulls its ends together and
  flashes yellow on each frame, then fades to grey; click a node for its links; pan and
  zoom. Its links are what was heard, MAC hop by MAC hop.
- **The v21 page's map** (`/v21/`, "the network as a map"): a small SVG, nodes drawn as
  circles with name and address, the coordinator in the accent colour, routers filled,
  end devices hollow; nodes and links fade in hop by hop from the coordinator; a packet, a
  dot, travels a link in 700 ms and the receiver flashes a widening ring; a link touched
  in the last 900 ms is drawn in the accent. It is fake: fixed positions, random traffic.

The map takes the second's look and motion and the first's truth: real nodes, real links,
real frames.

## 2. What the page shows

A **Network** page beside Stats and Devices, in the page's design (`webapp-plan.md` §5):

- every device of the model, the coordinator at the centre, or at a plan's gateway mark
  (below, 2026-12-01); a router a ring, an end device a triangle (below, 2026-12-02),
  one not heard in this run dashed, a device that does not answer grey with its state
  "unreachable" in the error's red (2026-12-02); name and short address beside
  each;
- its links: a router's neighbours as their tables say (with their LQI as the line's
  weight), an end device to its parent;
- laid out by hop from the coordinator, as the v21 map orders its fade-in, settled by a
  small force pass so labels do not collide, positions kept across snapshots so nothing
  jumps;
- with frames switched on, each APS frame received or sent a dot along the link from
  sender to receiver, the receiver's ring flashing, as v21 animates its fake traffic;
- a node chosen: its neighbours, LQI, last heard, frames in and out.

No library: SVG and the page's own modules, as every view is.

## 3. The data

**Neighbours.** Who is next to whom is in each router's neighbour table, which ZDP's
Mgmt_Lqi_req (cluster 0x0031) reads in pages of three, and the coordinator's own, which the
stack keeps (its link status costs and LQI). p4 has neither yet:

- a ZDP codec of Mgmt_Lqi_req and _rsp (`zdp_codec`), and a device-layer round that asks
  each reachable router, and the coordinator, in turn, at a slow pace (proposed: one
  router a minute, a table read whole page by page), kept in memory, not in zll.db;
- the coordinator's own table the same way: phoscon_zbstack's device object answers
  Mgmt_Lqi_req itself, and a request to 0x0000 goes through its APS loopback, nothing on
  air (v0.7.1, `zdo.c`, its `caseStackRequestsToItselfAreLoopedBack`; phoscon-zbstack,
  2026-11-26). Its records carry no link status costs; an accessor for those is asked of
  that project only if the map needs them;
- children: the network's own table (`net_child`), and each end device's parent from the
  tables read.

Served as **`GET /api/<key>/devices/<uniqueid>/neighbors`**, p4's own, a draft for comment
as the commands are: a list of `{uniqueid, nwk, relationship (parent, child, sibling,
previous child, other), type (coordinator, router, end device), lqi, depth, lastread}`.
For the page one call for the whole map is cheaper than one per device: either
`GET /api/<key>/devices/neighbors`, or the snapshot of `/stats` carries the links (the page
reads the snapshot already, with no key).

**Frames.** The zigbee actor sees every APS indication and confirm. An event each, lean:
`{"e": "aps_ind"|"aps_req", "src", "dst", "cluster", "lqi", "t"}`, addresses as short
hex, on a stream of its own (as the requests' is), never on deCONZ v2's. Delivery only while
asked for, and at most so many a second, the rest counted, so a busy network does not flood
the page or the core thread.

## 4. Steps

1. Mgmt_Lqi: the codec, the round, the table in memory, its suites against simulated
   routers.
2. The coordinator's own table, by the same request to 0x0000 (folded into step 1).
3. `…/neighbors` (and the whole map's call or the snapshot's links), with their tests and
   parity rows.
4. The frames stream, its switch and its rate.
5. The Network page: the layout, the motion, the chosen node; previewed with
   `webapp_preview.py`, its motion off under `prefers-reduced-motion`.
6. Docs: the API page, the web app module page, the coverage page.

## 5. Decided

The owner, 2026-11-26:

- On one call for the whole map: "not at all, since such request bodies dont scale". The
  page asks `GET …/devices/<uniqueid>/neighbors` device by device, as it draws them, and
  keeps what it has; the snapshot carries no links.
- On switching frames: "there is only one websocket. and on it a command to turn aps events
  on/off can be send from a client". So the frames go on deCONZ v2's stream, the one socket,
  and only to a socket that asked: a client sends a command on its socket (proposed
  `{"aps": true}`, `{"aps": false}`), and that socket alone gets them from then on. The
  http actor passes a socket's text frames to its handler and keeps, per socket, which
  kinds of event it takes; a deCONZ v2 client, which asks for nothing, gets none of them.
  The zigbee actor makes no frame event while no socket asked.
- On the Mgmt_Lqi round: "Slow, always": one router a minute in the background.
- On step 5 before step 6 (2026-11-26): "Don't do the docs for now, first we need a working
  implementation", and of later steps, the map is to show more of each device, its state
  (a temperature and the like) among it.
- On the page as built, 2026-11-26: "on the map page we don't need any prose", and "when
  I click on a device like light or sensor, that the status and controls can be seen,
  this should be less a view like the analyzer shows but more a user friendly view". So
  the map has no lead, note or hint, its key a word or two a mark; a chosen device's
  panel shows its state and its controls first, its addresses, hops and neighbours
  folded below them.

- On moving nodes, 2026-11-26: "in the @../phoscon_analyzer/ I could also reposition the
  nodes and they had this sticky bit once done which could also be reverted so it
  automatically positions, I really liked that. in the zll.db there is already table for
  node position which we could use for that. also it would be good to not shorten node
  names with ... when clicking in a empty area on the map a selected node should be
  deselected". So a device's node dragged is pinned where it is dropped, the others laid
  out around it, kept in `device_gui` (`db-parity.md`) through p4's own
  `…/devices/<uniqueid>/position` (`http-parity.md`); the panel's Place automatically
  lets it go. deCONZ v2's GUI never reads `flags`, so a bit of it marks a pin, and a node its
  GUI moves is placed by the map again. The coordinator stayed at the centre, as it is no
  device of the model; on a plan, at its gateway mark (below, 2026-12-01); since
  2026-12-01 it is moved as a device is (below). Names are drawn whole, the drawing fitted to them; a press on the
  map beside the nodes lets the chosen go. The places are read before the map is first
  drawn, so a pinned node comes in where it was put; the snapshot does not carry them, as
  it is held within one slot.

- On the map's text and its APS line, 2026-11-26: "note text within the map should not be
  selectable. lets also remove the row above the map which starts with "APS TRAFFIC"
  including the button (the events are automatically enabled when on the map tab).
  Under "The network" remove the last two in no tables and tables read entries. (when no
  node is selected). Instead we can show Zigbee channel, panid and extended panid". So
  the map's text is not selectable; there is no APS line, counts or pause: the page's
  socket asks for the events while the map is shown; with no node chosen the panel shows
  the devices, routers and end devices, then the channel, the PAN ID and the extended
  PAN ID, which the snapshot's status carries (`extpan`).

- On what a node says under its name, 2026-11-27: "for devices like sensors or lights I'd
  rather see the state (temperature, on/off, ...) instead of the NWK address under the
  device name". So a device's node shows its state in a few words (`values.js`,
  `deviceSummary`): at most two values, a measure by its value and a yes or no by its word,
  a light that is off only "off", its colour and battery left out unless nothing else is
  there, an alarm that went off in ochre; refreshed with each snapshot. The coordinator and
  a device that gives no value keep their network address; the address stays in the node's
  title and in the panel's network part.

- On graphics on the map, 2026-12-01: "for now the current node position is used, we will
  also add options to show just the generic node icon (as we have currently) in the device
  details on the right side we can draw also the actual graphics". So a floor plan is the
  map's ground, the nodes where the map places them; a node drawn as its device's graphic
  or its mark, as chosen; the panel drawing the chosen device's graphic
  (planned).

- On the plan and the map, 2026-12-01: asked what stays in sync when a device is moved on
  the plan, the owner chose "One place, map and plan": each device has one place, the map
  drawn over the plan, a device dragged on the Plan where the Map shows it and back, kept
  in `device_gui` as the pins are, the packets drawn alike on both; and "the background of
  the plan should be transparent so basically page background (also on the map)". So with a
  plan the map's frame is the plan's, a device bound to an instance of it placed there
  unless pinned, and the coordinator where the plan's gateway mark is rather than at the
  centre; the map's ground is the page's.

- On the map's marks, 2026-12-01: "on the map don't show the pins these are a bit
  distracting with little value. another thing on the map some labels seem to have
  shadows, remove the shadows since they look blurred". So a pinned node is drawn as any
  other, its pin told in its panel alone; a label has no halo.

- On the map's ground, 2026-12-01: "lets not show the floor plan on the map site for now".
  So the map is drawn on the page's ground alone; the plan still gives the places, a bound
  device at its mark and the coordinator at the gateway mark, the same on both pages.

- On the packets, 2026-12-01: "the sending of packets between nodes now looks way too
  cartoonish and bold, that was better before we started with the graphics feature
  branch". The map's units became a plan's centimetres, so a room's few metres were
  magnified to fill the frame, the dots, rings, links and names with them. So the map is
  never drawn larger than a pixel a unit, its nodes and packets at their own sizes; the
  plan's packets are the map's, a small amber dot edged in ink.

- On the coordinator's place, 2026-12-01: "the coordinator should also be a device and
  moveable, in my view it currently sits at a unfortunate position and I can't position it
  to proper place". So the coordinator is dragged, pinned and let go as a device is, on the
  map and on the plan's gateway mark, by `…/devices/<its uniqueid>/position`
  (`http-parity.md`), its place kept in its own `devices` row's `device_gui` row
  (`db-parity.md`). Pinned, it is where its user put it, the rings about it; let go, at
  the gateway mark, else the map's centre. `/devices` still does not list it, as deCONZ v2's
  does not.

- On the links and the nodes' marks, 2026-12-02: "on the map tab in light mode the lines
  between nodes are too dark and distracting. in dark mode this looks better. also lets
  have routers be represented by circles (not filled) and end-devices by triangles". So
  the links have a colour of their own, `--line`, lighter than a hairline in light mode
  and as before in dark. A router is a ring, an end device a triangle, both hollow; the
  coordinator stays an amber disc, and a node of no known type, a hollow ring before,
  is a small square, so that no ring is two things. Then, the same day: "I like the look
  of the circles and triangles, but the lines are still too dark eye balling they are at
  0.6 brightness but should be 0.75". So `--line` in light mode went from `#d6d4ce` to
  `#e0dfda`, its difference from the page 37.5 % less. And: "when I select a node, the
  neighbor links go really dark and remaining links lighter, I'd prefer when the neighbor
  links would just stay as they are since the other lighter links now already show that
  they are not related". So a chosen node's links keep their colour; the others fade.
- On letting a pin go, 2026-12-02: "lets also remove the place automatically on the map as
  would only cause confusion on the plan". A device has one place, the map's and the
  plan's, and a pin let go on the map would send its mark on the plan back to its file's
  point. So the panel has no Place automatically, nor its "Pinned" line, on either page; a
  node once dragged stays pinned and is moved by a drag. `PUT …/position` with `pinned`
  false stays in the REST API. And: "the rename button should also be a suitable symbol":
  a pencil, as the close is a cross.
- On the map's places, 2026-12-08: "lets also change our webapp map here the node positions
  are shared with the ones from plan. let for now have the map only auto position the nodes
  with no pinning, the plan should still use pinning as before." So the map lays every node
  out about the coordinator: it reads no pin and no plan's place, and a node is not dragged.
  The Plan keeps its pins in `device_gui` as before; the records above of one place, map
  and plan, hold for the plan alone until the owner says otherwise.

So step 4 of §4 becomes: the socket's commands (the http actor reading a client's text
frames, a socket's event kinds), the frame events on deCONZ v2's stream to the sockets that
asked, their rate.

## 6. Where it stands

Step 1 built 2026-11-26 on `feature/network-map`: the codec (`zdp_codec`), the table
(`model_neighbor`, 512 records), and the round (`zdp_mgmt_lqi`, its own module since 2026-12-17): the coordinator by
0x0000, then each router the model holds as reachable with a node descriptor of a router,
one table a minute from 30 s after the network is up, a page awaited 10 s, a table of at
most 64 records. Its requests carry a fifth tag kind, which took a bit of the step's. A
failed read keeps the table before and does not count against the device's reachability,
which stays the reads' and the frames' heard. Run in `sim.model` against real stacks:
phoscon_zbstack answers by R23, so a router beside the coordinator is a sibling, not a
child, and a page holds at most two records.

Step 3 built the same day: `GET /devices/<uniqueid>/neighbors` (`http-parity.md`, the API
page). On the bench (c42c387) the coordinator's table came by loopback 30 s after the start,
and the real routers' one a minute after another: the LEDVANCE plug's, the two IKEA bulbs',
the GU10 naming the plug its parent; an absent repeater fails its turn and costs a minute.

## 7. Step 4, the design

The owner, 2026-11-26, of the design below: "yes build it, we'll make a review later on".

- **The command.** A client sends `{"aps": true}` or `{"aps": false}` as a text frame on its
  deCONZ v2 stream socket. The http actor hands a whole, unfragmented text frame of at most
  128 octets to its site's handler (a new `HTTP_M_SOCKET_TEXT`: the socket's id and the
  text); a longer or fragmented one is ignored and counted. The handler parses it and
  answers with the socket's kinds of event (`HTTP_M_SOCKET_KINDS`: its id and a mask). The
  http actor keeps the mask per socket, 0 when the socket opens.
- **Who wants frames.** The http actor tells the handler whenever the union of its open
  sockets' masks changes, closes and expiries included, so the count can never leak. The
  rest actor passes "frames on" or "frames off" to their producer only on those changes.
- **A droppable kind of event.** Today a queued event must arrive, and a socket whose queue
  is full is closed. Frames get a third kind, `HTTP_MSG_EVENT_DROPPABLE`, sent only to
  sockets whose mask asks for it. It is queued while the socket's queue is under half full
  and the store keeps a reserve for deCONZ v2's events; otherwise it is dropped and counted,
  and the socket is never closed for it. So a burst of frames can't push out a `changed`
  event or drop the client that asked.
- **The producer: the core actor, not the zigbee actor.** It already sees every indication
  (rx, with its LQI) and every request the model sends with its confirm (tx). So no new
  message from the zigbee actor is needed. The cost: frames the stack answers itself (its own
  ZDO, NWK commands) are not shown. The core actor sends batches of frames to the rest
  actor at most every 100 ms and at most 20 frames a second, and counts the rest; the
  rest actor writes one event per frame.
- **The event:** `{"t": "event", "e": "aps_ind"|"aps_req", "src", "dst", "cluster",
  "profile", "lqi", "at"}`, addresses and ids as hex strings, `at` in ms since the start.
  "t" is already deCONZ v2's key for the message type, so the plan's "t" for the time becomes
  "at". A request sent carries `ok`, whether its confirm told it delivered. The event is
  named for the APS primitive, not "frame", and so needs no `dir` (the owner, 2026-11-26:
  "I'd prefer if we call "e" not frame but what it actually is, like aps_ind or aps_req").
- **Docs and figures.** The new messages go into `docs/architecture.md`, its figure and the
  http module page in the same commits, with the event on the API page.

Step 4 built 2026-11-26 as §7 has it: a request told once its confirm comes (in
`rest_aps` since 2026-12-17), the core actor's APS watch, `rest_aps` (the rate, the event, the command), the
http actor's socket texts, kinds and droppable events. A message of the actor model is at
least three octets, so the kinds wanted go as a u32. A socket's texts reach the handler at
most every 250 ms, the latest winning, as a LAN client could otherwise fill the core queue
with them; a frame's staleness counts from when it was kept, as a failed delivery's confirm
comes seconds after the send. On the bench (20cbd20) a WebSocket on `/`
that sent `{"aps": true}` got 65 frame events in the 45 s after the start, each sent one with
its delivery and each received one with its LQI; a socket that never asked got none, and none
came after `{"aps": false}` while the round went on. With the two fixes (4915973) a socket open for nine minutes got 62 frames received, 39 sent
and delivered and 39 sent and not, from the absent repeater, plug and example routers.

