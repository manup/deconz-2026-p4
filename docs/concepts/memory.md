# Memory

## Overview

Every byte the program uses is reserved as static storage when it starts. The code never asks the system for more. Each thread owns its share and works only in it. Work that needs memory for a while borrows it from an arena and gives it back when it ends.

Data that crosses to another thread is copied into a message. Anything too big for a message is lent instead, and given back when the work is done.

## Memory configurations

A build is sized for one memory configuration, named by the RAM of the system it runs on:

| Configuration | For | Devices |
| --- | --- | --- |
| 32 MB | a board without Linux, such as an ESP32-P4, where p4 takes most of the RAM | 200 |
| 64 MB | a small Linux system, whose kernel and services keep a share | 256 |
| 96 MB | a Linux system with room for a large network | 512 |

`-DDECONZ_SYSTEM_RAM_MB=<n>` picks the configuration when the build is configured, 64 by default. `src/base/dc_sizes_<n>mb.h` holds what the configuration chooses: how large a network may grow and the large shares. `src/base/dc_sizes.h` derives the rest the same way for every configuration, and each module takes its limits from them.

## Memory sizes

The map shows all of the program's static memory in the 64 MB configuration, drawn to scale, and who owns each part.

![Two horizontal bars, drawn to scale. The top bar is all of src/'s static memory: the DDF arena, in amber, on the left, SQLite's hatched heap of the same size on the right, and a dashed segment between them, the rest, larger than either, opened up below. The lower bar shows the rest at its own scale, grouped by owner under brackets. The core thread's model and devices come first, with a thin amber sliver for the script scratch, and the table and reader of the DDFs it compiles. Next are the io thread's connections, its body slots, and the grey answer store. The runtime's queues and messages, in amber, and the atoms sit under a bracket for every thread. The start-up DDF index follows, and last comes everything else: zigbee, rest, log and the smaller parts. Each segment is labelled with its size.](../images/memory-map.png)

The DDF arena and SQLite's heap hold most of the memory. The DDF arena holds the DDFs devices asked for, each compiled once and then only read. SQLite's heap holds the database's pages. The shares the threads work in are small beside them.

## Forms

**Fixed tables** hold what the program knows: the devices, the network's requests, connections, log lines. A table has a fixed number of entries, set by a constant, and one owner that keeps it for the whole run. The atoms are the one exception. They are a table of names that every thread adds to, under a lock.

**Arenas** hold memory for work with a clear end. An arena hands out memory front to back and never frees a single piece. Work takes a mark when it starts and rewinds to it when it ends, which gives everything back at once. The runtime's arena holds the queues and messages. Messages are recycled, and the arena is kept until shutdown.

A DDF script run shows the pattern. The device layer takes a mark in its scratch arena, the run puts everything it makes there, and one rewind gives it all back.

![Three bars of the device layer's scratch arena, the size read from the code. In the first, a mark at the start of an empty arena: where the run begins. In the second, the run has taken tokens, values and strings front to back, highlighted, nothing freed one by one. In the third, the rewind has given all of it back at once, the arena empty again. A fourth bar shows a run that asks for more than is left: it gets 0, the refusal is counted, the run stops with an error, and the rewind still gives everything back.](../images/memory-arena.png)

The DDF arena is the exception to rewinding. It takes the generic items at start-up, then each DDF the first time a device asks for it, and keeps them until the stop. Only a DDF that doesn't fit is rewound.

![One bar of the DDF arena, its size read from the code, the parts not to scale: the generic items taken at start-up, then the DDF of a plug, of a switch and of a light, each compiled the first time a device asks for it, highlighted, then free room. A second bar shows a DDF that does not fit: its compile runs out of room, is rewound to its mark and left out, marked DDF_LOAD_FULL, and its refusal is kept so it is not tried again in this run.](../images/memory-ddf.png)

**A library's own heap** is a static block handed to SQLite at start-up. SQLite allocates and frees in it as it likes. Only the store thread uses it.

**Lent memory** goes from one thread to another for one piece of work. A body slot holds a request's body for its handler, the answer store holds an answer until it is sent, and a store job holds an actor's data while the store reads or writes it. The borrower reaches it by a slot number or an id. The owner doesn't touch it until it is given back.

![Two timelines, each with a lender's lane above a borrower's. A body slot: the io thread fills it with the body, lends it with HTTP_M_REQUEST, which carries the slot's number, and does not touch it while the core thread's REST actor copies it out and parses it, highlighted; HTTP_M_ANSWER gives the slot back and it is the io thread's again. A save: the core thread fills it with rows and items, lends it with STORE_M_JOB, which carries the job's address, and does not touch it while the store writes it in its job, highlighted; STORE_M_JOB_DONE, sent after the commit, gives it back. The point: lent memory has one owner at a time, and the messages carry a number or an address, never the bytes.](../images/memory-lent.png)

## In use

A REST request shows how memory passes from owner to owner. Each lifeline in the figure is a piece of memory, not an actor.

![A sequence whose lifelines are pieces of memory, not actors: client, connection on the io thread, body slot, REST actor on the core thread, model and devices, and answer store. A PUT arrives in the connection's buffer, and its body is copied into the body slot. The request message to the REST actor carries only the slot's number. The REST actor copies the body out and parses it into tokens, reads or changes the model's and devices' tables in place, and writes the answer as JSON straight into the answer store. The answer message carries the slot back and the answer's id; at that point the slot's bar, which shows how long it holds the request, ends and the slot is free again. The answer is copied from the store a piece at a time into the connection's own buffer and sent to the client. After the last piece the answer is let go, and the store's bar ends.](../images/memory-request.png)

A request's bytes go from one owner's memory to the next, and the messages between the threads carry only numbers. The slot is free again as soon as the handler answers, and the answer as soon as its last piece is sent.

## Limits

When a share is full, the new work is refused and counted, and the program goes on. Nothing in use is overwritten, and nothing grows.

- A full table refuses the new entry. A device that joins when the device table is full is not added. A log line that finds the ring full is dropped.
- An arena that runs out hands out nothing, and the work that asked for it ends. A script run stops with an error; a DDF that doesn't fit is left out.
- The queues are taken whole at start-up. If they don't fit the runtime's memory, the build fails or the program doesn't start.
- When SQLite's heap runs out, the job fails, its writes are rolled back, and the actor that lent it is told.
- A request that finds no body slot free waits for one, and gets a 503 if none is free within 2 s. An answer that doesn't fit the store is a 503 too.

The main shares report their size, use, peak and refusals to the web app's stats page, so a share running short shows up there first.

## Rules

- Reserve memory as static storage, sized by a constant. Never call `malloc`, and never put a large struct on the stack.
- Size a new share from what fills it, with room to spare. If it grows with the network or with the memory a system has, take its size from the memory configuration.
- Memory for one piece of work comes from an arena. Take a mark before it and rewind on every way out.
- Lend memory to another thread for one piece of work, and don't touch it until it is given back.
- When a share is full, refuse the new work and count it. Never overwrite what is in use.
- Report a new share to the stats page: its size, use, peak and refusals.

## Related docs

- [Architecture](../architecture.md): the threads, the actors and the principle of no heap.
- [http](../modules/http.md): the body slots and the answer store.
- [model](../modules/model.md): the device tables.
- [ddf](../modules/ddf.md): how a DDF is compiled into its arena when a device asks for it.
- [js](../modules/js.md): a script run in the scratch arena.
- [runtime](../modules/runtime.md): the queues, and the runtime's arena for the actor service.
