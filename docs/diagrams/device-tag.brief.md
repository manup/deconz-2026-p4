# device-tag

Question:  How does a confirm find the machine whose request it confirms?
Point:     The request's 16-bit tag holds the device's slot, the machine's kind and the low six bits
           of its step; the confirm carries it back, and a step that is not the machine's current
           one is dropped. An answer to a device, which no machine waits for, has a tag of its own.
Boxes:     the two layouts as bit strips; an example; which sends carry an answer's tag; the five
           kinds and three free; two confirms of the read waiting at step 37, one taken, one late
Arrows:    none
Highlight: the confirm taken; on the site, each field lit as DeviceTag_Read reads it, the kind in
           the key, then the late confirm one step behind
Motion:    one loop of 13 s, not to scale; the example tag 0x0aa5 is DeviceTag_Make(4,
           DEVICE_TAG_READ, 37)
Left out:  how the neighbour round's tag names the coordinator; the frame counters a confirm updates
