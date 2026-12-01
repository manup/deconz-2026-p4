# runtime-order

Question:  When something fails, which components are told to stop, and in which order?
Point:     The stop runs down from the last component that may hold something to the store: a
           component that reported FAILED while starting has let go and gets no stop; one that did
           not answer in time does; while running, every component does.
Boxes:     the six components of a full run, three times: started, the one that failed, not started
Arrows:    the stops, numbered in their order
Highlight: the failed component; on the site each stop in turn
Motion:    one loop of 18 s: each case's stops light in their order, 0.9 s apart; not to scale
Left out:  deadlines' lengths, the steps' numbers, a component given up on while stopping
