Question:  What is the program made of, and what does it talk to?
Point:     Each thread owns one thing outside (the sockets, the radio, the database) and the
           threads talk only by messages; everything known about the devices lives on the
           core thread, where the REST API and the stats page read it by plain function call.
Boxes:     outside: clients on the LAN, the DDF directories, the RCP (ConBee, RaspBee), zll.db;
           threads: io (http), discovery (discovery), core (rest, stats, the core actor with the model, supervisor), zigbee0 (zigbee, the Zigbee
           stack), store (store, SQLite), timer; the platform layer, POSIX and the Windows stub
Arrows:    clients to io, and to discovery by SSDP; io to discovery, rest and stats (http_msg.h); discovery to rest
           (discovery_msg.h); core to zigbee0 (zigbee_msg.h);
           core and zigbee0 to store (store jobs); zigbee0 to the RCP; store to zll.db;
           the DDFs into the model, indexed at start and each compiled when a device asks for it; rest and stats into the model by call
Highlight: the core actor, holding the model
Left out:  the main and log threads, queue sizes, the timer's and supervisor's messages to
           every actor (said in their blocks), file names
