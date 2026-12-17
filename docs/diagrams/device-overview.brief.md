# device-overview

Question:  What is the device layer made of, and what does it talk to?
Point:     One entry file hands each event to its concern; four of the concerns are a pure machine
           with a file of glue around it; the layer has no thread or clock, the core actor turns it.
Boxes:     outside: the core actor (above), the REST API (above, right); model, zcl codecs, ddf, js
           (below)
           inside: device (the entry points); device_interview, device_bind, device_read,
           device_request, each over its machine (interview, bind_round, item_read, state_change);
           device_sensor, device_parse; device_match below them, above ddf
Arrows:    core actor -> layer: the network's events and the time; layer -> apsde: requests; layer -> core actor:
           events through the sink; REST -> core actor: commands and cancels; REST -> layer: reads
           what is offered and what is open; layer -> model: sets the tables; ddf -> layer: read-only;
           device_parse -> js; glue <-> machine: events down, actions up
Highlight: the four pure machines
Left out:  device_tag, device_stamp, device_sensor, device_inner.h, the stats page, the model's own sink, sizes
