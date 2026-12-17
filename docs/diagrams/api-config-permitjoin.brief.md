# api-config-permitjoin

Question:  How long does joining stay open, and how does a client see what is left?
Point:     PUT /config opens joining for its seconds from now; a later PUT replaces what is
           left, 0 closes at once. GET /config's permitjoin is the seconds left, rounded up,
           0 once closed.
Boxes:     the PUTs' values on a time line, the open windows, GET's permitjoin in each second
Arrows:    each PUT down to the window it opens, replaces or closes
Highlight: on the site, now: a playhead, the PUT it passes and the second GET answers
Motion:    one loop of 17 s in real time: network 0 tells the core actor the end, now + seconds;
           CoreActor_JoiningSecondsLeft gives the milliseconds left rounded up to the second, so a
           window of 4 s answers 4, 3, 2, 1, then 0
Left out:  unlock, the 503 of a network not up, the routers, which open with the gateway, the
           Mgmt_Permit_Joining_req itself, the 254 s limit
