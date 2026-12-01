# device-indication

Question:  What does the device layer do with a frame from a device?
Point:     Device_OnIndication hands each frame to every part that may wait on the device, in a
           fixed order: the machines' answers, the items through their parse, the requests'
           verdicts, then what waited for the device to be awake, and the devices' own items last.
Boxes:     the twelve calls in their order, the parse highlighted
Arrows:    the order, as a snake; a dashed exit after the OTA check for a device without
           resources whose frame no interview awaits
Highlight: the parse, in the still; on the site, each step lit as an attribute report passes it
Motion:    one loop of 16.4 s, not to scale: 1.2 s a step
Left out:  stamps, the frame counters, the neighbour round's answers, which steps a frame the
           interview took skips
