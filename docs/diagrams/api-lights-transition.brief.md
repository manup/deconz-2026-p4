# api-lights-transition

Question:  What does a client see while a light moves with a transitiontime?
Point:     The success gives the target at once; GET follows the light's reports as it moves,
           and each report that changes the state comes as a changed event.
Boxes:     two charts of brightness over time, transitiontime 20 and 80: the light's own level,
           GET's bri with each report
Arrows:    none
Highlight: on the site, now: a playhead and GET's value
Motion:    one loop of 11 s in real time; the reports are an example light's, at its pace, which
           the gateway does not set
Left out:  how long the gateway waits before it reads back, the change's timeout, the fade in
           from off, colour transitions, groups
