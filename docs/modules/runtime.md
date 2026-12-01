# Runtime

## Overview

The runtime hosts every actor in p4. It runs the vendored actor service and gives each message queue a thread of its own. It also holds the few messages all actors share: timeouts, starting and stopping, and stats reports.

![Six thread bands in a row across the top: core, timer, net0, store, io and discovery. Each band ends in its own highlighted queue, and the thread calls the actors above it from that queue. The core thread carries four actors, the supervisor, the model, the REST API and the web app's stats. The timer thread carries the timer, which is part of the runtime. The other four each carry one actor of another module: the network, the store, http and discovery. Under the bands, one wide block, the vendored actor service, connects to every queue: a message sent is copied into its receiver's queue. At the bottom, main sets up rt, and rt gives the service its memory. Beside rt are the runtime's other parts: lifecycle, stats and rt_ids.](../images/runtime-overview.png)

Threads meet only in the queues. An actor reaches an actor on another thread only by a message.

## Parts

**rt** runs the actor service and owns its memory and threads. The memory is one fixed block. Nothing goes back until shutdown, which frees it all at once and joins every thread. Some threads only wait for messages. Others, like the network's, run a loop of their own and take their messages between rounds. There is one runtime per process.

**timer** turns timeouts into messages, so no actor has to watch a clock. An owner arms a one-shot timer under an id it picks and gets a message when it runs out. The table of timers behind it is given the time instead of reading a clock, so tests run it without one.

**lifecycle** is what the supervisor and every component say to each other. A component answers a start with STARTED or FAILED, and a stop with STOPPED. One that fails while it runs reports FAILED on its own. Each command carries the supervisor's step as its tag, and the answer carries it back.

**stats** is the report an actor gives of itself for the web app: its memory and its counters. The owner fills it in on its own thread and sends it as a message, so no other thread reads the owner's state.

## Interface

The overview shows which actor sits on which thread. Besides that:

- **main** sets the runtime up and shuts it down.
- **Every actor** sits on one queue and sends through rt. Its queue's thread calls it with whatever arrives.
- The **supervisor and its components** speak lifecycle.
- The **supervisor, the model and the stats actor** arm timers.
- The **stats actor** asks the store, the network and http for their reports, and reads rt's own counters directly.

## How it works

### One queue, one thread

Each queue has one thread, and every actor on that queue runs on it. The figure shows the core queue, which carries four actors.

![The core queue across the top, three messages waiting in it oldest first, a network indication for the model, an HTTP request for the REST API and a timer expiry for the supervisor, then a free slot drawn dashed. Below, in the core thread's band, AM_WaitMessageQueue sleeps until a message comes and hands over to AM_Tick, which takes the oldest message and calls the callback of the actor it is for: supervisor, model, rest or stats, with the model highlighted. Then the thread waits again. The point: the actors of a queue take turns on its one thread, so while one callback runs every message behind it waits.](../images/runtime-queue.png)

A queue holds a fixed number of messages. A message that finds it full is not copied, and the sender is told.

### One message

A message is never shared between threads. The sender fills one in from a shared pool, and the service copies it into the receiver's queue.

![A row of six steps, left to right. In the sender's thread band, Rt_NewMessage takes a message from the shared message pool, msg_put_* fills it in, and Rt_Send hands it over. It is copied into the receiver's queue, which is highlighted, and the receiver's thread takes it from there: AM_Tick takes the next copy and calls the actor, which reads it in place. A dashed arrow runs from Rt_Send back down to the pool: the sender's message goes back at once, delivered or not. Under the queue, a note says a full queue takes no copy, and Rt_Send reports and counts it. Under the actor, a note says the next message overwrites the copy.](../images/runtime-message.png)

After Rt_Send the sender's message is gone, so the sender never touches it again. The receiver's copy lasts only while its callback runs, so an actor copies out anything it keeps. A failed send is the sender's to handle. Nothing retries it.

### Timers

The timer actor has a thread of its own. It keeps a table of armed timers and checks it once a tick.

![On the left, the timer thread's round in a band: AM_Tick takes the start and stop messages, TimerTable_TakeExpired takes every timer that has run out, earliest first, and U_thread_msleep sleeps one tick of 10 ms, then the round begins again. In the middle, the table of armed timers, a row each by owner and id: the supervisor's step 6, the model's timer 812, highlighted at 0 ms left, and the stats actor's. On the right, any actor arms or stops a timer with TIMER_M_START and TIMER_M_STOP, a start refused when every row is taken, and the model's row goes out as TIMER_M_EXPIRED to its owner's queue. The point: a timer is sent on the first round after it runs out, at most a tick late.](../images/runtime-timer.png)

### Starting and stopping

The supervisor starts the components one at a time and waits for each to answer before it starts the next. It stops them in reverse order, at shutdown or when one fails.

![A state machine of the supervisor, IDLE, STARTING, RUNNING, STOPPING and STOPPED, with the six components in their order under it. Starting loops once per component until the last has started; any failure leads down to stopping, which loops once per component in the reverse order until the first is done. A FAILED while starting stops from the component below, since it has let go; a missed deadline stops from the component itself, since it may hold something.](../images/runtime-sup.png)

Each command goes out with the step as its tag and with a deadline of its own. A component only has to answer each command with the tag it got. The order is `app_setup.c`'s, store first and network 0 last.

Where the stops begin depends on how and when a component failed. The next figure shows three cases.

![Three rows of the six components, each a case. In the first, store, model and rest have started and http answers FAILED: the stops go to rest, model and store, numbered 1 to 3, and http gets none. In the second, http does not answer in time: it gets the first stop, then rest, model and store. In the third, every component runs and http fails: all six are stopped, network 0 first and the store last. The point: a stop runs down from the last component that may hold something, and a component that reported FAILED while starting is not told to stop.](../images/runtime-order.png)

### A start and its deadline

The supervisor arms a timer for every command it sends. The figure shows a start answered in time and a start never answered.

![A sequence with four lifelines: supervisor, timer, a component, and the next component. The supervisor sends the component LIFECYCLE_M_START with tag 4 and arms TIMER_M_START with id 4 as its deadline. The component starts, which may take seconds. In the first alternative, it answers in time with LIFECYCLE_M_STATE 4, STARTED. The supervisor then sends LIFECYCLE_M_START with tag 5 to the next component, stops timer 4 and arms timer 5. A TIMER_M_EXPIRED with id 4 still arrives, highlighted, and is ignored because it isn't step 5. In the second alternative, the component never answers. Timer 4 expires while step 4 is current, and the start counts as failed.](../images/runtime-deadline.png)

Stopping a timer can't take back an expiry that's already on its way, so the supervisor puts its step into the timer's id and ignores any expiry from an older step.

## Rules

- A callback must not block or wait. Every other actor on its queue waits with it, and the core queue carries four, the supervisor among them.
- A thread started with Rt_StartThread must return once AM_Tick returns 0 or Rt_IsRunning() is 0. Otherwise Rt_Shutdown waits for it forever.
- An actor that stops or re-arms a timer may still get one expiry from before. It tells them apart by the timer's id, as the supervisor does with its step.
- Anything that may take a while, such as a start or a stop, is a notification carrying its own tag, not a request. The service answers a late request itself with a timeout, so the asker would get two answers.
- A component that answers a start with FAILED must already have released everything it took. It won't be told to stop.
- Every queue and actor id is in rt_ids.h. The service takes a second actor under an id already in use without an error, and every message keeps going to the first one.

## Testing

```sh
cd build
ctest -R 'timer_table|lifecycle'
```

This runs the timer table's unit and fuzz tests, and the supervisor, the timer and the runtime together on their real threads. Each lifecycle scenario runs in a process of its own, because there is one runtime per process.

## Related docs

- [Architecture](../architecture.md): the whole process, and which actor runs where.
- [Testing](../internal/testing.md): the test levels.
- The headers: `rt.h`, `timer.h`, `lifecycle.h`, `stats.h` and `rt_ids.h` in `src/runtime`, and the actor service's `actor/plugin.h` in `vendor/actor_model`.
