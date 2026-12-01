# webapp-rounds

Question:  When does the stats actor gather a snapshot, and how long does a round last?
Point:     While a socket is open, a round starts a second after the last frame: the store, network
           0 and the http actor are asked, and the round ends when all have reported or 250 ms have
           passed, a late owner shown with its last report. A GET starts a round of its own, which
           fills the socket's place too.
Boxes:     lanes over three seconds: the rounds, the three owners' reports, the frames to the page
Arrows:    a frame from each round to the page
Highlight: the round that waits 250 ms for network 0
Motion:    a playhead at the real pace, 3.2 s in 3.2 s (STATS_ACTOR_PUSH_MS 1000,
           STATS_ACTOR_WAIT_MS 250), each round, report and frame lit as it comes; 5 s
Left out:  what core reads itself, the JSON, the http actor's places, a GET while a round is under
           way (it joins it)
