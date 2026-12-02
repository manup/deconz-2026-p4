# aps-down

Question:  What becomes of requests while the network is not up?
Point:     Only an up network sends. On its way up or while its radio is away it holds what it
           takes; a failed start or a stop confirms everything at once; anything held past the
           deadline is confirmed timed out, or held when it waited for a save of the network, one
           its sender sends again sooner.
Boxes:     the network's states as the table sees them: coming up, up, lost, start failed,
           stopped; the deadline as a band true wherever a request is held
Arrows:    the changes of state: up, lost and back, fails, stop
Highlight: up, the one state that sends
Left out:  scanning and starting told apart, stopping, the actor's load and save (net-life), the
           device layer's side (prose)
