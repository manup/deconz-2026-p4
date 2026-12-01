# REST module

## Overview

The REST module is p4's REST API. It reads the model to answer HTTP requests, in the same JSON deCONZ v2 sends, so existing apps keep working.

![Three thread bands side by side, the core thread the widest, in the middle. rest_actor, highlighted, sits on the core thread with the supervisor above it and core_actor, which runs the model, at the bottom; between them are the module's helpers and its resources, which reach core_actor by plain calls to read the model and ask for commands. Everything outside the core thread is reached only through rest_actor's messages: the http actor on the left, which brings requests from REST clients over HTTP and WebSocket and takes answers and events back, and the store on the right, which reads the API keys from zll.db's auth table and writes new ones. zll.db is shared with deCONZ v2.](../images/rest-overview.png)

The module runs on the core thread, next to the model. So it reads the model with plain calls and keeps no copy of it. Everything on other threads it reaches by messages, and only rest_actor sends or takes them.

## Parts

**rest_actor** handles every message. It also holds the table of resources: to add one, write its call function and add a line to that table.

**rest_keys** holds the API keys in memory. They come from zll.db's `auth` table, and a new API key goes back there, so deCONZ v2 and p4 accept the same API keys.

**rest_api** is the contract between rest_actor and a resource. A resource gets a request and writes its answer. Errors that every resource can return are written here, once.

**rest_devices_api** answers everything under `/devices`: the devices, their commands, and the requests those commands start. **rest_devices** writes the JSON for it. It needs no threads, so tests call it directly.

**rest_lights_api** and **rest_sensors_api** answer `/lights` and `/sensors` as deCONZ v2 does; **rest_lights** and **rest_sensors** write a light or a sensor from its sub-device's items. **rest_resource_json** holds what every deCONZ v2 resource's object shares: its keys, their order, its etag and its event. **rest_id** reads, writes and orders deCONZ v2's ids as text. **rest_resourcelinks** writes `/resourcelinks`' objects, each link's JSON as the model keeps it. A path of `/lights`, `/sensors`, `/groups`, `/rules`, `/schedules` or `/resourcelinks` is routed by api_path's table of deCONZ v2's paths, and every call of one dispatched alike: a write carried out by api_write, which gives back deCONZ v2's answers for REST to write out, a GET of an object api_state finds answered by the resource's module from what the call reads, which the actor gathers once a call.

**rest_aps** keeps the APS indications and requests waiting for their events, at most 20 a second, and writes each one's event. It needs no threads either.

**rest_socket** reads a socket's command, `{"aps": true}`, `{"graphics": true}` or `false` to stop, and keeps each socket's kinds of event.

**rest_graphics_api** answers `/graphics` from the graphics module's library: the list, a file sent from where it lies, an upload checked before its body is read, a delete; and makes the event of each file put or removed.

## Interface

The Overview shows each neighbour and what goes each way. A REST client can get an API key, read and delete the devices, send them commands and open joining. A WebSocket on `/api/<apikey>/devices/requests` tells the client when each request is done.

## How it works

### A request

![A sequence with five lifelines from left to right: REST client, http actor, http store, rest_actor and core_actor. The client sends a GET for a path under /api/<apikey>/ to the http actor. The http actor passes it to rest_actor as HTTP_M_REQUEST, with the body in a slot it lends until the answer. rest_actor routes the path, checks the API key (an unknown API key gets 403) and calls the resource. The resource reads the model with a plain call to core_actor. rest_actor writes the answer's JSON straight into the http store; this step is highlighted. It then sends HTTP_M_ANSWER back with the status and the answer's id, which also returns the slot. The http actor copies the answer out of the store in pieces, lets it go, and sends 200 and the JSON to the client.](../images/rest-request.png)

The answer is never copied between threads. rest_actor writes it into the http actor's store, however long it is, and sends back only its id.

### Handled events

![A sequence with four lifelines: WebSocket client, http actor, rest_actor and core_actor. First the client opens a WebSocket on /devices/requests. The http actor passes the upgrade to rest_actor, which answers 101 and puts the socket on the requests stream. The http actor then lends a place for the next event. In the first case, a request ends: core_actor tells rest_actor with a plain call, rest_actor writes the event as JSON at once, sends it into the lent place for the requests stream, and the http actor sends it to the client and later lends the next place. In the second case, a POST of commands arrives and asks core_actor for them. Because it repeats the items of an open request, the open one is replaced and its handled event arrives in the middle of the answer; this event is highlighted. rest_actor writes it and keeps it, finishes the answer, sends the event that waited, and then sends the answer with the new request's id.](../images/rest-events.png)

An event is written as soon as the model reports it, because the request is gone after that. The http actor takes one event at a time, so the others wait in rest_actor.

### APS events

A client on deCONZ v2's stream that sends `{"aps": true}` gets an event for each APS indication the model receives and each APS request it sends, for the web app's network map. core_actor hands rest_actor each one while any socket wants them, and none while none does. At most 20 a second become events, sent after any events that must arrive, and only while the store has room to spare; the rest are dropped and counted.

## Rules

- rest stays on the core thread. Its resources call core_actor directly; on any other thread that is a data race.
- Every request gets exactly one answer, even an error. The answer also hands back the body slot the http actor lent.
- Answers and errors keep deCONZ v2's JSON, because existing apps parse it.
- Handled events go only to the requests stream. deCONZ v2 clients on the other sockets don't know them.
- APS events go only to the sockets that asked for them, as droppable events: a deCONZ v2 client never sees one.
- The graphic files' events go only to the sockets that asked for them, queued: a deCONZ v2 client, homebridge-deconz among them, never sees one.
- p4 only adds rows to the `auth` table and keeps deCONZ v2's columns, so deCONZ v2 can still read the API keys.
- An API key is made only for a request from this host whose Host is `localhost` or `127.0.0.1`.
- An API key is never logged.
- rest starts before the http actor and reports started only once the API keys are loaded. The other way round, the port opens with no API keys and every request is refused.

## Testing

```sh
cd build
ctest -R '\.rest(_|$)'
```

This runs the unit test of the pure parts, and an integration test that starts the store, the model, rest and the http actor and talks to them over loopback. The model's simulation test, `sim.model`, also checks a device's JSON against a simulated device.

## Related docs

- [/devices](../api/devices.md): the calls a client makes, with examples.
- [/graphics](../api/graphics.md): the graphic files.
- [model](model.md): the model the API reads.
- [http](http.md): the http actor and its store, on the other side of every request.
- [net](net.md): where commands go after the model.
- The headers in `src/rest`, with `http_msg.h` and `http_store.h` in `src/http` and `core_actor.h` in `src/core`.
