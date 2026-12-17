# core

## Overview

The core actor holds one `Core` (`core.c`): the model, the device layer, zcl_server, group, schedule, rule and alarm in one struct, which sends no message, reads no clock and writes no log. The core actor decodes the network's and the store's messages into the core's calls, sets the current time on it, sends what it sends through its `CoreSink`, arms the timer for its earliest deadline, and logs what it reports.

![The core actor in the middle of a band marked as the core queue's one thread. The supervisor sits on its left, the REST and stats actors on its right, and the device layer, zcl_server, group, schedule, rule, alarm, api_write and the model are drawn inside it. Above the band, on threads of their own, are network 0, the timer and the store. Each of these three exchanges messages with the core actor in both directions. The supervisor sends start and stop and gets started and stopped back. The REST and stats actors call the core actor directly, and the REST actor gets device events. The point: other threads reach the model only through messages to the core actor, the actors that share its thread call it directly, and the layers inside it never see a thread or a clock.](../images/core-overview.png)

The REST and stats actors share the core thread, so they call in directly, without a lock. The REST actor wraps each request in `CoreActor_ReadClock`, which reads the clocks, and `CoreActor_ArmTimerAndSaveNext`, which re-arms the core's timer for the earliest deadline and submits the next row due to the store, as the core does after each of its own messages. Both read the core's state through `CoreActor_State`. Everything else reaches the core actor as a message. In the log and in the supervisor's list it is called `core`.

## Parts

**zcl_server**: the coordinator's answers to a device. Each frame goes to the device layer first, then to group, and last to zcl_server. zcl_server answers what the coordinator serves and sends the Default Response the frame is due. Its answers go out within the device layer's budget of requests.

**group**: each light's groups, kept on the light. A client's change goes out as Add Group or Remove Group, one command every 250 ms, sent again without an answer. A light heard lately is asked its membership every 30 minutes: a group it holds is learnt, one it lost is added again. Its answers are taken before zcl_server sees them.

**schedule**: deCONZ v2's schedules. Each runs its command at its time, on the core's one deadline. A schedule runs once, on weekdays, or after a timer, in UTC or local time. Its command goes through api_write, as a rule's actions do.

**rule**: deCONZ v2's rules. The model's item events trigger them, and so does a tick each second while one waits on time. When every condition holds, its actions run after the event.

**alarm**: deCONZ v2's alarm system. The model's item events tell it when one of its devices fires. The core's one deadline counts down its delays, a second at a time.

**api_write**: carries out a write in deCONZ v2's form, an address, a method and a body, for a client's call and a rule's or schedule's action alike. Its effects go through one sink the core gives (`core_write.c`), each write one call into the module that owns what it changes, and it gives back deCONZ v2's answers, which the REST actor writes out.

**time**: the core actor reads both clocks once per message, and once before each call of the REST actor's, and sets them on the `Core` (`CoreClock`). The core and the layers never read a clock, so the tests can run them on any time they like.

**joining**: the REST API opens and closes joining through the core actor. It passes the request to network 0, which tells it how long joining then stays open, so the web app can show the seconds left. A request the network can't carry out leaves joining as it was.

**deleting**: the REST API deletes a device through the core actor. The device layer asks it to leave and lets it go, the store deletes its rows, and network 0 forgets its own link key.

**core_events**: the sinks the core gives the model, the device layer, zcl_server, group, schedule, rule and alarm: their events handed on to the others, to `core_db_sync` and to the core actor.

**core_db_sync**: the core's reads and writes of zll.db: the load at the start and its restore, which rows changed, the store jobs that write them one at a time, and the deletes of deleted devices' and sensors' rows. See [Saving](#saving).

**core_keypad**: alarm system 1 on its keypads: the panel status and seconds left set on each keypad sensor's `state/panel` and `state/seconds_remaining`, and a keypad's IAS ACE Arm, Emergency, Fire and Panic commands handed to the alarm system and set as its `state/action`.

**core_log**: the core actor's log lines, one for each thing the layers report: a device found, interviewed, bound, an item changed, a request ended, a DDF tried. Each event's line is built apart from being written, so `unit.core_log` reads it.

**core_daylight**: the gateway's Daylight sensor. The core makes it when deCONZ v2 left none and the coordinator is known, and every ten seconds sets its sunrise, sunset, daylight and dark from the sun's times at its configured place (`src/sun`). Where the sun does not set that day it is daylight all day; where it does not rise, none.

**windows**: joining as network 0 last told it, and PUT /config's unlock, which lets any host make an API key until it ends, are `DcWindow`s of the core; a sensor search's round, which GET /sensors/new tells, begins anew unless joining was open still.

The core actor hands each APS request it sends, each confirm and each indication to its watchers; the REST API keeps a request until its confirm, for the web app's network map.

## Interface

The overview shows every neighbour. `main.c` creates the actor before the core thread runs and hands it the DDF index and the generic items and commands, which it only reads.

## How it works

### One message

Every message to the core actor goes through one handler, whoever sent it.

![A flow from left to right. A message comes in from any sender, then the clock is read once. Next the message goes to a step for its sender: network 0's events go to the device layer, the store's answers either restore the loaded devices or finish a save, and a timer expiry only marks the timer as no longer armed. All three steps lead into a highlighted band labelled "after every message": turn every behaviour for each deadline that is due, set the timer for the earliest deadline, then hand the next device due to the store. Dashed arrows run down from these steps to network 0 (the layers' requests), the timer and the store. A separate lane at the top takes the supervisor's start and stop, which load the kept devices or save every item due, and skips the closing steps.](../images/core-turn.png)

Every message ends with the same three steps, so a deadline a message moved or a device it changed is dealt with before the next message. Only the supervisor's start and stop skip them.

### One frame

Three behaviours see each frame from a device, and only the last decides the answer.

![A row left to right: a frame from network 0 goes to the device layer, whose items parse it, then to group, which takes a Groups answer, then to zcl_server, highlighted, which answers what the coordinator serves. Between each pair the arrow asks taken?: each behaviour is handed what the one before made of the frame. From zcl_server three outcomes fan out: ANSWERED, another reply was sent, so no Default Response; TAKEN, SUCCESS unless the frame disabled it; NOT_TAKEN, an error status even if disabled. Below, two example frames: a report of On/Off, which the device layer takes and zcl_server confirms with SUCCESS, and a Read Attributes of the Time cluster, which no item parses and zcl_server answers with the time.](../images/core-frame.png)

When zcl_server answers, it knows whether the device layer or group took the frame.

### One item changed

When the device layer sets an item, the model reports the change to one sink, the core actor. From there the event fans out in a fixed order.

![On the left, the device layer parses a report of state/on and sets it in the model, which tells MODEL_EVENT_ITEM_CHANGED through its one sink, the core actor, highlighted. From the core actor five numbered arrows fan out in order: 1, the REST actor's watch, which marks the light's part for a changed event told after the message; 2, rule, each rule it triggers checked and marked pending if every condition holds; 3, alarm, where one of its devices may set it off; 4, saving, the device marked due so its items go with its next save; 5, core_log, a line with the item and its new value. The point: the model only reports, and the core actor is the one place an event fans out.](../images/core-events.png)

The model calls none of them. It only reports the change, and the core actor decides who hears of it.

### One timer

Six behaviours keep deadlines of their own, but the core actor keeps only one timer on the timer actor, so a behaviour never arms a timer itself.

![Six behaviours in a column, each with its next deadline, their lines joining into one: the earliest, highlighted, which the core actor arms its one timer for. The point: one timer serves every behaviour, set again after every message.](../images/core-deadlines.png)

If the earliest deadline hasn't moved, the timer is left as it is. If no deadline is left, the timer is stopped.

### Saving

Saving is done by `core_db_sync`, a module without a thread that the core actor calls. When the layers change a device, it marks the device as changed; every other row is marked due by the module that owns it. It keeps at most one save job with the store, and submits the next once the store answers. A save job writes one `CoreDbSyncRow`: a queued delete of a device's or a sensor's rows, a device's row and its items' rows, or one rule, schedule, resource link, alarm row, scene, group, coordinator pin or virtual sensor. A queued delete goes first; then a changed device and one of the other rows take turns. Nothing is written in a run whose load of zll.db failed. A failed delete or device save is due again and tried after `CORE_DB_SYNC_RETRY_AFTER_MS`, the first failure and the first success after it logged; another row is written again once it changes. At the stop, the core reports stopped once nothing is due, or once saves fail.

![A row of device slots, some marked changed, and below them one save job, highlighted, submitted to the store and answered; below it the other rows, rule, schedule and the rest, one per save job, taking turns with the devices. The point: only one save job is with the store at a time.](../images/core-save.png)

A save job writes at most `MODEL_DB_ITEMS_WRITE_MAX` items of a device. A device with more changed items stays marked, and its next save job writes the rest.

### Start and stop

The supervisor starts its components in order, store first and network 0 last, and stops them in reverse.

![A sequence diagram with four lifelines: supervisor, core actor, store and network 0. The supervisor starts the core actor. The core actor sends the store a load job and, once it is done, restores every kept device before it reports started, which is highlighted. Only then does the supervisor start network 0, whose state "up" tells the core actor the coordinator, followed by how long joining stays open. While running, save jobs go to the store one device at a time. At the stop, network 0 stops first. The core actor then saves every item due, one device at a time, and reports stopped, which is highlighted, only after the last save is answered. The store stops last.](../images/core-lifecycle.png)

Because the core actor reports started only after the load, every kept device is known before network 0 starts, and none is taken for a new one. Because it reports stopped only after the last save, the store is still running when the final items are written.

### A rule

A press of a switch sets two items, and only one of them triggers the rule below.

![Three columns. On the left, the two events of one press of a switch: state/buttonevent set to 1002 on /sensors/7, and state/lastupdated, stamped by the same press. In the middle, rule 3's conditions: state/buttonevent eq 1002, read as 1002 though not its own event, and state/lastupdated dx, its own event, any set; both hold. The buttonevent's arrow is dashed and marked not a trigger, since a dx's item alone triggers the rule; the lastupdated's arrow triggers it. Under the conditions the rule is pending, highlighted, which Rules_OnItem marks when every condition holds. On the right, its actions in order, PUT /groups/1/action with on true and PUT /lights/3/state with alert select, each answered 200, run by Rules_Turn through api_write as a client's would be. A note says a GET, a DELETE or an answer other than 200 ends the rest.](../images/rule-run.png)

The rule fires at the core's next turn, never inside the event, so both items of the press are set before its actions run.

A condition holds only on the event that made it so. A set that doesn't change the value holds no condition, with one exception: `dx` on `lastupdated` or `lastannounced` holds at every set. That is how a rule fires again when the same button is pressed twice.

![A step line of one item's value over six sets, 0, 1, 1, 2, 3, 0, above a grid of five conditions on it, eq 1, ne 1, gt 1, lt 1 and dx, with a mark where each holds on its item's event. Each holds only when that event made it so: eq and ne only on a set that changed the value, gt and lt only where it crossed 1, dx at every change, so the second set of 1 holds for none. Notes say an event of another item only reads this one, and that ddx, in and not in wait on time while stable never triggers.](../images/rule-edges.png)

### A schedule

A schedule waits until its time, runs its command, and then either waits for its next time or ends.

![A state machine of a schedule: waiting, due, disabled and deleted. At its time a waiting schedule is due; a weekly one, or a timer with runs left, goes back to waiting, the timer from its last time; the rest end disabled, or deleted with autodelete, its default. A PUT moves it between waiting and disabled, and DELETE removes it from any state.](../images/schedule-life.png)

## Rules

- Only the core thread touches the model and the device layer. An actor that calls `CoreActor_*` must run on that thread; one moved elsewhere has to send messages instead.
- The store owns a load or save buffer from the moment the job is handed in until it answers. Handing it one save at a time is what keeps a buffer from being overwritten.
- A call from outside the message handler that changes a deadline must set the timer again, as the request and cancel calls do. Otherwise nothing fires until the next message arrives.
- Start and stop rely on the order of components in `app_setup.c`. Putting the model after network 0, or the store after the model, breaks them with no error.
- The log never holds a key. A new log line must not print key material from network 0's messages.
- There is one watcher of device events, set before the runtime runs. An event's pointers are valid only during the call, so a watcher copies what it keeps.
- Each APS request sent, confirm and indication is handed to the watcher as it happens; the REST API pairs a request with its confirm and keeps them only while a socket asks for them.

## Testing

```
cd build && ctest -R 'integration.core_actor|unit.core'
```

`unit.core` drives a `Core` with no thread, its clock set by hand and its sink the suite's: a join asks a request through the sink, the load and its restore, a write saved, a delete and a refusal told. The integration suite runs the actor twice on one database, with a scripted stand-in for network 0. The first run interviews a device and saves it; the second loads it back. `unit.core_db_sync` calls `core_db_sync` with a stand-in for the store that accepts or refuses each job: the load and restore, the order the rows are written in, a refused row staying marked, the delete queues, and the flush at the stop. `unit.core_keypad` sets a keypad's items through `core_keypad` and checks them in the model.

## Related docs

- [model](model.md): the data the core actor saves and logs.
- [device](device.md): the behaviour it drives.
- [zigbee](zigbee.md): network 0, the other side of its messages.
- [runtime](runtime.md): queues, the timer actor and starting and stopping.
- [rest](rest.md): the REST actor, which calls into it on the same thread.
- [webapp](webapp.md): the stats actor, which reads the model for the web app.
