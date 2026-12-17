# layers

Question:  Which module builds each layer of a Zigbee frame on the way out, and which takes it
           apart on the way in?
Point:     p4 builds and reads only the inside, the ZCL or ZDP frame, and only on the core thread:
           device with the zcl codecs; the DDF writes a ZCL command's payload and reads items. zigbee
           carries the frame and its APS fields as they are; the stack builds and takes apart
           APS and every layer under it. The stack's zdo is the one other place ZDP is read and
           written: requests to the coordinator and announcements.
Boxes:     one row per module, top to bottom in the order a frame goes out: the DDF and device on
           the core thread; zigbee, the stack's aps and the layers under it on the network thread;
           the RCP. Beside each, the frame as that module sees it: what it adds and reads, and
           what it only carries as one closed payload, down to Spinel.
           The stack's zdo beside aps.
Arrows:    down for the way out, up for the way in; between aps and zdo both ways
Highlight: the ZCL or ZDP frame, only in the rows that build and read it; below device it is
           part of the payload, unread
Left out:  the fields and bytes of every layer, APS acks, security and fragmentation, NWK, MAC
           and the Spinel link as rows of their own, the HDLC around Spinel, the zigbee message's
           encoding, function names
