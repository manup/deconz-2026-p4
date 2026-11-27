# zcl-overview

Question:  What is the zcl module, and who talks to it?
Point:     Two codecs turn Zigbee frames into fields and back for the device module and zcl_server;
           they keep nothing and never reach the network, which those two do.
Boxes:     zcl: the cluster-library codec and the device-profile codec, in a band; above them the
           device module and zcl_server, and net beside them; model beside the band; base under it
Arrows:    device down to zcl with what to send and the frames it received, back up with the
           octets and what a frame holds; device to net and back with frames as octets; model to
           the device-profile codec and back with a kept descriptor; both codecs down to base
Highlight: the two codecs
Left out:  function names, message ids, sizes and limits; core's one constant; js and ddf, which
           reach frames only through the device module
