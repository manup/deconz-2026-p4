# aps-table

Question:  How does the network's one request table fill and empty?
Point:     Every device's requests share ZIGBEE_REQUESTS_CAPACITY slots: held, queued, while the
           network comes up; sent, oldest first, while it is up and the stack has room; each
           slot freed by its confirm; the next request finds no room when all are held and is
           confirmed at once. The table does not know devices.
Boxes:     the slots, each free, queued or sent, with an invented device's letter
Arrows:    none
Highlight: on the site, the "no room" a full table answers
Motion:    nine snapshots, 1.2 to 2.4 s each, filling a loop of 14 s, a line saying what changed;
           not to scale: real requests come and go in milliseconds
Left out:  the deadline, the stack's own room, the tags
