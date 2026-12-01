# aps-tag

Question:  How does a confirm find its sender, and how is a late one told apart?
Point:     The tag holds the device's slot, the sender's kind and the low six bits of the
           sender's step; a confirm of an earlier step is ignored. An answer no sender waits for
           carries 0x7f and the device's index instead. net never reads it.
Boxes:     the tag's three fields over its sixteen bits, for an invented item read; the answer's
           tag; two confirms of the same read at different steps
Arrows:    none
Highlight: the confirm taken; on the site, each field as it is read, then the two confirms
Motion:    the three fields lit 1.8 s each, then the late confirm and the current one, in a loop
           of 12 s; the order is DeviceTag_Read's
Left out:  the neighbour round's coordinator slot, how a step wraps
