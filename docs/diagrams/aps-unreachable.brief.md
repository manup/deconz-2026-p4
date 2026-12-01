# aps-unreachable

Question:  When is a device taken as unreachable, and when is it reachable again?
Point:     Failed and timed-out confirms count in a row, whichever sender sent them; a delivered
           one clears the count and "no room" leaves it. One more than DEVICE_UNREACHABLE_AFTER
           marks the device unreachable: no item reads and no REST sends go to it until a frame
           or a poll is heard from it.
Boxes:     a row of confirms, the count under each, the device's state as a bar
Arrows:    none; confirms come left to right
Highlight: unreachable
Motion:    an amber ring steps from confirm to confirm, 0.55 s each, in a loop of 16 s; not to
           scale: the confirms come as the senders send
Left out:  interviews and binding rounds, which ignore it (said in a line); sleepers
