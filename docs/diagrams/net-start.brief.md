# net-start

Question:  Who hears what while network 0 starts and stops, and in which order?
Point:     The supervisor hears STARTED only once the network is up and STOPPED only after the
           last save and the stop; the model hears each state before the supervisor, because the
           process may end as soon as STOPPED is reported.
Boxes:     supervisor, model, zigbee_actor, zigbee with the stack, store (zll.db)
Arrows:    START, the load job and its answer, Zigbee_Start, the state up to the actor, to the model,
           STARTED; a save job while up; STOP, the last save and its answer, Zigbee_Stop, the state
           stopped to the actor, to the model, STOPPED
Highlight: STARTED and STOPPED: what the supervisor waits for
Left out:  STARTING and STOPPING, a failed start, a scan, the stats actor, permit join
