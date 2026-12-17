# Architecture

deCONZ prototype 4 is one process. It runs a Zigbee network through a ConBee or RaspBee radio and offers the devices on it through a REST API and a small web app.

## Overview

The process is a handful of threads, each with its own job.

![Threads stacked as bands between what lies outside the process: clients on the LAN above, the radio and the database below, the device descriptions feeding in, indexed at start and each compiled when a device asks for it. Beside the io thread, the discovery thread answers SSDP and asks the REST API for the gateway's identity. The core actor on the core thread is highlighted: it holds everything known about the devices. Every arrow between threads is a message, named by its header; the only plain function calls are the REST API and the stats page reading the core actor, on its own thread. The platform layer runs under every thread, POSIX on one side and a Windows stub on the other.](images/overview.png)

Each thread owns what it talks to, and threads only exchange messages. Everything known about the devices lives in one place, the core actor.

## Modules

Each module is a library that links only the modules below it.

![The modules in rows, each linking only the rows below it, with the vendored libraries beside the modules that use them. One rule, above the platform row, is the only place where src/ reaches the system, and the only place the code splits per OS.](images/layers.png)

**app** is the program itself. It reads the options, decides which actors run, and starts and stops them. Between the start and the stop, main only waits for a stop signal.

**rest** is the REST API. It runs on the core thread and reads the devices straight from the core actor, so there is no copy that can go out of date.

**webapp** feeds the web app its snapshots. The page itself is a directory of static files, read as it is asked for: p4's own, installed with the program, or one of your own named by `--http-root` ([guide](guides/custom-webapp.md)).

**core** owns the devices. It holds the model, apsde, the device layer, zcl_server, group, zdp_mgmt_lqi, schedule, rule and alarm, and it feeds them the network's messages and the time, so none of them has to deal with threads.

**device** decides what to do with a device: interview it when it joins, bind it, read it, and carry out REST commands.

**zcl_server** answers a device as the coordinator: its endpoint's servers, such as OTA, and the Default Response each frame is due.

**group** keeps each light's groups on the light. It sends Add Group and Remove Group, and reads a light's membership now and then. It also keeps a group's scenes.

**schedule** runs a client's commands at their times: once, on weekdays, or after a timer.

**alarm** runs the alarm system. Once armed by a code, it counts down its delays and goes into alarm when a device added to it fires.

**rule** runs a client's actions when items change as its conditions say.

**api_write** carries out every write of the REST API, such as `PUT /lights/5/state`, for a client's call and a rule's or schedule's action alike.

**api_state** finds in the core the light, sensor, group, scene, rule or schedule a path names, and reads the item a rule condition names. REST's GETs and the rules both read the core through it.

**api_path** reads deCONZ v2's API paths. It tells what a path such as `/lights/5/state` names for a given method, for REST and the rules alike.

**model** is the data about the devices, and what of it is saved in zll.db. It is plain data. It reports what changed and sends nothing itself.

**apsde** is the APS data service as the core thread uses it. Every request to a device leaves through `Apsde_DataRequest`, tagged with whoever waits for its confirm, and `Apsde_OnConfirm` hands each confirm back to that owner. `Apsde_OnIndication` reads each incoming frame's ZCL header once and hands the frame to each receiver in turn: the Mgmt_Lqi round, the device layer, group and zcl_server. It keeps the ZCL and ZDP sequence numbers and the count of requests not yet confirmed.

**zdp_mgmt_lqi**, in `src/zdp/` beside the codec, reads the neighbour tables, the coordinator's and each router's in turn, with Mgmt_Lqi_req.

**zigbee** runs one Zigbee network. It owns the Zigbee stack and the radio and knows nothing about devices. It saves the network's state in zll.db, so the network comes back after a restart. At every start of a kept network it moves its frame counter on past what the last run may have sent unsaved.

**zcl** and **zdp** turn frames into fields and back. zcl handles the Cluster Library's frames, which read, write and report a device's attributes and carry its commands. zdp handles the device profile's frames, which describe a device and bind it. Both keep nothing and send nothing.

**ddf** indexes the device description files at start and compiles one the first time a device needs it. A description says what a device is and how to talk to it, partly in JavaScript, which **js** runs.

**store** owns the one database connection. It has no tables of its own; each actor sends the work it wants done on the database.

**discovery** lets a client on the LAN find the gateway, by SSDP and `/description.xml`, on a thread of its own.

**graphics** keeps the graphic files, floor plans and device pictures. It checks each file as it is uploaded and keeps the library of them, which the REST API serves.

**http** handles every socket: HTTP/1.1 and WebSockets. It has no routes of its own and passes each request to the module that serves it.

**runtime** provides the actors: the threads they run on, the timer, and starting and stopping. It is built on the vendored actor service.

## Platforms

The radio is a ConBee I, II or III on USB, or a RaspBee on a UART.

## Seams

- **zigbee_msg.h**, core and zigbee0: data requests and permit-join go down; network state, how long joining stays open, confirms, incoming frames, joins and leaves come up. No Zigbee stack type crosses.
- **http_msg.h**, http and the handlers rest, stats and discovery: requests go to the handler and answers come back; WebSocket events go from the handler to http.
- **discovery_msg.h**, discovery and rest: discovery asks for the gateway's identity, and rest tells it.
- **store.h**, core, zigbee0 and rest to store: work on the database goes in, and the answer comes back once it is saved.
- **lifecycle.h**, the supervisor and every actor: start and stop go down; started, failed or stopped come back.
- **timer.h**, the timer to any actor: a timeout arrives as a message.
- **core_actor.h**, rest and stats to core: plain function calls on the core thread, the one seam that is not a message.

## Data flow

A REST command shows how the threads work together, from the client to the device and back.

![A sequence across five lifelines, from the REST client through http, the core thread and zigbee to the device. In the part marked now, the command goes in and its id comes straight back. In the part marked later, the frame goes out to the device, the device reports its new state, and the outcome reaches the client on a WebSocket. The client's two answers are highlighted: the id at once, the outcome later.](images/dataflow.png)

A command is answered as soon as the model has taken it. Whether it reached the device is known only when the device reports its new state, and the client learns that on a WebSocket.

## Principles

- **The logic stays pure.** zigbee, model and device know no threads, messages or clocks. The actors call them and pass in the time. Keep it that way, or the tests can no longer drive them by hand.
- **No heap.** Everything lives in static storage and arenas. Even SQLite and the actor service draw from fixed memory set aside at start.
- **Stay compatible with deCONZ v2.** zll.db uses deCONZ v2's own tables, extended but never migrated, so the same file works with both programs. The REST API writes JSON exactly as deCONZ v2 does, so existing clients keep working.

The first principle is what lets a unit suite drive the core. `unit.core` makes the same calls on a `Core` as the core actor, with its own time and its own sink.

![Two columns side by side. In the process, on the core thread: the core actor, with a message from its queue, calls Core_OnIndication and Core_Turn on the Core, the model, the device layer and the behaviours, highlighted, after Core_SetClock with both clocks read once per message from Pl_MonotonicMs; what the Core sends goes through the CoreSink out as messages, a ZIGBEE_M_APS_DATA_REQUEST to network 0. In a unit suite, with no thread at all: the test, with a frame it made up, makes the same calls with its own time, moved on by hand, and its own sink keeps what was asked, to check. The point: the Core cannot tell an actor from a test.](images/arch-pure.png)

## Related docs

- [internal/coding-rules.md](internal/coding-rules.md): the coding rules
- [internal/http-plan.md](internal/http-plan.md) and [internal/webapp-plan.md](internal/webapp-plan.md): the http actor, the REST API and the web app
- [internal/ddf-commands.md](internal/ddf-commands.md) and [internal/ddf-js-survey.md](internal/ddf-js-survey.md): device descriptions, their commands and their JavaScript
- internal/*-parity.md: how each part compares with deCONZ v2
- [internal/status.md](internal/status.md): what is built and what is not
