# zigbee-poll

Question:  How does a frame reach a device whose radio is off?
Point:     The device layer sends to a sleeper only once it is heard: a poll comes up as its own
           net message, and what waits for the device goes out then; the stack, its parent, holds
           the frame until the device polls again and hands it over as the poll's answer.
Boxes:     the device layer, net, phoscon_zbstack as the parent, a sleeper
Arrows:    a read waits; the poll and its message up; the request down; held; the next poll; the
           frame; the answer up
Highlight: the poll's message: when the device layer may send
Motion:    each message in turn, 1.1 s apart, in a loop of 14 s; not to scale
Left out:  a sleeper whose parent is a router, which holds the frame instead; the confirm
