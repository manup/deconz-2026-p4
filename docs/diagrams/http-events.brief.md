# http-events

Question:  How does an event from a handler reach the open WebSockets, and what happens to a slow one?
Point:     A handler gets one place at a time to send its next event into. A queued event goes into
           every socket's own queue and must arrive, so a socket whose queue is full is closed. A
           latest event replaces the one a socket is still waiting to send, so a slow socket skips
           ahead and holds no other back. A droppable event goes only to sockets whose client asked
           for its kind, and is dropped, never closing one, where the queue is half full.
Boxes:     the handler; the place lent; the three kinds (queued, latest, droppable); two sockets per kind, with
           what each holds: a queue of events, or the one being sent and the newest waiting
Arrows:    the actor lends the place, the handler sends the event into it; the place to each kind;
           each kind to its sockets
Highlight: the three kinds
Left out:  streams, how many places a site may have, the store's ids and reader counts, frame
           deadlines and pings, message names
