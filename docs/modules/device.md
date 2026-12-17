# Device

## Overview

The device layer decides what happens to each device on the network. It interviews a device that joins, matches it to its DDF, binds it, reads its items and carries out REST commands. It behaves like deCONZ v2, the older program p4 replaces, so a device acts the same under both.

![The device layer as a band in the middle, its neighbours above and below. Above, the core actor hands it the network's events and the time, and takes back the requests to send and the layer's events through its sink. Beside the core actor, the REST API sends commands and cancels through the core actor, and reads the commands on offer and the open requests straight from the layer. Inside the band, one entry part hands each frame, confirm and deadline to its concern. Four of the concerns are a file of glue over a pure machine, and the four machines are highlighted: interview, bind round, item read and state change. The neighbour round, the frame parsing and the match have no machine; the match sits below the round, above the DDFs it reads. Below the band, the layer sets the model's tables, frames its messages with the ZCL and ZDP codecs, reads the DDFs without changing them, and runs their scripts through js.](../images/device-overview.png)

The core actor turns the layer, and everything the layer wants sent leaves through its sink.

## Parts

**device** is the set of entry points. It finds the device an event belongs to, adds a device it hears for the first time, and hands the event to every part that waits for it. It also wakes the machines whose deadlines are due.

**interview** asks a new device what it is: its endpoints and clusters, and its manufacturer and model names.

**device_match** picks a device's DDF, by its manufacturer and model and by the DDF's match expression.

**bind_round** sets up the bindings and the reporting the DDF asks for. It checks them again every hour, and removes those the DDF no longer names. A device that stops answering is asked less and less often.

**item_read** reads the items whose values are stale, so the REST API shows current values. A sleeping device is read when it wakes up.

**device_request** carries out a REST command. It checks the whole request before it sends anything, so a request is either taken whole or refused with a reason.

**state_change** sees a request through. It sends the frames and watches the items until the device shows the new values. If they don't arrive, it reads them back or sends again.

**device_neighbors** reads the coordinator's and each reachable router's neighbour table in turn, one a minute, page by page with ZDP's Mgmt_Lqi_req. The coordinator answers its own through the stack's loopback. A table replaces the old one in the model only once it is read whole.

**device_parse** runs the DDF's scripts. A frame from a device sets its items through their parse functions. The DDF's match expressions, writes and command values run through it too.

## Interface

The Overview shows what crosses to the core actor and the REST API. It leaves out one thing: at start-up, the core actor hands in the devices kept in zll.db.

## How it works

### A device's life

The figure follows a device from the moment it is first heard to the point where the layer can work with it.

![Stages left to right. A device that announces itself, or is heard for the first time, is interviewed. Once answered, it goes to the match, which is highlighted. A match with a DDF leads to resources, made from the DDF; from resources three things run side by side: binding rounds, reads and requests. A device kept whole in zll.db goes straight to the match; one kept in part is interviewed. A failed interview is asked again when the device is next heard. A match without a DDF ends in a dashed dead end: no resources, nothing more runs. A new OTA version leads from resources back to the match. A device that leaves, at any stage, is released and its requests end.](../images/device-life.png)

A device only gets resources from a DDF match, and nothing binds, reads or takes a request before it has them. A device without a DDF stays known, but the layer does nothing more with it.

### A frame from a device

Every frame from a device passes the same parts in the same order. The order matters, because one frame can answer a machine, set items and give a request its verdict, all in one turn.

![A chain of twelve calls in a snake of three rows, which every frame from a device passes in the same order. First the device is found and counted as heard. Then come the answers a machine may be waiting for, the items set by their parse functions, highlighted, and the open requests' verdicts. Last, because a device heard is awake, a round or a request that waited for it goes, and the items due are read if the frame marks the device awake. A dashed exit early on: a device without resources goes no further, unless its interview awaits the frame. Below, an example: an attribute report from a plug that a toggle was sent to sets the item and gives the request its verdict in the same turn.](../images/device-indication.png)

A sleeping device can only be sent to while it is awake. So a binding round or a request that waited for it goes in the same turn as the frame that woke it. Its reads go only after a frame that marks the device awake.

### One step of a machine

The interview, the binding round, the item read and the state change all talk to a device in the same way. The figure shows one step of such a machine.

![A sequence with four lifelines: a machine, the device layer, the network and the device. The machine returns an action to send, step 7. The layer sends a data request tagged with the device, the machine and step 7, and the network puts the frame on the air. The confirm comes back with the same tag, and the layer hands it to that device's machine as confirmed, step 7; the machine waits for the answer. The device's answer comes in as an indication, matched by its sequence number, and goes to the machine as the answer to step 7; the machine sends step 8. A dashed alternative replaces everything from the first confirm on: no confirm comes by the machine's deadline, so the machine sends the same question again as step 8. When the confirm of step 7 then arrives late, it is counted and dropped. Amber marks the tag on the request and on the confirm, and the dropped confirm.](../images/device-step.png)

A machine never sees a frame. Its glue turns frames, confirms and deadlines into the machine's events, and the machine's actions into requests.

The tag on each request names the device, the machine and its step. Because the step is in the tag, a confirm that comes too late can't move a machine on.

![Two 16-bit layouts, bit 15 on the left. A machine's request: seven bits of slot, the device's index plus one; three bits of kind, the machine; six bits of step. An example below reads slot 5, kind 2 for a read, step 37. An answer to a device, for which no machine waits, has 0x7f in the slot's bits and the device's index in the other nine. Answers from zcl_server, group commands and the request that asks a device to leave carry this tag. A key lists the five kinds, interview, bind, read, change and neighbours, and three free. At the bottom two confirms of the read come back while it waits at step 37. The confirm of step 37, highlighted, is taken. The confirm of step 36 is late, so it is counted and dropped.](../images/device-tag.png)

### The interview

The interview asks a new device one question at a time, until the match has what it needs.

![The interview's states as rounded boxes in two rows. Along the top: IDLE, then NODE_DESC, ACTIVE_EP and SIMPLE_DESC, each asking one ZDP question; along the bottom, right to left: BASIC, READ and DONE, which is highlighted. SIMPLE_DESC loops once per endpoint and READ once per item a matchexpr reads. Three shortcuts lead straight to DONE: no endpoints, no endpoint serving Basic, nothing to read. In any state that asks, the third failed attempt leads to FAILED, and a START from FAILED begins at NODE_DESC again. Below, an example: a device with two endpoints, Basic on the first and one item a matchexpr reads, takes seven requests, one of them sent twice.](../images/device-interview.png)

A full network doesn't count as a failed attempt. The interview asks again a second later.

### Binding rounds

A binding round makes sure the device's bindings and reports are as its DDF has them. It runs when the interview is done, again when the device announces itself, and then every hour.

![A binding round as a state machine that loops back to READY. A round reads the device's binding table, then a shaded band repeats for each binding: it is made only when missing or over 30 minutes old, then its reports are read back and configured until they are as the DDF has them. After the last binding a stray binding is removed, which starts a new round at once; otherwise the round is done and the next comes in an hour. A dashed line from the band back to READY: any step that fails ends the whole round, tried again in 5 seconds, then later each time, up to an hour. A note below says a first round reads every report back, and a later one only those not read back within the hour.](../images/device-bind-round.png)

A device that stops answering is asked less and less often, so a device that is switched off doesn't keep the network busy. Binding rounds and reads back off in the same way.

![A bar chart on a log scale: the wait after the first to the twelfth failure in a row, 5 seconds doubling each time, until the eleventh and twelfth reach the cap of one hour, drawn dashed. Below, two columns: binding rounds count failed rounds and start over when a round is done; reads count visits with nothing answered and start over at any frame from the device.](../images/device-backoff.png)

A device whose receiver sleeps starts a round only when it is heard.

### Reads

The layer reads the items that are due one device at a time, on a tick, so reads never flood the network.

![A timeline in seconds since the network came up, with four lanes: two devices whose receivers are on, a sleeping sensor, and a light that is not reachable. Nothing is read in the first 8 seconds. From then on the tick comes each second and goes to the next device in turn. The first light's visit reads two items while the tick waits for it, and the plug's visit reads one. The sensor is passed over while asleep, and so is the unreachable light. Devices with nothing due spend their tick. Between ticks the sensor is heard, and its items are read while it is awake.](../images/device-read-tick.png)

A visit reads a device's items due one at a time, and tries each item up to three times.

![A visit's states: IDLE; SENT, its confirm awaited up to 20 seconds; ANSWER, the answer awaited 2 seconds, or 8 for a sleeper; and WAIT, after the network was full. Items due lead from IDLE to SENT; confirmed leads to ANSWER; an answer goes back to SENT for the next item, none in time sends the same item again. A loop on SENT: an answer before its confirm moves on, a failed confirm tries again. Busy leads to WAIT and costs an attempt; its deadline sends again. A dashed line back to IDLE: the last read, or an item given up with nothing in the visit answered. Below, the visit's queue of three items, read in the DDF's order.](../images/device-item-read.png)

An item given up waits for its next interval. A visit in which nothing was answered ends at once, and the device's reads rest as the bar chart above shows.

### Requests

A state change carries out one REST request. It writes the values or sends the command's frames, then waits until the device shows every target at its value.

![A state change's states. CALL, a write due, leads on its turn to WRITING, its confirm awaited; another target due, or a write not sent, goes back to CALL; the last write confirmed leads to SYNC, the values awaited 5 seconds. From SYNC, a target heard not at its value is written again through CALL; a target not heard at all goes to READ, then READING, and back to SYNC. A command's frames go out from CALL through SENDING first; with nothing to write, the last one confirmed leads straight to SYNC. Below, the four results, reached from any state: FINISHED, highlighted, when every target is heard at its value; FAILED 180 seconds after the start; REFUSED when the device answers with an error; cancelled, replaced or gone, from outside. Below that, an example: a thermostat's setpoint of 2200 is heard at 2150 in a report from before the write, written again, and then heard at 2200.](../images/device-state-change.png)

A request with nothing to watch, such as an identify, is done once its frames are confirmed. The REST API shows CALL and READ as queued, WRITING and SENDING as sending, SYNC as verifying and READING as reading.

A command is handled differently from a write. A toggle sent twice undoes itself, so a report not at the target is read back before any frame is sent again.

![A sequence with three lifelines: the REST API, the device layer and a plug that is off. A POST of toggle gives state/on the target true. The layer sends On/Off Toggle and waits for the values. The plug reports on false, sent before the toggle took. After 5 seconds the layer reads the attribute back, highlighted, instead of sending the toggle again. The answer says on true, and the request is handled as finished. A dashed alternative: the answer says false too, and only after the next 5 seconds are the command's frames sent again, highlighted.](../images/device-command-verify.png)

## Rules

- Every entry point that can change a device ends by bringing the devices' own items up to date, because the REST API reads the model between calls. A new entry point must do the same.
- The core actor arms one timer from the layer's next deadline. A new kind of deadline must be part of that next deadline and be handled when the layer is turned, or it never fires.
- Every request goes out through `Device_Send`. It counts the unconfirmed requests, and reads and request frames wait while there are too many.
- Reads and request frames share one ZCL sequence counter, so an answer is never taken for another request's.
- Releasing a device's resources moves the later resources and items down. State kept beside them must move with them, as `Device_ReleaseResources` does for the layer's own.
- Bindings to nodes the network doesn't know are removed only after `Device_KnowAllNodes`. Calling it before every kept device and node is loaded deletes bindings that are still in use.
- The tag has room for eight kinds of request, and five are taken. A step is told apart from the 63 before it.

## Testing

```sh
cd build
ctest -R 'unit\.(interview|bind_round|item_read|state_change|device_tag)$'   # the machines and their tag alone
ctest -R 'unit\.model$|sim\.model'   # the whole layer, against simulated devices
```

## Related docs

- [Architecture](../architecture.md): where the layer sits among the modules.
- [model](model.md): the tables the layer sets, and what is kept in zll.db.
- [ddf](ddf.md): how the DDFs are read and chosen.
- [zigbee](zigbee.md): the network the requests go to.
- [rest](rest.md): where the commands come from.
- [Zigbee frames, in and out](../flows/zigbee.md): a frame's way through p4 in both directions.
