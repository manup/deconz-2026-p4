# requests

Question:  What becomes of a request the model sends to the network?
Point:     Every request leaves through exactly one confirm, whichever way it goes: refused at
           once, refused, held for a save or timed out while queued, or answered by the stack once sent.
Boxes:     model (the client), Zb_Stack (outside); net_actor's decode; net_flow's two states for a
           request, queued and sent; one confirm bar along the bottom
Arrows:    model -> decode -> queued -> sent -> Zb_Stack, the stack's confirm back to sent;
           from each step one arrow down into the confirm bar, labelled with the statuses that
           leave there; the bar back to the model
Highlight: the confirm bar: one per request
Motion:    on the site, a request travels model, decode, queued, sent, the stack and back, down
           into the confirm and back to the model; then one the full table refuses leaves from
           decode. A loop of 12 s; event order only, no deadline is shown.
Left out:  tag numbers, the table's size, the deadline's length, the stack's retry statuses,
           permit join, indications
