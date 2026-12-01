# rest-request

Question:  What happens to one REST request between the http actor and the rest actor?
Point:     The http actor lends the request's body; the rest actor answers from the model on its own
           thread, writes the answer straight into the http actor's store and sends back only its id,
           which also gives the body back.
Boxes:     REST client, http actor, http store, rest_actor, core_actor, as lifelines
Arrows:    the request in; route and key; the model read by a plain call; the answer written into the
           store; HTTP_M_ANSWER with its id; the http actor copying it out and letting it go; the reply
Highlight: the answer written into the store
Motion:    each message in turn, 1.1 s apart, a token along its arrow; a loop of 10 s, the order
           alone, not the code's timing
Left out:  error answers, the 504 and 503 cases, the body's size, the resources' paths, OPTIONS
