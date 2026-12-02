# Network module

## Overview

The network module runs p4's Zigbee network and keeps it between runs. It knows nothing about devices; that is the model's job.

![The network's own thread is a band in the middle, the store's thread a band beside it, the supervisor and the model above, the RCP below. Highlighted in the middle of the network's thread is net, which knows no thread, clock or actor; net_actor sits between it and the rest of the process, turning the supervisor's start and stop and the model's messages into calls on net, and net's events back into messages. net reaches the RCP through phoscon_zbstack's stack over a serial port. net_keeper keeps the network by handing jobs to the store, whose thread writes it to zll.db, a file deCONZ v2 also uses.](../images/net-overview.png)

net has no thread or clock of its own, so a simulation can run it on one thread next to simulated devices. The parts around it deal with threads, messages and the database.

## Parts

**net** runs one coordinator network on top of the stack. It has its own types for everything it hands out, so the rest of p4 never sees a stack type.

**net_keeper** loads the kept network at start and has it saved while it runs. The store's thread does the writing. A change to the network itself, such as a new key or a new child, is saved within a second. Everything else waits a long while, so a small SD card isn't written every second.

**net_channel** picks a new network's channel from the stack's energy scan.

**net_rcp** finds an attached ConBee when no device is named. It names the ConBee by its serial number, so the stack finds it again wherever the system puts it. A RaspBee sits on a UART and can't be found this way; the user names it with `--dev`.

## Interface

The **model** hands in requests and gets exactly one confirm for each. It can also open joining, and have a deleted device's own link key forgotten, so that the device joins again with the global key once it is reset. It hears the network's state, incoming frames, devices that join or leave or change address, and sleeping children that poll.

The overview shows the supervisor, the store and app setup. Besides them:

- The **stats actor** asks for the network's counters.
- **Simulations** call net directly, on their own clock.
- The **model** also reads `net_child` and `net_keypair` from zll.db, to know which devices the network holds.

## How it works

### A request's way

Every request the model hands in comes back exactly once, as its confirm. The figure shows each way a request can leave.

![A row of steps from the model on the left to the stack on the right: net_actor decodes the request, net_flow queues it, then sends it. The stack's confirm comes back to the sent request by its tag. Under each step, an arrow drops into one highlighted bar along the bottom, and that bar leads back to the model as NET_M_DATA_CONFIRM. A request that is never taken leaves from the decode step as invalid, not up or no space. A queued request leaves as refused when the stack says no, as not up when the start failed, or as held when it waited for a save until the deadline. A sent request leaves as success or failed, from the stack's confirm. A timeout or a stop takes a request from either state. Whichever way it goes, each request leaves through the bar exactly once.](../images/net-requests.png)

Requests are taken while the network is coming up or has lost the RCP, but go to the stack only while it is up. The model matches each confirm to its request by its own tag, because a request can wait longer than the actor runtime's request tracking allows.

### A network's life

The network goes through a few states between start and stop.

![A state machine read from the top left. A start from the supervisor reaches the actor's load step, which has three ways out. A kept network, or a new one with a named channel, goes to STARTING. A new one without a channel goes through SCANNING first. A kept network that cannot be read goes to the highlighted step "start fails", and nothing is formed over it. STARTING goes to UP or to FAILED. UP goes to LOST when the RCP is lost and back when it returns. On a stop, UP and LOST pass through the actor's last save to STOPPING; FAILED, SCANNING and STARTING go straight to STOPPING. STOPPING then goes to STOPPED.](../images/net-life.png)

A kept network that can't be read is never replaced, because a new network would make every device pair again. LOST is not a failure. The stack brings the RCP back by itself, and requests wait meanwhile.

### Start and stop

At start and at stop, net_actor talks to the store, the model and the supervisor in a fixed order.

![A sequence with five lifelines: the supervisor, the model, net_actor, net with the stack, and the store. On START the actor asks the store for the kept network, starts net from it, and hears the state up; it tells the model first and then answers STARTED, highlighted, to the supervisor, and has the network saved at the next tick. While up, a save job goes to the store when one is due. On STOP the actor has the store write the network a last time, stops net, which confirms every outstanding request as stopped, hears the state stopped, tells the model, and only then answers STOPPED, highlighted.](../images/net-start.png)

A start that fails, or a kept network that can't be read, answers "failed" instead of STARTED.

### A new network's channel

A new network without a named channel measures the energy on four channels and takes a quiet one, preferring those Wi-Fi leaves free.

![Two examples side by side, each a bar chart of the energy measured on channels 11, 15, 20 and 25, with invented levels, louder taller. A dashed band runs 3 dB above the quietest bar. Under each chart the preferred order 15, 20, 25, 11 is walked until a channel inside the band is found. In the first, 11 is quietest but 15 is only 2 dB louder, so 15 is taken and the rest are not reached. In the second, 11 is clearly quieter than all, 15 and 25 are too loud and 20 was not measured, so 11 is taken.](../images/net-channel.png)

Zigbee 15, 20 and 25 lie in the gaps beside Wi-Fi channels 1, 6 and 11, while 11 lies inside Wi-Fi channel 1. With nothing measured, the network takes 15.

### When the network is written

net_keeper doesn't write the network each time it changes. When it writes depends on what changed.

![A timeline in lanes, not to scale, time running to the right. The top lane ticks once a second: the network is captured. Below, a device joins; then the outgoing counters' run since the last write, a sawtooth under a dashed margin of a quarter of the stack's counter bank; then the frame-counter windows and sequence numbers, which change all the time. The bottom lane has four highlighted writes: when the network comes up, at the next capture after the device joins, when a counter reaches the margin, and ten minutes after the last write while only the rest changed.](../images/net-save.png)

A restore moves every outgoing counter forward by the stack's counter bank, and at every start net_keeper first moves the network key's on by 8192 of its own. A link key gets only the bank, and requests wait at the bank past what was written, so a counter is written before it runs a quarter of the bank. The ten minutes keep a small SD card from being written every second.

net_keeper has net hold its own requests against what was last written, or what was loaded before the run's first save. They wait in the table once the network key's counter, with what the next request and those the stack already has may still use, would reach 192 past it: at 184 with none in flight, as low as 128 with seven. That leaves at least 64 of the bank to the frames the stack sends on its own, such as link status, route discovery, relays and the acknowledgements of devices' frames, which nothing holds. While saves are written, only a burst of traffic within one capture's second reaches that point, briefly, and that is not logged. Every start of a kept network does: its counter already stands 8192 and a bank past what was loaded, so requests wait until the first save is written, in milliseconds, or a second or two on a slow card. The requests go on once a save is written. One whose sender sends it again is confirmed as held 8 s from when the network took it, before its sender would send it again; one whose sender never does waits for the network's own 30 s. No device counts either as a failure.

While saves fail, as when another program holds zll.db, or the store hangs, the stack's own frames go on into those 64 and then into the 8192 the next start moves on by: some two hours of a network that sends 65 frames a minute. Once they pass both, a restart would send counters already sent. So would a restart before a run's first save is written, since the run began where a restart comes back to. The log tells the start's move, and a hold, whether requests wait or not, once a save has failed, it lasted 3 seconds or a request left as held; then its end, and a counter past what a restart comes back to. The network's counters say how often it held and whether it holds now. A kept network whose counter has no room left for the move fails its start; its network key must be switched.

### Finding the RCP

When no device is named, net_rcp asks each USB serial device whether it is a ConBee, and which one.

![A decision row. Each USB serial device the stack lists is asked in turn: is it 1cf1:0030, then a ConBee II; is its product "ConBee III", then a ConBee III; is it an FTDI 0403:6015, if not it is no RCP; does its serial start with DE, then a ConBee III, else a ConBee I at a lower baud rate. Every ConBee leads into one highlighted bar: it is named usb-serial and its serial number, the first one found is taken, and the stack finds it again wherever the system puts it. Apart, a RaspBee sits on a UART, is never listed, and is named with --dev.](../images/net-rcp.png)

## Rules

- Only the network's thread touches net. The store's thread sees only the buffer net_keeper lends it, and net_keeper leaves that buffer alone until the job is answered.
- net_actor draws the link-key seed and keeps it with the network. A seed the stack drew couldn't be read back, and every Zigbee 3.0 device's link key would break at the next run.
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
