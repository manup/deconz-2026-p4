# life

Question:  How does a network start, run and stop, and where is zll.db read and written?
Point:     The actor loads the kept network before zigbee starts and saves it once more before zigbee
           stops; a new network is formed only when nothing is kept, and a kept one that cannot be
           read fails the start. Once up, losing the RCP is a state of its own that ends by itself.
Boxes:     zigbee's states: SCANNING, STARTING, UP, LOST, FAILED, STOPPING, STOPPED
           the actor's steps around them, on a band: load, start fails, last save
Arrows:    load -> STARTING (kept, or new on a named channel); load -> SCANNING (new, no channel)
           -> STARTING; load -> start fails (unreadable); STARTING -> UP, STARTING -> FAILED;
           UP <-> LOST; stop: UP or LOST -> last save -> STOPPING -> STOPPED, other states
           straight to STOPPING
Highlight: start fails: nothing is formed over a kept network
Motion:    on the site, a first run played: nothing kept and no channel, so SCANNING, STARTING,
           UP, the RCP lost and back, a stop through the last save to STOPPED; each state lit
           1.8 s in a loop of 22 s. States follow events, not timers: not to scale.
Left out:  IDLE, SCANNING -> FAILED, the periodic save's policy, what the supervisor hears,
           the stack's own events
