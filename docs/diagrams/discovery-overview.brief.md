# discovery-overview

Question:  What does the discovery module talk to, and how does a client find the gateway through it?
Point:     The discovery actor, on its own thread, answers a search of SSDP's group to the searcher
           alone with where /description.xml is, sends NOTIFYs to the group, and answers
           /description.xml through the http actor; what it tells, the REST actor tells it.
Boxes:     the clients on the LAN, SSDP's group, the http actor (io thread), discovery_actor and
           discovery_ssdp (their thread), the REST actor (core thread)
Arrows:    M-SEARCH in through the group, NOTIFY out through it; the answer straight to the client;
           GET /description.xml through the http actor and back; ask and identity with the REST
           actor; plain calls to discovery_ssdp
Highlight: the answer, which carries LOCATION: where the description is
Motion:    one loop of 14 s, the order alone, not to scale: the identity asked and told, the
           NOTIFYs, a search and its answer, the description asked and answered, a caption naming
           each step
Left out:  the targets' names, the description's fields, the address chosen (discovery-address),
           when it asks and tells (discovery-timeline), --upnp, the counters
