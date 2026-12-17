# receiving

Question:  Where does a frame from the air go, and what sorts it on the way?
Point:     The frame is sorted twice, by the stack and by the device lookup; after that no one owner
           takes it: everything waiting on that device looks at it, and the device's DDF sets its
           items from it.
Boxes:     the RCP; phoscon_zbstack with its two side exits (an announcement becomes a join, a ZDP
           request to the coordinator is answered there); zigbee; the device lookup with its two side
           exits (added, dropped); the step that offers the frame to what waits, and the waiters
           (interview, binding round, item read, request, OTA answer); the DDF parse; the model
Arrows:    down the spine from the air to the model; out to the side at each sort; from the offer
           to each waiter
Highlight: the offer to everything that waits
Left out:  the order the waiters are asked in, counters, joins' and leaves' other events, polls,
           address changes, message names
