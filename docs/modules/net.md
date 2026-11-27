# Network module

## Overview

The network module runs deCONZ's Zigbee network and keeps it between runs. It knows nothing about devices; that is the model's job.

![The network's own thread is a band in the middle, the store's thread a band beside it, the supervisor and the model above, the RCP below. Highlighted in the middle of the network's thread is net, which knows no thread, clock or actor; net_actor sits between it and the rest of the process, turning the supervisor's start and stop and the model's messages into calls on net, and net's events back into messages. net reaches the RCP through phoscon_zbstack's stack over a serial port. net_keeper keeps the network by handing jobs to the store, whose thread writes it to zll.db, a file legacy deCONZ also uses.](../images/net-overview.png)

net has no thread or clock of its own, so a simulation can run it on one thread next to simulated devices. The parts around it deal with threads, messages and the database.

## Parts

**net** runs one coordinator network on top of the stack. It has its own types for everything it hands out, so the rest of deCONZ never sees a stack type.

**net_keeper** loads the kept network at start and saves it while it runs. A change to the network itself, such as a new key or a new child, is saved at once. Everything else waits a long while, so a small SD card isn't written every second.

**net_rcp** finds an attached ConBee and names it by its serial number, so the stack finds it again wherever the system puts it. A RaspBee sits on a UART and can't be found this way; the user names it with `--dev`.

## Interface

The **model** hands in requests and gets exactly one confirm for each. It can also open joining, and have a deleted device's own link key forgotten, so that the device joins again with the global key once it is reset. It hears the network's state, incoming frames, devices that join or leave or change address, and sleeping children that poll.

The overview shows the supervisor, the store and app setup. Besides them:

- The **stats actor** asks for the network's counters.
- **Simulations** call net directly, on their own clock.
- The **model** also reads `net_child` and `net_keypair` from zll.db, to know which devices the network holds.

## How it works

### A request's way

![A row of steps from the model on the left to the stack on the right: net_actor decodes the request, net_flow queues it, then sends it. The stack's confirm comes back to the sent request by its tag. Under each step, an arrow drops into one highlighted bar along the bottom, and that bar leads back to the model as NET_M_DATA_CONFIRM. A request that is never taken leaves from the decode step as invalid, not up or no space. A queued request leaves as refused when the stack says no, or as not up when the start failed. A sent request leaves as success or failed, from the stack's confirm. A timeout or a stop takes a request from either state. Whichever way it goes, each request leaves through the bar exactly once.](../images/net-requests.png)

Requests are taken while the network is coming up or has lost the RCP, but go to the stack only while it is up. The model matches each confirm to its request by its own tag, because a request can wait longer than the actor runtime's request tracking allows.

### A network's life

![A state machine read from the top left. A start from the supervisor reaches the actor's load step, which has three ways out. A kept network, or a new one with a named channel, goes to STARTING. A new one without a channel goes through SCANNING first. A kept network that cannot be read goes to the highlighted step "start fails", and nothing is formed over it. STARTING goes to UP or to FAILED. UP goes to LOST when the RCP is lost and back when it returns. On a stop, UP and LOST pass through the actor's last save to STOPPING; FAILED, SCANNING and STARTING go straight to STOPPING. STOPPING then goes to STOPPED.](../images/net-life.png)

A kept network that can't be read is never replaced, because a new network would make every device pair again. LOST is not a failure: the stack brings the RCP back by itself, and requests wait meanwhile. The supervisor hears "started" when the network is up, "failed" when it fails or can't be loaded, and "stopped" once it has stopped.

## Rules

- Only the network's thread touches net. The store's thread sees only the buffer net_keeper lends it, and net_keeper leaves that buffer alone until the job is answered.
- net_actor draws the link-key seed and keeps it with the network. A seed the stack drew couldn't be read back, and every Zigbee 3.0 device's link key would break at the next run.
- An outgoing frame counter is saved before it runs as far as a restore skips it ahead. Otherwise devices would see counters that were already used.
- The net_* tables in zll.db keep their layout and are never migrated, so a network an earlier build kept still comes back.
- Nothing logs a key.
- The model hears a state change before the supervisor does, because the process may end as soon as "stopped" is reported.

## Testing

```sh
cd build
ctest -R '\.net(_|$)'
```

This runs the module's unit, simulation, integration and fuzz tests. sim.net runs net on a simulated network, so it needs no RCP.

## Related docs

- [Architecture](../architecture.md): the whole process, and how its actors talk.
- [Testing](../internal/testing.md): the test levels and the simulated devices.
- The headers: `net.h`, `net_msg.h` and `net_types.h` in `src/net`; `store.h`, `lifecycle.h`, and phoscon_zbstack's `zb_stack.h`.
