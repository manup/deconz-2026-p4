# core

## Overview

The core actor runs the model, the device layer, zcl_server, group, schedule, rule and alarm. They have no thread and no clock of their own. The core actor gives them the network's messages and the current time, sends their requests out to the network, and saves what they learn to zll.db.

![The core actor in the middle of a band marked as the core queue's one thread. The supervisor sits on its left, the REST and stats actors on its right, and the device layer, zcl_server, group, schedule, rule, alarm, api_write and the model are drawn inside it. Above the band, on threads of their own, are network 0, the timer and the store. Each of these three exchanges messages with the core actor in both directions. The supervisor sends start and stop and gets started and stopped back. The REST and stats actors call the core actor directly, and the REST actor gets device events. The point: other threads reach the model only through messages to the core actor, the actors that share its thread call it directly, and the layers inside it never see a thread or a clock.](../images/core-overview.png)

The REST and stats actors share the core thread, so they call in directly, without a lock. Everything else reaches the core actor as a message. In the log and in the supervisor's list it is called `model`.

## Parts

**zcl_server**: the coordinator's answers to a device. Each frame goes to the device layer first and then to zcl_server, which answers what the coordinator serves and sends the Default Response the frame is due. Its answers go out within the device layer's budget of requests.

**group**: each light's groups, kept on the light. A client's change goes out as Add Group or Remove Group, one command every 250 ms, sent again without an answer. A light heard lately is asked its membership every 30 minutes: a group it holds is learnt, one it lost is added again. Its answers are taken before zcl_server sees them.

**schedule**: deCONZ v2's schedules. Each runs its command at its time, on the core's one deadline: once, on weekdays, or after a timer, in UTC or local time. Its command goes through api_write, as a rule's actions do.

**rule**: deCONZ v2's rules. The model's item events trigger them, and a tick each second while one waits on time. When every condition holds, its actions run after the event.

**alarm**: deCONZ v2's alarm system. The model's item events tell it a device of its own fired, and the core's one deadline counts down its delays a second at a time.

**api_write**: carries out a write in deCONZ v2's form, an address, a method and a body, for a client's call and a rule's or schedule's action alike. Its effects go through one sink the core gives (`core_action.c`), and it gives back deCONZ v2's answers, which the REST actor writes out.

**time**: the core actor reads the clock once per message and passes that time into every call it makes. The layers never read a clock, so the tests can run them on any time they like.

**timer**: the device layer has many deadlines. The core actor keeps one timer on the timer actor, set for the earliest of them.

**saving**: when the layers change a device, the core actor marks it as due. It hands the store one due device at a time and picks the next once the store answers.

**joining**: the REST API opens and closes joining through the core actor. It passes the request to network 0 and remembers when the window ends, so the web app can show the seconds left.

**deleting**: the REST API deletes a device through the core actor. The device layer asks it to leave and lets it go, the store deletes its rows, and network 0 forgets its own link key.

**core_log**: the core actor's log lines, one for each thing the layers report: a device found, interviewed, bound, an item changed, a request ended.

**core_daylight**: the gateway's Daylight sensor. The core makes it when deCONZ v2 left none, and every ten seconds sets its sunrise, sunset, daylight and dark from the sun's times at its configured place.

**core_gateway**: PUT /config's unlock, which lets any host make an API key until it ends, and a sensor search's rounds, which GET /sensors/new tells.

**core_aps**: while the REST API wants them, the core actor tells it each APS indication the model receives and each APS request it sends. A request is held until its confirm comes, so it can be told as delivered or not.

## Interface

The overview shows every neighbour. `main.c` creates the actor before the core thread runs and hands it the DDF index and the generic items and commands, which it only reads.

## How it works

### One message

![A flow from left to right. A message comes in from any sender, then the clock is read once. Next the message goes to a step for its sender: network 0's events go to the device layer, the store's answers either restore the loaded devices or finish a save, and a timer expiry only marks the timer as no longer armed. All three steps lead into a highlighted band labelled "after every message": turn every behaviour for each deadline that is due, set the timer for the earliest deadline, then hand the next device due to the store. Dashed arrows run down from these steps to network 0 (the layers' requests), the timer and the store. A separate lane at the top takes the supervisor's start and stop, which load the kept devices or save every item due, and skips the closing steps.](../images/core-turn.png)

Every message ends with the same three steps, so a deadline a message moved or a device it changed is dealt with before the next message. Only the supervisor's start and stop skip them.

### Start and stop

![A sequence diagram with four lifelines: supervisor, core actor, store and network 0. The supervisor starts the core actor. The core actor sends the store a load job and, once it is done, restores every kept device before it reports started, which is highlighted. Only then does the supervisor start network 0, whose state "up" tells the core actor the coordinator. While running, save jobs go to the store one device at a time. At the stop, network 0 stops first. The core actor then saves every item due, one device at a time, and reports stopped, which is highlighted, only after the last save is answered. The store stops last.](../images/core-lifecycle.png)

The supervisor starts its components in order, store first and network 0 last, and stops them in reverse. Because the core actor reports started only after the load, every kept device is known before network 0 starts, and none is taken for a new one. Because it reports stopped only after the last save, the store is still running when the final items are written.

## Rules

- Only the core thread touches the model and the device layer. An actor that calls `CoreActor_*` must run on that thread; one moved elsewhere has to send messages instead.
- The store owns a load or save buffer from the moment the job is handed in until it answers. Saving one device at a time is what keeps a buffer from being overwritten.
- A call from outside the message handler that changes a deadline must set the timer again, as the request and cancel calls do. Otherwise nothing fires until the next message arrives.
- Start and stop rely on the order of components in `app_setup.c`. Putting the model after network 0, or the store after the model, breaks them with no error.
- The log never holds a key. A new log line must not print key material from network 0's messages.
- There is one watcher of device events, set before the runtime runs. An event's pointers are valid only during the call, so a watcher copies what it keeps.
- The APS indications and requests are told to their watcher only while `CoreActor_WantAps` says they are wanted. A request is told when its confirm comes, so it can say whether it was delivered; turning them off forgets the confirms awaited.

## Testing

```
cd build && ctest -R integration.core_actor
```

The suite runs the actor twice on one database, with a scripted stand-in for network 0. The first run interviews a device and saves it; the second loads it back.

## Related docs

- [model](model.md): the data the core actor saves and logs.
- [device](device.md): the behaviour it drives.
- [net](net.md): network 0, the other side of its messages.
- [runtime](runtime.md): queues, the timer actor and starting and stopping.
- [rest](rest.md): the REST actor, which calls into it on the same thread.
- [webapp](webapp.md): the stats actor, which reads the model for the web app.
