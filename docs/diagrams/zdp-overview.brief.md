# zdp-overview

Question:  What is the zdp module, and who talks to it?
Point:     The device profile codec turns the frames of Zigbee's device profile into fields and
           back for the device module; it keeps nothing and never reaches the network, which
           device does.
Boxes:     zdp: zdp_codec, in a band; above it the device module, and zigbee beside it; model beside
           the band; base under it
Arrows:    device down to zdp with what to send and the frames it received, back up with the
           octets and what a frame holds; device to zigbee and back with frames as octets; model to
           the codec and back with a kept descriptor; the codec down to base
Highlight: the codec
Left out:  function names, message ids, sizes and limits; the stack's own ZDO, which answers for
           the coordinator below zigbee; zcl_server, which only reads a node's manufacturer code
