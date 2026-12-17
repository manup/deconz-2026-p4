# net-save

Question:  When is the running network written to zll.db?
Point:     It is captured every second and written by what changed: what the network is (keys,
           link keys, children) at the next capture; the outgoing counters before they run a
           quarter of the stack's counter bank past what was written, since a restore skips only
           that far; everything else only once ten minutes passed since the last write.
Boxes:     lanes for the captures, what the network is, the counters' run since written, the rest,
           and the writes
Arrows:    none; time runs left to right
Highlight: the four writes: up, a device joins, a counter at the margin, quiet but changed
Motion:    a cursor sweeps the axis in 12 s of a 14 s loop, each write lit as it passes; not to
           scale (ZIGBEE_SAVE_CAPTURE_MS is 1 s, ZIGBEE_SAVE_IDLE_MS 10 min), as the lead says
Left out:  the last save before a stop, a save that fails, the buffer lent to the store
