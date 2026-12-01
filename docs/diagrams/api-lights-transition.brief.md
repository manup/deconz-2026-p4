# api-lights-transition

Question:  What does a client see while a light moves with a transitiontime?
Point:     The success gives the target at once; GET follows the light's reports as it moves.
           The gateway waits 5 s for the value, or the transition and 1 s when that is longer,
           so a slow transition is not read or sent again midway.
Boxes:     two charts of brightness over time, transitiontime 20 and 80: the light's own level,
           GET's bri with each report, the wait, where it finishes
Arrows:    none
Highlight: on the site, now: a playhead and GET's value
Motion:    one loop of 11 s in real time; the reports are an example light's, at its pace, which
           the gateway does not set; the wait is deviceTransitionWait's, tenths of a second times
           100 plus DEVICE_TRANSITION_SETTLE_MS, when longer than STATE_CHANGE_STATE_MS
Left out:  the change's longer timeout, the fade in from off, colour transitions, groups
