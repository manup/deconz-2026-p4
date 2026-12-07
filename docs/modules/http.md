# HTTP module

## Overview

The http module is p4's web server. It serves the web app and the REST API on one port, over HTTP/1.1 and WebSockets. It owns the sockets and the protocol. What a request means is up to the actor that answers it.

![Three columns: the io thread on the left, the core thread on the right, and two highlighted pieces of memory between them. Clients outside the module talk HTTP/1.1 and WebSocket to http_actor on the io thread. http_actor runs one http_conn per connection and answers a web root's files itself. Everything else crosses to a site's handler on the core thread, which is the stats actor for the web app and the REST actor for the API. Requests and answers cross as messages. A request's body goes over through a body slot, and answer and event bodies come back through the store, by id. The supervisor on the core thread starts and stops the module.](../images/http-overview.png)

Handlers never touch a socket, and the io thread never runs a handler's code. The two threads share only the body slots and the store.

## Parts

**http_actor** is the server. It watches every socket, sends each request to the right handler, and passes events on to the open WebSockets.

**http_conn** is one connection, as a state machine. It turns incoming octets into requests and answers into octets, but has no socket of its own, so tests can drive it by hand.

**http_parse**, **http_answer** and **http_ws** read and write HTTP heads and WebSocket frames for http_conn.

**http_store** holds the bodies of answers and events, of any length, in one fixed block of memory. A handler writes a body on its own thread, and the http actor reads it out on the io thread.

**http_events** remembers which event each WebSocket is sending and which is waiting, so a slow socket doesn't hold the others back.

**http_view** decides whether a request comes from this host.

**http_root** finds the file a request names under a site's web root, a directory on disk, and keeps the request inside it. It decodes the path once, refuses `..`, hidden names and other tricks, follows links only as far as they stay inside the directory, and makes each file's ETag from its number on the disk, its change time and its size.

**http_files** finds a file built into the program by its path, for the DDF layer's own files.

## Interface

A **site** is a handler, a web root, and the paths it takes. App setup describes three of them at start-up:

- The **web app**: its web root, the directory `--http-root` names, and the stats actor as its handler for `/stats` and the page's WebSocket.
- The **REST API**: no root. The REST actor handles `/api` and every path under it, and every path no other site takes.
- **Discovery**: the discovery actor, for `/description.xml`.

A site's own paths come first, so a file never hides `/api`, `/stats` or `/description.xml`. Then a GET or HEAD of a file of a web root gets the file, read from the disk as it is asked for. Anything else goes to the REST API.

A **handler** gets requests and answers each one. While its WebSockets are open, it is told when it may send the next event. When it accepts a WebSocket, it puts the socket on a stream, and each event goes only to one stream's sockets. That is how the REST actor keeps the sockets that asked for its events apart from the rest.

The **supervisor** starts and stops the module, and the **stats actor** also reads its counters.

## How it works

### A connection

A connection takes one request at a time. Every state but one has a deadline of its own, so a slow or silent client can't hold a connection for long.

![A state machine of six states. Top row, left to right: HEAD, a head in 10 s, the initial state; BODY, its body in 30 s; WAITING, highlighted, whose answer has no deadline here but the http actor's 504 after 2 s; SOCKET, frames, with a ping when idle 30 s. Bottom row: WRITING, sent in 30 s, and CLOSED. A head with a body leads to BODY and, all in, to WAITING; a head without one leads straight to WAITING. Answered, WAITING leads to WRITING, and once sent WRITING leads back to HEAD for the next request. A 101 leads from WAITING to SOCKET, and a close from SOCKET to CLOSED. From HEAD and BODY, a refusal, 400, 408, 413, 431, 501 or 505, leads into WRITING, its answer written by the connection itself, and WRITING then closes, after draining a body already begun. A note below adds that the handler keeps the body slot until its answer comes, however late.](../images/http-conn.png)

The connection reads nothing while a request waits for its answer, so pipelined requests are answered in order. A malformed or late request never reaches a handler.

### A request's way

A request for a file of a web root is answered on the io thread. Every other request crosses to its handler on the core thread and comes back as an answer.

![A sequence with four lifelines: client, http actor on the io thread, store, and handler on the core thread. It is split into three framed cases. First, a file of the web root: the client's GET is answered by the http actor alone, with a 200, or a 304 if the client already has the file. Second, any other request: the http actor lends a body slot and copies the body into it, then sends the handler a request with a tag, the slot and the path. The handler writes its answer's body into the store and gets an id back. It then answers with the tag, the slot, the status and the id, which gives the slot back. The http actor reads the body from the store piece by piece, sends it to the client, and lets it go once all of it is sent. Third, no answer in time: the client gets a 504, but the slot stays the handler's. Only the late answer, highlighted, frees the slot, and its body is let go unsent.](../images/http-request.png)

Files never leave the io thread. Everything else crosses to the handler and back as two messages, while the bodies wait in the slot and the store. A WebSocket handshake goes the same way: the handler accepts it by answering 101.

### The body slots

Each request at a handler holds a body slot until its handler answers. Slots are few, so a request that finds none free waits for one, behind any that wait already. Handlers answer in milliseconds, so the wait is short. A request that gets no slot in 2 s is answered 503 with `Retry-After: 1`.

![Four lanes, slot 0 to slot 3, over three seconds, and a lane of what the clients were answered. Requests a to h lend a slot each while their handler works. Request b's handler is slow: at 2.2 s, two seconds after it came, its client is answered 504, but its slot, highlighted, stays lent until the late answer at 2.9 s frees it. At 1.1 s all four slots are lent, so request h waits, shown as a dashed bar in the clients' lane, until e's answer frees slot 2 at 1.45 s. Then h takes slot 2.](../images/http-slots.png)

A slow handler costs its client a 504, but it must still answer, however late, because only its answer frees the slot.

### The store

The store's block of memory can't grow. So when a writer begins, the store makes room by sliding the live bodies down over the room let go.

![The store's memory drawn four times, chunks from its start. First, four live objects A, B, C and D, each with its id, the top above D. Second, B and D let go by their last readers: their room is not taken back yet. Third, a writer begins: D, freed at the top, is let go, C slides down over B's room and keeps its id 5, and all the room above C, highlighted, is the writer's. Fourth, the writer commits five chunks as E, id 11.](../images/http-store.png)

### Events to the WebSockets

An event reaches the WebSockets in one of three ways, chosen by what its clients need. The REST API's events must all arrive, so a socket that falls too far behind is closed. The web app only needs its newest snapshot, so a slow socket simply skips the old ones. A droppable event is for a client that asked for it and can do without some.

![A handler on the left exchanges two messages with "the place lent": the http actor tells it to send the next event, and the handler sends one event into that place. From there the path forks into three highlighted kinds. A queued event, which is the REST API's kind, goes into every socket's own queue and is sent oldest first. A socket whose queue is full is closed. A latest event, which is the web app's snapshot, replaces the last. Each socket holds the one it is sending and the newest waiting. A socket that keeps up just sends the newest. A slow socket is still sending an old one, while the one waiting has been replaced twice, so it skips ahead. A droppable event, the map's APS events, goes only to a socket whose client sent {"aps": true}; once that socket's queue is half full, the next is dropped and the socket stays open. A socket whose client did not ask gets none.](../images/http-events.png)

A handler sends one event at a time, and only when the http actor asks for it. A text frame a client sends on its socket goes whole to the handler, at most one every 250 ms, with the latest winning, so no client floods the handler's queue. From it the handler names the kinds of event the socket takes. The http actor tells the handler whenever the kinds any socket takes change, so the handler makes no event nobody wants.

### Bodies to files

A site may name the requests whose bodies go to a file, as the REST API names a graphic's upload. It also names the most octets such a body may be, and a longer one is answered 413 at once. The head of such a request goes to the handler first and is held there, its body not read yet. The handler checks what it can, such as the API key, the name and the length. It then refuses the request, or takes it with the name of a new file.

![A state machine of seven states. Top row: HEAD, the initial state; HELD, its head at the handler; STREAM, into its file within 120 s; WAITING, its body in the file, then answered as any request. Bottom row: WRITING, the refusal; DRAIN, highlighted, 2 s and 4 MiB at most; CLOSED. A PUT of a graphic leads from HEAD to HELD. Taken, with a 100 Continue, HELD leads to STREAM, and all in and synced, STREAM leads to WAITING. Refused, with 400, 403, 413, 503 or 507, HELD leads to WRITING, and so does a body not all in time from STREAM, with 408 and its part file removed. A note beside the refusal says 413 and 503 mostly come from the http actor itself, before the handler sees the head. Sent, WRITING leads to DRAIN, and once all has come or the time is up, DRAIN leads to CLOSED. A note below says a refusal closes the connection only once the client can read it.](../images/http-held.png)

Once a body is all in its file, the file is the handler's. At most two bodies go to files at once, and a third is answered 503. A connection gone before its body's end removes its file.

An answer may also name a file in place of a body in the store. The http actor then sends the file in pieces, or answers 304 when the request names the file's etag.

## Rules

- A handler fills every event place it is lent, or gives it back empty. Until it does, its site's sockets get no more events.
- No message of the actor model may be shorter than three octets; a message of a single octet is refused on its way.
- A write to the store that has begun must be committed, even with nothing in it. The store takes one writer at a time.
- A body in the store is reached by its id, never by a pointer kept across calls, because freeing room moves the bodies.
- Each body is let go exactly once: by the http actor once it is sent, or by the handler if its answer never got out.
- The web app's handler takes only its one exact path, so a new path for it is a file of its root, or the REST API's, unless the site is changed too.
- A request never reads outside a web root: http_root refuses a path that could leave it and a file whose real path does, through a link too. Loosening either check is a security hole.
- A request counts as local only from the loopback address and without proxy forwarding headers. The REST actor hands out API keys to local requests without an unlock, so loosening this check is a security hole.

## Testing

```sh
cd build
ctest -R '\.http_'
```

This runs the module's unit, fuzz and integration tests. The unit tests drive the connection, the codecs and the store without a socket; integration.http_actor runs the whole actor against a client over loopback.

## Related docs

- [Architecture](../architecture.md): the whole process, its threads and how its actors talk.
- [rest](rest.md): the handler behind the API.
- The headers in `src/http`: `http_actor.h` for sites and setup, `http_msg.h` for the messages, `http_store.h` for the store.
