# neighbors

Question:  How old is a neighbour table, and whose tables are read?
Point:     The gateway reads one table a minute: the coordinator's 30 s after the network is
           up, then each reachable router's in turn, then the coordinator's again. A table is
           as old as the round; an unreachable router is skipped, its table kept as last read;
           an end device keeps none and shows up in its parent's.
Boxes:     the coordinator, two reachable routers, an unreachable router, an end device; the
           reads in time
Arrows:    the mesh's links; time along the reads
Highlight: on the site, the device whose table is read; still, router 1
Motion:    one loop of 18 s, 3 s a read, not to scale: DEVICE_NEIGHBORS_FIRST_MS is 30 s,
           DEVICE_NEIGHBORS_EVERY_MS a minute after the last table was read; a token from the
           coordinator to a router for its Mgmt_Lqi_req
Left out:  pages of a table, the answer's timeout, a read deferred while the network is busy,
           the table's fields
