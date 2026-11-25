# rest-overview

Question:  What is the rest module made of, and what does it talk to?
Point:     The REST API runs on the core thread beside the model, so it answers from the model by
           plain calls; the http actor, the store and the supervisor it reaches only by messages.
Boxes:     core thread: the supervisor, rest_actor, the helpers (rest_route, rest_keys, rest_api), the
           resources (rest_config_api, rest_devices_api, rest_devices), core_actor with the model;
           http thread: the http actor, a REST client above it; store thread: the store, zll.db below it
Arrows:    client <-> http actor over HTTP and WebSocket; http actor <-> rest_actor in messages;
           rest_actor <-> store in jobs; store <-> zll.db; supervisor -> rest_actor start and stop;
           the resources <-> core_actor in plain calls
Highlight: rest_actor, the only part that sends or takes messages
Left out:  the http store, the web app's site, message names, the resources' paths, counts and sizes
