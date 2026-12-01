# rest-streams

Question:  Which WebSocket gets which events?
Point:     A socket on /devices/requests gets the handled events alone. A socket on any other path
           is deCONZ v2's stream, no API key asked: it gets the changes, and p4's own kinds, APS
           and graphics, only after its client asked for them, so a deCONZ v2 client never sees one.
Boxes:     four sockets as rows, four kinds of event as columns
Arrows:    none: a mark in each cell
Highlight: p4's own kinds, where a client asked for them
Left out:  how the http actor queues and drops (http-events), the event's JSON, the 20 a second's
           window, the kinds turned off again
