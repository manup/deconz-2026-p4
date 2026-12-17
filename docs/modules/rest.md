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

**rest_lights_api** and **rest_sensors_api** answer `/lights` and `/sensors` as deCONZ v2 does; **rest_lights** and **rest_sensors** write a light or a sensor from its sub-device's items. **rest_resource_json** holds what every deCONZ v2 resource's object shares: its keys, their order, its etag and its event. **rest_id** reads, writes and orders deCONZ v2's ids as text. **rest_resourcelinks** writes `/resourcelinks`' objects, each link's JSON as the model keeps it.

**rest_aps** keeps the APS indications and requests waiting for their events, at most 20 a second, and writes each one's event. It needs no threads either.

**rest_events** keeps the events waiting for the http actor, oldest first, and counts those it drops: the oldest when 32 wait, one waiting longer than 10 s. One the same as the newest waiting is left out. It needs no threads either.

**rest_socket** reads a socket's command, `{"aps": true}`, `{"graphics": true}` or `false` to stop, and keeps each socket's kinds of event.

**rest_graphics_api** answers `/graphics` from the graphics module's library: the list, a file sent from where it lies, an upload checked before its body is read, a delete; and makes the event of each file put or removed.

## Interface

The Overview shows each neighbour and what goes each way. A REST client can get an API key, read and delete the devices, send them commands and open joining. A WebSocket on `/api/<apikey>/devices/requests` tells the client when each request is done; one on any other path is deCONZ v2's event stream.

## How it works

### A request

Every request crosses from the http actor to rest_actor and back as two messages.

![A sequence with five lifelines from left to right: REST client, http actor, http store, rest_actor and core_actor. The client sends a GET for a path under /api/<apikey>/ to the http actor. The http actor passes it to rest_actor as HTTP_M_REQUEST, with the body in a slot it lends until the answer. rest_actor routes the path, checks the API key (an unknown API key gets 403) and calls the resource. The resource reads the model with a plain call to core_actor. rest_actor writes the answer's JSON straight into the http store; this step is highlighted. It then sends HTTP_M_ANSWER back with the status and the answer's id, which also returns the slot. The http actor copies the answer out of the store in pieces, lets it go, and sends 200 and the JSON to the client.](../images/rest-request.png)

The answer is never copied between threads. rest_actor writes it into the http actor's store, however long it is, and sends back only its id.

### Routing

Before a resource sees a request, rest_actor asks a few questions of its path and its API key. Nearly every request passes them all and reaches a resource's call.

![Five questions asked top to bottom, each with an exit to the right to its answer and the other way down to the next. Is the path under /api? If not, 404, resource not available. Is it /api itself? Then a POST makes an API key, for a request from this host as localhost, or while the gateway is unlocked; else 403. Is its API key known? If not, 403, unauthorized user, but a GET of the config gets the basic config. Is it the API key alone, a GET? Then the full state. Is it a resource of the table? Then its call, highlighted, where nearly every request goes; if not, 404.](../images/rest-route.png)

### A call of a deCONZ v2 resource

The paths deCONZ v2 has, `/lights`, `/sensors`, `/groups`, `/rules`, `/schedules` and `/resourcelinks`, all go through one dispatch. A write goes through api_write, the same code that carries out a rule's action or a schedule's command, so a write does the same whoever sends it.

![Callers on the left, a REST call and, below it, a rule's action or a schedule's command, both routed by ApiRoute_Of to the path's kind and id. A GET goes to ApiState_Find, which finds the object in the core, and the resource writes its JSON, 200; an object not there is resource not available. A write goes to ApiWrite_Call, highlighted, which carries it out as deCONZ v2 does: its effects go to the sink, the core's calls, and its answers to RestApi_WriteAnswers, which writes them as a list of successes and errors; an action takes only whether it is 200.](../images/rest-call.png)

`/devices` and `/graphics` don't use this dispatch. They answer their calls themselves.

### Change events

deCONZ v2's event stream tells a client when a light, a sensor or a group changed. rest_actor doesn't write an event for each item set. It marks the part that changed and tells it once the core's message is done, so items set together make one event.

![Three items set in one core message, state/on, state/bri and state/ct of light 3, all mark one entry, highlighted: light 3, part state. Once the message is done, REST_M_CHANGES, queued behind it on the core queue, tells each part marked: light 3's state, and the state of group 5, which light 3 is in. Each event's text is asked whether it is the same as the last told of its part: if not it is queued, sent when a place is lent; if so it is left out, as it says nothing new.](../images/rest-changes.png)

A device's lights and sensors added while joining is open, and those of a device deleted, are told at once, as deCONZ v2 tells them.

### Handled events

A client that sends commands can open a WebSocket on `/api/<apikey>/devices/requests`. It then hears when each request it started is done.

![A sequence with four lifelines: WebSocket client, http actor, rest_actor and core_actor. First the client opens a WebSocket on /devices/requests. The http actor passes the upgrade to rest_actor, which answers 101 and puts the socket on the requests stream. The http actor then lends a place for the next event. In the first case, a request ends: core_actor tells rest_actor with a plain call, rest_actor writes the event as JSON at once, sends it into the lent place for the requests stream, and the http actor sends it to the client and later lends the next place. In the second case, a POST of commands arrives and asks core_actor for them. Because it repeats the items of an open request, the open one is replaced and its handled event arrives in the middle of the answer; this event is highlighted. rest_actor writes it and keeps it, finishes the answer, sends the event that waited, and then sends the answer with the new request's id.](../images/rest-events.png)

An event is written as soon as the model reports it, because the request is gone after that. The http actor takes one event at a time, so the others wait in rest_actor.

### Which socket gets which events

Each WebSocket gets only the kinds of event it is for. The path it opened on decides most of them, and a command from its client adds p4's own kinds.

![A grid: four WebSockets as rows, four kinds of event as columns. A socket on /devices/requests gets every handled event and nothing else. A socket on any other path is deCONZ v2's stream, for which no API key is asked: it gets every change, changed, added or deleted, and nothing else. The same socket after its client sent {"aps": true} also gets the APS events, and after {"graphics": true} the graphic files' events; these two cells are highlighted as p4's own kinds, sent only once asked.](../images/rest-streams.png)

p4's own kinds go only to a socket that asked for them, because a deCONZ v2 client, homebridge-deconz among them, doesn't know them. APS events are droppable, and the graphic files' events are queued.

A client on deCONZ v2's stream that sends `{"aps": true}` gets an event for each APS indication the model receives and each APS request it sends, for the web app's network map. core_actor hands rest_actor these only while a socket wants them. At most 20 a second become events, sent after any events that must arrive, and only while the store has room to spare. The rest are dropped and counted.

## Rules

- rest stays on the core thread. Its resources call core_actor directly; on any other thread that is a data race.
- Every request gets exactly one answer, even an error. The answer also hands back the body slot the http actor lent.
- Answers and errors keep deCONZ v2's JSON, because existing apps parse it.
- p4 only adds rows to the `auth` table and keeps deCONZ v2's columns, so deCONZ v2 can still read the API keys.
- An API key is made only for a request from this host whose Host is `localhost` or `127.0.0.1`, or from any host while `PUT /config`'s `unlock` holds.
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
- [zigbee](zigbee.md): where commands go after the model.
- The headers in `src/rest`, with `http_msg.h` and `http_store.h` in `src/http` and `core_actor.h` in `src/core`.
