# device-step

Question:  How does a machine's request go out, and how does what comes back find that machine?
Point:     A machine only answers events with actions; the layer sends its request tagged with the
           device, the machine and the step, and hands the confirm and the answer back as events of
           that step; anything of an older step is counted and dropped.
Boxes:     four lifelines: a machine, the device layer, the network (through the core actor), the
           device
Arrows:    SEND -> a tagged data request -> the frame; the confirm, by its tag -> CONFIRMED -> WAIT;
           the device's answer -> an indication, by its sequence number -> ANSWER -> the next SEND;
           as a framed alternative to everything from the first confirm on: no confirm by the
           machine's deadline -> DEADLINE -> the same request under a new step, and the old step's
           confirm, late, dropped (item_read and state_change wait less for a confirm than the
           network takes to give up; the interview waits longer, so it never sees this)
Highlight: the tag on the request and the confirm, and the stale confirm dropped
Motion:    each message lit in turn by Replay, 1.1 s apart, in a loop of 19 s
Left out:  the tag's bit layout, attempts and timeouts, which codec frames what, the busy case
