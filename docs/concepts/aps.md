# APS requests

## Overview

Every frame p4 sends to a device goes out as an APS data request, and every request gets exactly one confirm back. The confirm, and the device's answer where one is due, tells the sender what to do next: wait for the answer, try again, or give up.

## Requests in flight

The figure shows every place a request can wait, from the sender that makes it down to the radio.

![Layers from top to bottom. A band for the core thread holds the device layer's five senders in a row, each with its own limit: interviews and binding rounds run for a few devices at once, no visit of item reads starts and no REST request sends while a few requests are out, and the OTA answer is never held back. A note says each sender but the OTA answer waits on one request for a device at a time. All five lead down into the one send, which hands each request to the network thread and counts it until its confirm. In a band for the network thread, net's request table is highlighted: it holds a fixed number of requests from every device, confirms each within a deadline of being taken, and answers "no room" at once when full. Inside it a request is queued until the network is up and the stack has room, then sent until the stack's confirm. Below, outside p4, phoscon_zbstack takes a request when it has room and sends it through the RCP. On the right, the confirm climbs back up: from the stack to the table by net's tag, and from the table to the one send by the sender's own tag.](../images/aps-limits.png)

Each sender limits itself. The network's request table is the only limit they share, and every device's requests go into it.

![Two rows of sixteen slots, the network's request table, which all devices share. Requests are held while the network is down and sent while it is up, and each slot is freed by its confirm. In this snapshot, twenty slots hold requests sent and awaiting their confirm, six hold requests queued for the stack, and six are free. Each slot carries an invented device's letter, and the letters repeat.](../images/aps-table.png)

The table doesn't know about devices, so below the device layer nothing stops one device from filling many slots.

## Forms

**A request** is made by a sender in the device layer and goes out through the one send. It is addressed to one device, carries a ZCL or ZDP frame, and lives until its confirm.

Interviews, binding rounds, attribute writes and OTA answers ask the device for an APS acknowledgement. Item reads and command frames don't, so for them a good confirm means only that the frame left.

![A sequence in two parts across four lifelines: a sender on the core thread, net, the stack with the RCP, and the device. Acknowledged, as for interviews, binding rounds, writes and OTA answers: the request goes to net, net hands it to the stack under its own tag, the frame reaches the device, the device's APS ack comes back, the stack reports delivered, and the sender's confirm of success, highlighted, means the device has the frame; an answer, if one is due, comes up like any other frame. Not acknowledged, as for item reads and commands: the stack reports the frame sent, the confirm of success means only that it left, and the device's answer, highlighted, is the only sign it arrived.](../images/aps-ack.png)

**The tag** is a number the sender puts on its request, and the confirm carries it back. It names the device, the sender and the sender's current step. So a confirm reaches the right sender, and one from an earlier step is ignored. The [device module](../modules/device.md#one-step-of-a-machine) draws its fields. net never reads the sender's tag. It gives the stack a tag of its own, and hands the sender's tag back with the confirm.

**The confirm** ends the request. It comes back once for every request, even one that never left. net confirms at once a request it can't take. Its table confirms one it flushes or that runs out of time. Otherwise the stack's outcome does. The confirm's status says which happened.

**The answer** is the device's own frame, such as a read response. It comes up like any other frame, and the waiting sender picks it out. It can arrive before the confirm, and then counts all the same.

## In use

The network confirms every request within a fixed time. The figure draws each sender's own deadline to scale against it.

![A timeline to scale in seconds, one lane per waiter. The top lane, highlighted, is the network: from taking a request it waits a fixed time, then confirms it as timed out; a vertical rule marks that deadline through every lane. Interviews and binding rounds each wait for a confirm a little longer than the network's deadline. Item reads and a REST request's writes and frames wait clearly less; between their own deadline and the network's, a dashed stretch marks where a confirm may still come but is stale for them. To the right of each sender's lane is how long it then waits for the answer: longer for an interview, and longer from a sleeping device than from one whose receiver is on.](../images/aps-deadlines.png)

Every sender waits for a confirm with a deadline of its own as well, so no sender waits for ever. Interviews and binding rounds wait just past the network's deadline, so the network's own confirm normally reaches them first.

What a sender does next depends on the kind of confirm it gets. Each confirm can also change the device's count of failures in a row.

![Three columns. In the middle, the confirm in five kinds: delivered, no room or held for a save, failed or timed out, not sent, and, dashed, no confirm by the sender's own deadline. On the right, what the waiting sender does: after delivered it waits for the answer or sends its next step; after no room or held it tries again soon, a REST request at once and the others after a short wait; after the last three it counts a failed try, and asks again later or gives up. On the left, what the device's count of failures in a row does: delivered clears it, from any sender; failed or timed out adds one, whichever sender sent it; the other kinds leave it alone. Below "one more failure", highlighted, the device is unreachable after more failures in a row than a fixed number: no reads and no REST sends go to it until a frame or a poll comes from it.](../images/aps-confirm.png)

Each sender decides for itself how often to try again and how long to back off. The device module says how. The picture has one exception: an item read counts "no room" as a failed try.

The count decides when a device is unreachable.

![A row of confirms for one device, each a letter, and the count of failures in a row under each. Two failures and a "no room" that leaves the count at two, a third failure, then a delivered confirm that clears it to zero. Then failures and timeouts alternate, counting up to seventeen, one more than the limit, and the device's bar turns highlighted: unreachable. No item read or REST send goes to it until a frame or a poll is heard from it; then it is visited again. Interviews and binding rounds ignore the count, and a sleeper is sent to only right after it was heard.](../images/aps-unreachable.png)

Unreachable stops item reads and REST sends only to devices whose receiver is on. Interviews and binding rounds ignore it. A sleeping device is sent to only right after it was heard, whatever its count.

## Limits

What the request table does with a request depends on the state of the network.

![Five states of the network as its request table sees them. In the top row, coming up leads to up when the network is formed or comes back as kept; up, highlighted, goes to lost when the radio is lost and back when it returns. Coming up and lost take requests and hold them; only up sends them, as the stack has room. Below, a failed start leads from coming up to start failed, which confirms everything it held as not up. A stop from any of the top three leads to stopped, which confirms everything it held as stopped. In both, a new request is confirmed not up at once. A dashed band across the bottom says that a request held for the deadline without an outcome is confirmed as timed out, or as held when it waited for a save of the network, one its sender sends again after a shorter wait.](../images/aps-down.png)

An up network holds its requests in the table where its frame counter would run too far past what was written. Every start of a kept network holds them until its first save is written, as the counter starts a bank past what was loaded; after that only saves that fail or take too long, or a burst of traffic within one second, bring the counter there. It sends them once a save is written. A request whose sender sends it again, a read, a state change, an interview's, a binding round's, a group membership command or an IAS zone's read, is confirmed as held 8 s from when the network took it, before its sender's own wait ends, so no sender sends it again while the table has it. It was never sent: a state change sends it again and an item read reads again, neither counting a failed try, and no device counts it as a failure.

A request whose sender never sends it again waits for the network's own deadline of 30 s and goes out if a save is written by then. Past it, it is confirmed as held and lost: a group's or a scene's command from REST, whose client was already told it succeeded; a deleted device's Mgmt Leave, so the device stays on the network; an IAS zone's Enroll Response, sent again once the zone is read again; and the coordinator's answers to a device's frames, its Default Responses among them.

While the network isn't up, the device layer starts no item reads and sends no REST requests. A REST request whose frame was out sends it again once the network is up. Interviews and binding rounds keep sending. Their requests wait in the table or come back "not up".

Two failures between the threads end differently from the rest:

- If the core thread can't make the message to the network, the send fails at once, and the sender treats it as "no room".
- If the network can't make the message for a confirm, it keeps the confirm pending and sends it on its next turn. It keeps as many as its request table has slots. One more is dropped and counted.

## Rules

- Send to a device only through the one send, with a tag that names the device, the sender and its step.
- Give every request a deadline of your own, and ignore a confirm or an answer from an earlier step.
- Send to a sleeping device only right after it was heard.
- Give a sender that runs for many devices its own limit, because the network's table is shared by all of them.
- Retry in the sender, never in net, and back off from a device that doesn't answer.

## Related docs

- [Architecture](../architecture.md): the threads, the actors and the layers a request passes.
- [Zigbee frames](../flows/zigbee.md): one frame through the layers, in and out, and how answers find their sender.
- [net](../modules/net.md): the request table and the confirm's statuses.
- [device](../modules/device.md): the senders, their retries and back-off.
- [core](../modules/core.md): the crossing to the network thread and the timer that wakes the senders.
- [model](../modules/model.md): the devices' table, where a device is marked unreachable.
- [zcl](../modules/zcl.md) and [zdp](../modules/zdp.md): the codecs that make the frames and read the answers.
