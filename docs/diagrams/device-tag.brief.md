# device-tag

Question:  How does a confirm find the machine whose request it confirms?
Point:     The request's 32-bit tag names its owner in the top four bits, and the owner's own tag
           below; a machine of the device layer's holds the device's slot, the machine's kind and
           the low six bits of its step, and a step that is not the machine's current one is dropped.
Boxes:     the two layouts as bit strips; an example; the four owners; the four kinds and four
           free; two confirms of the read waiting at step 37, one taken, one late
Arrows:    none
Highlight: the confirm taken; on the site, each field lit as DeviceTag_Split reads it, the kind in
           the key, then the late confirm one step behind
Motion:    one loop of 13 s, not to scale; the example tag 0x10000aa5 is owner 1 over
           DeviceTag_Make(4, DEVICE_TAG_READ, 37)
Left out:  the round of neighbour tables' tag, its ZDP sequence number; the frame counters a confirm updates
