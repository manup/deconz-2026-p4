# net-start

Question:  Who hears what while network 0 starts and stops, and in which order?
Point:     The supervisor hears STARTED only once the network is up and STOPPED only after the
           last save and the stop; the model hears each state before the supervisor, because the
           process may end as soon as STOPPED is reported.
Boxes:     supervisor, model, net_actor, net with the stack, store (zll.db)
Arrows:    START, the load job and its answer, Net_Start, the state up to the actor, to the model,
           STARTED; a save job while up; STOP, the last save and its answer, Net_Stop, the state
           stopped to the actor, to the model, STOPPED
Highlight: STARTED and STOPPED: what the supervisor waits for
Motion:    each message in turn, 1.1 s apart, in a loop of 22 s; the order is the code's, the pace
           is not (the RCP's start takes seconds, a save milliseconds)
Left out:  STARTING and STOPPING, a failed start, a scan, the stats actor, permit join
