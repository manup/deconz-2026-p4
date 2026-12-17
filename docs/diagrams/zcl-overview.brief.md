# zcl-overview

Question:  What is the zcl module, and who talks to it?
Point:     The cluster library codec turns Zigbee Cluster Library frames into fields and back for
           the device module and zcl_server; it keeps nothing and never reaches the network, which
           those two do.
Boxes:     zcl: zcl_codec and zcl_spec, in a band; above them the device module and zcl_server, and
           zigbee beside them; base under the band
Arrows:    device down to zcl with what to send and the frames it received, back up with the
           octets and what a frame holds; device to zigbee and back with frames as octets; the codec
           down to base
Highlight: the codec
Left out:  function names, message ids, sizes and limits; zdp, the device profile's codec, which
           has a figure of its own; js and ddf, which reach frames only through the device module
