# webapp

## Overview

The web app is a page the process serves itself. It shows a live view of the running process: its memory, each layer's counters, the devices, and the APS traffic on the network. Whoever pastes a REST API key also gets controls: opening and closing joining, and switching, dimming or changing the colour temperature of a light.

![Four horizontal bands, one per place things run: the browser at the top, then the io thread, the core thread, and the threads that own the rest of the state. The left side is the read path: the page gets snapshots from the stats actor through /stats, with no API key, and the stats actor asks the other threads for reports. The right side is the write path: the page calls /api/<apikey>/ and the REST actor changes core's state. The two paths meet only there.](../images/webapp-overview.png)

The page reads snapshots, which need no API key. It writes through the REST API like any other client, so the web app adds no write path of its own.

## Parts

**stats actor** gathers a snapshot of the whole process when someone is waiting for one. It runs on the core thread and answers `/stats`.

**stats_json** turns a snapshot into the JSON the page reads. Its test fixture is that shape, so a change on either side shows up there first.

**The page** is `webapp/`, a directory of static files that an install copies next to the program. p4 reads it from `--http-root`, file by file as the browser asks, so an edit shows on the next reload. A web app of your own takes its place by the same option ([guide](../guides/custom-webapp.md)).

**live** is the page's only link to the process. It keeps a WebSocket on `/stats` open, and falls back to polling when sockets can't get through, as behind some proxies.

**state** folds each snapshot into the page's state and works out what the views draw. It never changes a state in place, so a view can tell what changed.

**views** draw the state: the Map, the Plan, the Devices and the Stats pages. Only the page on screen is redrawn. The Map lays every node out itself, about the coordinator. On the Plan a device bound to the floor plan sits at its mark, a device dragged is pinned where it is dropped, and both pages play the APS traffic between the devices. A pinned device the plan has no mark for is drawn at its pin with a mark of its type; one neither marked nor pinned is listed above the Plan's rooms until it is dragged onto the plan.

**api** is the page's REST client. It keeps the pasted API key in the browser and forgets it once the API refuses it. The device table draws a control only for a command the REST API says the device takes.

## Interface

The page is a client of `/stats` and of the REST API, as the Overview shows. On the process side, the web app is the http actor's handler for `/stats`, and its files are its site's web root.

## How it works

### A snapshot

The page gets a snapshot of the whole process about once a second. The stats actor gathers it from the threads that own each part, and one snapshot reaches every page that waits for it.

![A sequence diagram with four lifelines: the page, the http actor on the io thread, the stats actor on the core thread, and the other owners, the store and network 0. The page opens a WebSocket on /stats. Then, in a loop while a socket is open: the http actor lends the stats actor a place for the next frame. The stats actor waits until one is due, asks the owners for their reports, and each owner answers with a copy made on its own thread; this report is highlighted. An owner that answers too late is shown with its last report, marked not answered. The stats actor reads the model, DDFs, atoms and runtime itself, writes the snapshot as JSON into the http store, and sends it to the http actor as the latest event, which replaces the one before. The page gets it as a frame, and a slow socket skips to the newest. Below, as the alternative, the page polls GET /stats, which joins a round under way or starts one and is answered with the same snapshot.](../images/webapp-snapshot.png)

Nothing is gathered until someone waits for a snapshot, so a process with no page open does no work for the web app. A timer of the web app's own would gather snapshots nobody reads. One round answers everyone waiting, sockets and GETs alike.

### A round

A round asks each owner for its report and waits only a short time for the answers. An owner that answers late doesn't hold the page back. Its last report stands in for it.

![Lanes over three seconds: the stats actor's rounds, the reports of the store, network 0 and the http actor, and the frames to the page. The first round asks the three owners, all report within a few milliseconds, and its frame goes to the page. A second later the next round starts; network 0 does not answer, so the round, highlighted, waits 250 ms and ends with network 0's last report, marked not answered; its late report comes after and is kept for the next. A second after that frame the next round starts and ends at once. A GET of /stats then starts a round of its own, whose snapshot also goes to the socket.](../images/webapp-rounds.png)

### The link

The page uses a WebSocket wherever it can get one. When sockets fail, it asks whether p4 is up at all, and polls if a proxy is what stops the sockets.

![A state machine of five states: connecting, the initial state; open, a frame each second; closed, waiting to try again; GET /stats, asking whether p4 is up; and polling, highlighted, a GET each second. A socket that opens leads to open and sets the failures back to 0. One that closes leads to closed. One that never opened leads to closed with one more failure. From closed the page asks a socket again after 1 s, or 2 s after one failure. After two failures it sends the GET instead: answered means a proxy drops the upgrade, and the page polls for good; not answered means p4 is down, and a socket is asked again in 5 s.](../images/webapp-live.png)

### A control

A control writes through the REST API like any other client. The answer comes at once, but what the device did comes later, in a snapshot.

![A sequence diagram with four lifelines: the page with an API key held, the core thread with the REST actor and the model, the stats actor, and the device over the network. First, once for each interviewed device, the page asks the REST API for the device and for each sub-device's commands, and gets on, off, bri and ct with their ranges; a control is drawn only where a command is offered. Then a slider is let go: the page POSTs the command and gets back only that it was taken. An amber bar on the page's lifeline shows that from here the page holds the value it asked for. The core thread sends the command to the device, the device reports the new brightness into the model on the core thread, the stats actor reads the model in its next round, and the next snapshot carries it to the page, which lets the hold go and shows what the device reported. If no report comes for a while, the hold lapses and the reported value shows. Below, joining works the same way: a PUT of /config permitjoin, and the next snapshot says joining is open and how long it stays open.](../images/webapp-controls.png)

The REST API's answer only means the command was taken. A control shows what the device last reported, and the hold covers the time in between, so a light that reports late doesn't make the slider jump back.

A hold ends in one of two ways: the device reports the value asked for, or no report comes for a while.

![Two panels over twelve seconds, each with the brightness slider at one moment above a chart of what the control shows, a solid line, and what the device reported, a dashed line that steps at each snapshot a second apart. The light moves: the slider is let go at 80 % at 1 s while the device reports 20 %; the control holds 80 %, a faint mark on its track at the device's 45 %, while the reports climb to 45 and 70 and reach 80 at 5 s, where the hold, highlighted, is let go. No report comes: the control holds 80 % while the device stays at 20 %, and after 10 s the hold lapses and the control shows 20 %.](../images/webapp-hold.png)

## Rules

- `/stats` needs no API key, so a snapshot never carries an API key, a network key or a link key.
- The page calls the REST API on the host and port it was loaded from, the one port both share.

## Testing

- `node --test webapp/test/` runs the page's suites without a browser. ctest runs them under the label `webapp` when it finds Node.
- `unit.stats_json` checks the JSON against `test/fixtures/webapp/snapshot.json`, the shape the page reads.
- `audit.webapp` checks the page's rules a machine can check, such as no eval and nothing loaded from another host.
- `python3 -I test/tools/webapp_preview.py` serves the page with made-up values and a stand-in REST API that takes the API key `PREVIEWKEY01`. It has no WebSocket, so the page polls.

## Related docs

- [http](http.md): the http actor, its sites and the WebSocket.
- [rest](rest.md): the REST API the controls call.
- [devices API](../api/devices.md) and [config API](../api/config.md): the calls behind the controls and joining.
- [model](model.md): where the devices and their values live.
- [runtime](runtime.md): the actors and queues the stats actor runs on.
- [Make your own web app](../guides/custom-webapp.md): a web app of your own in this one's place.
- [webapp-plan](../internal/webapp-plan.md): the web app's plan.
