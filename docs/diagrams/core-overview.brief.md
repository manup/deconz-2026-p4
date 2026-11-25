# core-overview

Question:  What does the core actor sit between, and how does each neighbour reach it?
Point:     The core actor is the one place the threads meet the pure model and device layers:
           actors on other threads reach it only by messages, the REST and stats actors share its
           thread and call it directly, and the layers inside it never see a thread or a clock.
Boxes:     the core queue's thread as a band: the supervisor, the core actor (with the device layer
           and the model inside it), the REST and stats actors; above it, on threads of their own:
           network 0, the timer, the store
Arrows:    messages across the band's edge, each neighbour's request one way and its answer back;
           start and stop from the supervisor; plain calls from REST and stats, device events back
Highlight: the core actor, and the two pure layers inside it
Left out:  the http actor and its thread, message names, queue sizes, what the layers do inside
