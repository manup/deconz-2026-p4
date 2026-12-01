# runtime-sup

Question:  Which states does the supervisor pass, and what does each component's answer do?
Point:     Components start one at a time in their order and stop one at a time in the reverse;
           a FAILED while starting stops from the one below, a missed deadline from the one that
           missed it, and a stop or a failure while running from the last.
Boxes:     the five SupState values as states; the six components of a full run in their order
Arrows:    START; STARTED, the next one; STARTED by the last; FAILED and a passed deadline down to
           STOPPING; STOP or any FAILED from RUNNING; STOPPED or a deadline, the one below; the
           first one done; a STOP before any start
Highlight: STARTING, where each answer decides what comes next; on the site the state and the
           component under way
Motion:    one loop of 26 s, not to scale: a run that starts all six components, steps 1 to 6,
           runs, and stops them, steps 7 to 12, each step 1.2 s; the step numbers are Sup's own,
           one more per command
Left out:  a stop that comes while starting (kept until the current STARTED), the timer's start
           response, the log, a run of no components
