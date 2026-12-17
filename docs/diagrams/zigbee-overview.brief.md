# overview

Question:  Which modules does a Zigbee frame pass through, in and out, and on which thread?
Point:     The network thread owns the stack and the RCP; everything that understands a frame runs on
           the core thread; the two meet only through the zigbee actor's messages.
Boxes:     the RCP and a REST client (outside); phoscon_zbstack and zigbee on the network thread; the zigbee
           actor's messages between the threads; device, model and rest on the core thread
Arrows:    top row in: RCP -> stack -> zigbee -> messages -> device -> model
           bottom row out: REST client -> rest -> device -> messages -> zigbee -> stack -> RCP
Highlight: the zigbee actor's messages, the only crossing
Motion:    on the site, a frame travels the top row in, then a command the bottom row out, the
           crossing ringed as it passes; a loop of 12 s, not to scale
Left out:  the http actor and its thread, the store, the timer, zcl and ddf (inside device's work),
           message names, the request table's size
