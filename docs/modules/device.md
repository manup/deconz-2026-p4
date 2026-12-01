# Device

## Overview

The device layer decides what happens to each device on the network. It interviews a device that joins, matches it to its DDF, binds it, reads its items and carries out REST commands. It behaves like deCONZ v2, the older program p4 replaces, so a device acts the same under both.

![The device layer as a band in the middle, its neighbours above and below. Above, the core actor hands it the network's events and the time, and takes back the requests to send and the layer's events through its sink. Beside the core actor, the REST API sends commands and cancels through the core actor, and reads the commands on offer and the open requests straight from the layer. Inside the band, one entry part hands each frame, confirm and deadline to its concern. Four of the concerns are a file of glue over a pure machine, and the four machines are highlighted: interview, bind round, item read and state change. The neighbour round, the frame parsing and the match have no machine; the match sits below the round, above the DDFs it reads. Below the band, the layer sets the model's tables, frames its messages with the ZCL and ZDP codecs, reads the DDFs without changing them, and runs their scripts through js.](../images/device-overview.png)

The core actor turns the layer, and everything the layer wants sent leaves through its sink.

## Parts

**device** is the set of entry points. It finds the device an event belongs to, adds a device it hears for the first time, and hands the event on. It also wakes the machines whose deadlines are due.

**interview** asks a new device what it is. **device_match** then picks its DDF, by its manufacturer, its model and the DDF's match expression.

**bind_round** sets up the bindings and the reporting the DDF asks for, and checks them again every hour.

**item_read** reads the items whose values are stale, so the REST API shows current values.

**device_request** checks a whole REST command before it sends anything, so a request is either taken whole or refused with a reason. **state_change** then sees it through until the device shows the new values.

**device_neighbors** reads the coordinator's and each reachable router's neighbour table in turn, one a minute, page by page. A table replaces the old one in the model only once it is read whole.

**device_parse** runs the DDF's scripts: the parse functions a frame sets items through, the match expressions, the writes and the command values.

## Interface

The Overview shows what crosses to the core actor and the REST API. The one thing it leaves out: at start-up, the core actor hands in the devices kept in zll.db.

## How it works

### A device's life

![Stages left to right. A device that announces itself, or is heard for the first time, is interviewed. Once answered, it goes to the match, which is highlighted. A match with a DDF leads to resources, made from the DDF; from resources three things run side by side: binding rounds, reads and requests. A device kept whole in zll.db goes straight to the match; one kept in part is interviewed. A failed interview is asked again when the device is next heard. A match without a DDF ends in a dashed dead end: no resources, nothing more runs. A new OTA version leads from resources back to the match. A device that leaves, at any stage, is released and its requests end.](../images/device-life.png)

A device without a DDF stays known, but the layer does nothing more with it.

### A frame from a device

![Twelve steps in a snake of three rows, a frame passing through each in turn: its device found by its address; heard, so it is reachable and its reads stop resting; the answer an interview waits for; an OTA frame; the answer a binding round waits for; then, highlighted, its items set by their parse functions; the answer a read waits for; the open requests' verdicts; and, because a device heard is awake, a round that waited starts, a request that waited goes and its items due are read; last, the devices' own items are brought up to date. A dashed exit after the OTA step: a device without resources whose frame no interview took goes no further. On the site an attribute report from a plug plays through, and most steps pass it by.](../images/device-indication.png)

A sleeper can only be sent to while it is awake, so everything that waited for it goes in the same turn as the frame that woke it.

### One step of a machine

![A sequence with four lifelines: a machine, the device layer, the network and the device. The machine returns an action to send, step 7. The layer sends a data request tagged with the device, the machine and step 7, and the network puts the frame on the air. The confirm comes back with the same tag, and the layer hands it to that device's machine as confirmed, step 7; the machine waits for the answer. The device's answer comes in as an indication, matched by its sequence number, and goes to the machine as the answer to step 7; the machine sends step 8. A dashed alternative replaces everything from the first confirm on: no confirm comes by the machine's deadline, so the machine sends the same question again as step 8. When the confirm of step 7 then arrives late, it is counted and dropped. Amber marks the tag on the request and on the confirm, and the dropped confirm. On the site the messages play in order.](../images/device-step.png)

Interview, bind round, item read and state change all work like this. A machine never sees a frame: its glue turns frames, confirms and deadlines into the machine's events, and the machine's actions into requests.

![Two 16-bit layouts, bit 15 on the left. A machine's request: seven bits of slot, the device's index plus one; three bits of kind, the machine; six bits of step. An example below reads slot 5, kind 2 for a read, step 37. An answer to a device, for which no machine waits, has 0x7f in the slot's bits and the device's index in the other nine. A key lists the five kinds, interview, bind, read, change and neighbours, and three free. On the site a confirm's tag is read field by field: the device, then the machine it goes to, then the step, which matches; then a late confirm whose step is one behind, which is dropped.](../images/device-tag.png)

### The interview

![The interview's states as rounded boxes in two rows. Along the top: IDLE, then NODE_DESC, ACTIVE_EP and SIMPLE_DESC, each asking one ZDP question; along the bottom, right to left: BASIC, READ and DONE, which is highlighted. SIMPLE_DESC loops once per endpoint and READ once per item a matchexpr reads. Three shortcuts lead straight to DONE: no endpoints, no endpoint serving Basic, nothing to read. In any state that asks, the third failed attempt leads to FAILED, and a START from FAILED begins at NODE_DESC again. On the site it plays a device with two endpoints whose first simple descriptor answer is lost: the state asks again under a new step, and the interview goes on to DONE.](../images/device-interview.png)

A full network costs no attempt: the interview tries the same step again a second later.

### Binding rounds

![A binding round's states. OFF leads to READY when the round is started; READY, when due, reads the binding table page by page in READ_TABLE. A shaded band holds what is done for each binding in turn: from a junction, CREATE sends Bind_req when the binding is not in the table or was made over 30 minutes ago, else its reports are read back straight away in READ_CONFIG; reports not as the DDF has them go to CONFIGURE and are read back again; then the next binding. A device without Mgmt_Bind_req skips the table. After the last binding, a stray binding of a table read whole goes to REMOVE, whose success starts a new round at once; otherwise the round is done and READY waits an hour. A dashed line from the band back to READY: any step that fails ends the round, tried again in 5 seconds, then 10, 20 and on up to an hour. On the site it plays a first round of two bindings with one stray, and the short round the removal starts.](../images/device-bind-round.png)

![A bar chart on a log scale: the wait after the first to the twelfth failure in a row, 5 seconds doubling each time, until the eleventh and twelfth reach the cap of one hour, drawn dashed. Below, two columns: binding rounds count failed rounds and start over when a round is done; reads count visits with nothing answered and start over at any frame from the device. On the site the bars rise one by one, then the count falls back to the first when the device is heard.](../images/device-backoff.png)

A device that stops answering is asked less and less often. A device whose receiver sleeps starts a round only when it is heard.

### Reads

![A timeline in seconds since the network came up, with four lanes: two devices whose receivers are on, a sleeping sensor, and a light that is not reachable. Nothing is read in the first 8 seconds. From then on the tick comes each second and goes to the next device in turn: the first light's visit reads two items while the tick waits for it; the plug's visit reads one; the sensor is passed over asleep, the unreachable light too, and devices with nothing due spend their tick. Between ticks the sensor is heard, and its items are read as it wakes. On the site a playhead sweeps the timeline at the real pace.](../images/device-read-tick.png)

![A visit's states: IDLE; SENT, its confirm awaited up to 20 seconds; ANSWER, the answer awaited 2 seconds, or 8 for a sleeper; and WAIT, after the network was full. Items due lead from IDLE to SENT; confirmed leads to ANSWER; an answer goes back to SENT for the next item, none in time sends the same item again. A loop on SENT: an answer before its confirm moves on, a failed confirm tries again. Busy leads to WAIT and costs an attempt; its deadline sends again. A dashed line back to IDLE: the last read, or an item given up with nothing in the visit answered. Below, the visit's queue of three items. On the site the head item is lit as it is read, one read tried twice and one sent after the network was full.](../images/device-item-read.png)

An item given up waits for its next interval. A visit in which nothing was answered ends at once, and the device's reads rest as the bar chart above shows.

### Requests

![A state change's states. CALL, a write due, leads on its turn to WRITING, its confirm awaited; another target due, or a write not sent, goes back to CALL; the last write confirmed leads to SYNC, the values awaited 5 seconds. From SYNC, a target heard not at its value is written again through CALL; a target not heard at all goes to READ, then READING, and back to SYNC. A command's frames go out from CALL through SENDING first. Below, the four results, reached from any state: FINISHED, highlighted, when every target is heard at its value; FAILED 180 seconds after the start; REFUSED when the device answers with an error; cancelled, replaced or gone, from outside. On the site a brightness write plays at the real pace: a report from before the write arrives, the target is written again, and the next report finishes it.](../images/device-state-change.png)

A request with nothing to watch, such as an identify, is done once its frames are confirmed.

![A sequence with three lifelines: the REST API, the device layer and a plug that is off. A POST of toggle gives state/on the target true. The layer sends On/Off Toggle and waits for the values. The plug reports on false, sent before the toggle took. After 5 seconds the layer reads the attribute back, highlighted, instead of sending the toggle again; the answer says on true, and the request is handled as finished. A dashed alternative: the answer says false too, and only after the next 5 seconds are the sends sent again, highlighted. On the site the messages play in order.](../images/device-command-verify.png)

A toggle sent twice undoes itself, so a report not at the target is read back before any frame is sent again.

## Rules

- Every entry point that can change a device ends by bringing the devices' own items up to date, because the REST API reads the model between calls. A new entry point must do the same.
- The core actor arms one timer from the layer's next deadline. A new kind of deadline must be part of that next deadline and be handled when the layer is turned, or it never fires.
- Every request goes out through `Device_Send`. It counts the unconfirmed requests, and reads and request frames wait while there are too many.
- Reads and request frames share one ZCL sequence counter, so an answer is never taken for another request's.
- Releasing a device's resources moves the later resources and items down. State kept beside them must move with them, as `Device_ReleaseResources` does for the layer's own.
- Bindings to nodes the network doesn't know are removed only after `Device_KnowAllNodes`. Calling it before every kept device and node is loaded deletes bindings that are still in use.
- The tag has room for eight kinds of request, and five are taken; a step is told apart from the 63 before it.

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
- [net](net.md): the network the requests go to.
- [rest](rest.md): where the commands come from.
- [Zigbee frames, in and out](../flows/zigbee.md): a frame's way through p4 in both directions.
