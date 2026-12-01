# http-request

Question:  What happens to one request between the client and the handler that answers it?
Point:     A built-in file never leaves the io thread. Any other request lends its handler a body
           slot and comes back as an id in the store, sent from there in pieces. When the answer is
           late the client gets a 504, but the slot stays the handler's until its answer arrives.
Boxes:     four lifelines: the client, the http actor (io thread), the store, the handler (core thread)
Arrows:    three framed groups in order: a file; a request a handler answers (request with tag and
           slot, the handler writes the body into the store and answers with its id, the actor reads
           it piece by piece and lets it go); a request whose answer is late
Highlight: the late answer, which is what gives the slot back
Motion:    each message in turn, 1.1 s apart, a token along its arrow; a loop of 20 s, its timing
           the order alone, not the code's (the 504 comes 2 s after the request)
Left out:  message field lists, CORS and policy headers, 503 when no slot is free, 414, WebSocket
           upgrades (the same path, answered 101), pipelining, the connection's own timeouts
