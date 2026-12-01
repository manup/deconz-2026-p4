Question:  What happens to a REST command, from the POST to the device and back?
Point:     The POST is answered as soon as the model has opened the request; whether the
           device got there arrives later, on a WebSocket, once the device's own report says so.
Boxes:     the REST client, http (io thread), rest and the core actor with the model (core thread), net (net0
           thread), the device beyond the RCP
Arrows:    the request in to the model and its id straight back; the frame out to the device
           and its confirm; the device's report up to the model; the handled event out
Highlight: the two answers the client gets: the id now, the outcome later
Motion:    one loop of 16 s, not to scale: the messages in order, 1.1 s apart
Left out:  the timer turn that sends the frame, the event slot the http actor lends first,
           reads and retries, the stack's own frames, keys and routes
