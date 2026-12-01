# webapp-snapshot

Question:  How does a snapshot get from the process's threads to the page?
Point:     Nothing is gathered until someone waits for a snapshot: an open socket's lent place,
           or a GET. Then the stats actor asks each other thread for a copy of its own numbers,
           reads core's own state itself, and sends one snapshot that replaces the last.
Boxes:     page, http actor (io thread), stats actor (core thread), the other owners (store,
           network 0; the http actor is asked too)
Arrows:    the socket opened; the place lent; the wait until one is due; ask and report; the
           reads on core; the snapshot written and sent as the latest event; the frame to the
           page. Then the polled way: GET /stats joining the same round.
Highlight: the report each owner makes of itself
Motion:    each message in turn, 1.1 s apart, a token along its arrow; a loop of 16 s, the order
           alone (a frame is due a second after the last)
Left out:  the message names (plain words instead), the handshake's 101, timer ids, the wait's and the pace's milliseconds, slot counts,
           a refused message's fallback
