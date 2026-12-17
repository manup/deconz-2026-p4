# runtime-overview

Question:  What does the runtime run, and how do its actors reach each other?
Point:     Every actor sits on one queue, and each queue has one thread; threads meet only in the
           queues, which the vendored actor service fills. The runtime gives the service its memory
           and the threads.
Boxes:     one band per thread (core, timer, zigbee0, store, io, discovery), each with its actors and its queue;
           the actor service under them; the runtime's parts (rt, lifecycle, stats, rt_ids) and
           main below it
Arrows:    each queue to and from the service (sends out, copies in); the queue up to the actors its
           thread calls; main to rt; rt to the service (its memory)
Highlight: the six queues, the only way between threads
Left out:  queue capacities, memory sizes, ids, the service's own timeout thread, subscriptions
