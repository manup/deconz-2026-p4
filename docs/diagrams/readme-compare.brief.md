# readme-compare

Question:  How is p4 different from the deCONZ a visitor knows?
Point:     In deCONZ v2 the stick's firmware runs the Zigbee network; in p4 the network runs in the
           process on the host and the stick, with Phoscon RCP, is only the radio; both use the same
           zll.db and DDFs.
Boxes:     the two stacks, host and stick; zll.db and the DDFs between them
Arrows:    the links: a serial protocol, Spinel; 802.15.4 to the devices
Highlight: where the Zigbee network runs in each
Left out:  the GUI's parts, the REST plugin, firmware versions, the web app's details
