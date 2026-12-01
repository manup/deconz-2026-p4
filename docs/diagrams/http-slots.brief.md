# http-slots

Question:  Why does a request get a 503 or a 504, and when is its slot free again?
Point:     Four requests at most are at their handlers, each with its body's slot. A fifth finds none
           and is answered 503, Retry-After: 1. A request whose handler has not answered in 2 s is
           answered 504, but its slot stays lent until the late answer comes.
Boxes:     four slot lanes over three seconds; requests a to h as bars; the clients' answers
Arrows:    none
Highlight: b's slot after its 504, lent still
Motion:    a playhead at the real pace, 3.2 s of the timeline in 3.2 s (HTTP_ACTOR_ANSWER_MS is
           2000), each request lit as it lends its slot and each answer as it is given; 5.4 s
Left out:  what the handlers are, a body's copy, the WebSocket's event slots, 414
