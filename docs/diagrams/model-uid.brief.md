# model-uid

Question:  What is in a uniqueid?
Point:     Every uniqueid begins with its device's mac; a sub-device's adds its endpoint and, when the
           DDF states one, its cluster; a group's adds config/group's entry from the second on.
Boxes:     three character strips: a device, a sub-device, a group
Arrows:    none
Highlight: the mac, the same 23 characters in every one
Motion:    one loop of 9 s: the mac lit in all three, then each tail in turn
Left out:  upper-case rows deCONZ v2 left, the gateway's uuid, parsing errors
