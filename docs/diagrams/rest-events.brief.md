# rest-events

Question:  How does a request's handled event reach a WebSocket client?
Point:     The rest actor writes the event the moment the model tells it, but sends it only into a place
           the http actor has lent, and never while an answer is being written; until then it waits in
           the rest actor.
Boxes:     WebSocket client, http actor, rest_actor, core_actor, as lifelines
Arrows:    the handshake on /devices/requests answered with 101 and the requests stream; a place lent;
           a request handled, written at once, sent to that stream; then a POST that replaces an open
           request, so the old one ends in the middle of the new one's answer; its event waits and goes
           out once the answer is committed, just before HTTP_M_ANSWER
Highlight: the event that ends while an answer is being written
Motion:    each message in turn, 1.1 s apart, a token along its arrow; a loop of 18 s, the order
           alone, not the code's timing
Left out:  the queue's length, the stale time, dropped events, the deCONZ v2 event stream, message fields
