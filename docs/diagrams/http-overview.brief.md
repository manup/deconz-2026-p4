# http-overview

Question:  What does the http module own, and how does it reach the actors that answer requests?
Point:     One io thread owns every socket and connection; the handlers on the core thread never touch
           a socket. Requests and answers cross as messages; bodies cross through two pieces of
           memory both threads use: the body slots going in, the store coming back.
Boxes:     clients (outside); http_actor and http_conn on the io thread; the body slots and the store
           between the threads; a site's handler (the stats actor or the REST actor) and the
           supervisor on the core thread
Arrows:    clients <-> http_actor; http_actor drives one http_conn per connection; supervisor ->
           http_actor (start, stop); http_actor -> slots -> handler (the request's body); handler ->
           store -> http_actor (answer and event bodies); request and answer messages between
           http_actor and handler
Highlight: the body slots and the store, the only memory both threads touch
Left out:  ports, counts, sizes, the codecs inside http_conn, the stats counters, message names
