Question:  What does deCONZ p4 sit between?
Point:     Everything Zigbee runs in the one process on the host; the radio stick is only a radio.
Boxes:     browser, REST client; the process with the web app and REST API, the devices, the Zigbee network; the DDFs, zll.db; the ConBee or RaspBee; the Zigbee devices
Arrows:    HTTP on one port down to the process; the DDFs read, zll.db read and written; Spinel over USB or a UART to the stick; 802.15.4 to the devices
Highlight: the process
Left out:  threads, modules, the second web app port, the user's own DDFs, option names
