# http-request

Question:  What happens to one request between the client and the handler that answers it?
Point:     A file of a site's web root never leaves the io thread. Any other request lends its handler a body
           slot and comes back as an id in the store, sent from there in pieces. When the answer is
           late the client gets a 504, but the slot stays the handler's until its answer arrives.
Boxes:     four lifelines: the client, the http actor (io thread), the store, the handler (core thread)
Arrows:    three framed groups in order: a file; a request a handler answers (request with tag and
           slot, the handler writes the body into the store and answers with its id, the actor reads
           it piece by piece and lets it go); a request whose answer is late
Highlight: the late answer, which is what gives the slot back
Left out:  message field lists, CORS and policy headers, the wait for a free slot, 414, WebSocket
           upgrades (the same path, answered 101), pipelining, the connection's own timeouts
