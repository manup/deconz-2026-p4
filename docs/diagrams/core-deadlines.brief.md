# core-deadlines

Question:  How do six behaviours' deadlines share one timer?
Point:     After every message the core actor takes the earliest of the behaviours' next deadlines
           and arms its one timer for it, under a new id; an unchanged time sends nothing, no
           deadline stops the timer.
Boxes:     the device layer, group, schedule, rule, alarm, Daylight sensor, each with an example
           deadline; the earliest; the timer
Arrows:    each deadline into the earliest; the earliest to the timer
Highlight: the earliest, 120 ms, the device layer's
Motion:    one loop of 10 s, not to scale: the six compared in the code's order, the earliest so
           far marked, then the timer armed
Left out:  the timer's id arithmetic, the wall clock behind schedules and rules, the start response
