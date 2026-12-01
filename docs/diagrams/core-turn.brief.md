# core-turn

Question:  What does the core actor do with one message?
Point:     It reads the clock once, hands the message to the layer it is for, then always ends the
           same way: every behaviour is turned with that time (the device layer, group, schedule,
           rule, alarm, the Daylight sensor), the one timer is armed again for the earliest
           deadline, and the next device due is handed to the store. Start and stop are the
           exception: they load or flush and skip the rest.
Boxes:     a message; reading the clock; one step per sender (network 0, store, timer); the closing
           steps (turn, arm, save); start and stop on a lane of their own; below, where the closing
           steps send: network 0, the timer, the store
Arrows:    left to right through the steps; from each sender's step into the closing steps; down
           from the closing steps to the actors they message; what the layers tell comes back
           through their sinks
Highlight: the closing steps, run after every message
Motion:    one loop of 10 s, not to scale: a frame from network 0 through the clock and its step,
           then each closing step in turn and what it sends
Left out:  function names, log lines, the refusal counters, message names, the timer's id, the device layer's own
           deadlines and what they are for
