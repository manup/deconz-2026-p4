# device-item-read

Question:  How does a visit read a device's items due, and when does it give one up?
Point:     A visit reads its items one at a time in the DDF's order; each item has three attempts,
           a busy network costing one too; an item given up waits for its next interval, and a
           visit with nothing answered ends at once.
Boxes:     the states of ItemReadState: IDLE, SENT, ANSWER, WAIT; the visit's queue of three items
Arrows:    items due; confirmed; answered: the next, or none in time: the same again; the loop on
           SENT, answered early or a failed confirm; busy and its deadline; the visit's end, dashed
Highlight: on the site, the state and the item read, played through three items: one answered at
           once, one after its answer did not come, one after the network was full
Motion:    one loop of 24 s, not to scale: a state about 1.6 s, where the code waits up to 20 s
           for a confirm and 2 s (8 s for a sleeper) for an answer; attempts and steps counted as
           ItemRead_Handle counts them
Left out:  the end drawn from SENT, which an answer in ANSWER reaches too; the rest after a quiet
           visit (device-backoff); which items are due
