# subdevices

Question:  How does a device relate to its sub-devices, and to /lights and /sensors?
Point:     A device is its MAC address; each sub-device adds its endpoint, and a sensor its
           cluster too. Each sub-device is also a light of /lights or a sensor of /sensors,
           and its uniqueid is what the commands path names.
Boxes:     the plug of the page's example; its three sub-devices with their types and items;
           /lights/<id>, /sensors/<id>
Arrows:    tree lines from the device to its sub-devices; each sub-device to the list it is in
Highlight: the sub-devices, by their uniqueids
Left out:  the items' values and lastupdated, the ids the lists give, how a DDF makes them
