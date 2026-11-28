# core-overview

Question:  What does the core actor sit between, and how does each neighbour reach it?
Point:     The core actor is the one place the threads meet the pure layers, device, zcl_server, group, schedule, rule and model:
           actors on other threads reach it only by messages, the REST and stats actors share its
           thread and call it directly, and the layers inside it never see a thread or a clock.
Boxes:     the core queue's thread as a band: the supervisor, the core actor (with the device layer,
           zcl_server, group, schedule, rule, rule_action and the model inside it), the REST and stats actors; above it, on threads of their own:
           network 0, the timer, the store
Arrows:    messages across the band's edge, each neighbour's request one way and its answer back;
           start and stop from the supervisor; plain calls from REST and stats, device events and the schedules' and rules' actions rule_action has not mapped back
Highlight: the core actor, and the pure layers inside it
Left out:  the http actor and its thread, message names, queue sizes, what the layers do inside
