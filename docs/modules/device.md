# Device

## Overview

The device layer decides what happens to each device on the network. It interviews a device that joins, matches it to its DDF, binds it, reads its items and carries out REST commands. It behaves like legacy deCONZ, the older program p4 replaces, so a device acts the same under both.

![The device layer as a band in the middle, its neighbours above and below. Above, the core actor hands it the network's events and the time, and takes back the requests to send and the layer's events through its sink. Beside the core actor, the REST API sends commands and cancels through the core actor, and reads the commands on offer and the open requests straight from the layer. Inside the band, one entry part hands each frame, confirm and deadline to its concern. Four of the concerns are a file of glue over a pure machine, and the four machines are highlighted: interview, bind round, item read and state change. The neighbour round, the frame parsing and the match have no machine; the match sits below the round, above the DDFs it reads. Below the band, the layer sets the model's tables, frames its messages with the ZCL and ZDP codecs, reads the DDFs without changing them, and runs their scripts through js.](../images/device-overview.png)

The core actor turns the layer, and everything the layer wants sent leaves through its sink.

## Parts

**device** is the set of entry points. It finds the device an event belongs to, adds a device it hears for the first time, and hands the event to every part that waits for it. It also wakes the machines whose deadlines are due.

**interview** asks a new device what it is: its endpoints and clusters, and its manufacturer and model names.

**device_match** picks a device's DDF, by its manufacturer and model and by the DDF's match expression.

**bind_round** sets up the bindings and the reporting the DDF asks for, checks them again from time to time, and removes those the DDF no longer names. A device that stops answering is asked less and less often.

**item_read** reads the items whose values are stale, so the REST API shows current values. A sleeping device is read when it wakes up.

**device_request** carries out a REST command. It checks the whole request before it sends anything, so a request is either taken whole or refused with a reason.

**state_change** sees a request through. It sends the frames and watches the items until the device shows the new values; if they don't arrive, it reads them back or sends again. A request with nothing to watch, such as an identify, is done once its frames are sent.

**device_neighbors** reads the coordinator's and each reachable router's neighbour table in turn, one a minute, page by page with ZDP's Mgmt_Lqi_req. The coordinator answers its own through the stack's loopback. A table replaces the old one in the model only once it is read whole.

**device_parse** runs the DDF's scripts. A frame from a device sets its items through their parse functions, and the DDF's match expressions, writes and command values run through it too.

## Interface

The Overview shows what crosses to the core actor and the REST API. The one thing it leaves out: at start-up, the core actor hands in the devices kept in zll.db.

## How it works

### A device's life

![Stages left to right. A device that announces itself, or is heard for the first time, is interviewed. Once answered, it goes to the match, which is highlighted. A match with a DDF leads to resources, made from the DDF; from resources three things run side by side: binding rounds, reads and requests. A device kept whole in zll.db goes straight to the match; one kept in part is interviewed. A failed interview is asked again when the device is next heard. A match without a DDF ends in a dashed dead end: no resources, nothing more runs. A new OTA version leads from resources back to the match. A device that leaves, at any stage, is released and its requests end.](../images/device-life.png)

A device only gets resources from a DDF match, and nothing binds, reads or takes a request before it has them. A device without a DDF stays known, but the layer does nothing more with it.

### One step of a machine

![A sequence with four lifelines: a machine, the device layer, the network and the device. The machine returns an action to send, step 7. The layer sends a data request tagged with the device, the machine and step 7, and the network puts the frame on the air. The confirm comes back with the same tag, and the layer hands it to that device's machine as confirmed, step 7; the machine waits for the answer. The device's answer comes in as an indication, matched by its sequence number, and goes to the machine as the answer to step 7; the machine sends step 8. A dashed alternative replaces everything from the first confirm on: no confirm comes by the machine's deadline, so the machine sends the same question again as step 8. When the confirm of step 7 then arrives late, it is counted and dropped. Amber marks the tag on the request and on the confirm, and the dropped confirm.](../images/device-step.png)

Interview, bind round, item read and state change all work like this. A machine never sees a frame: its glue turns frames, confirms and deadlines into the machine's events, and the machine's actions into requests. The step in the tag means a confirm that comes too late can't move a machine on.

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
