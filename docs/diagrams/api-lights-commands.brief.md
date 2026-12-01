# api-lights-commands

Question:  In what order does a light's state body go to the light, and what does the answer list?
Point:     The body's keys may come in any order; the commands always go in deCONZ v2's: on,
           brightness, effect none, one colour, the colour loop, alert, off. Of the colours xy
           wins over ct; the answer has a success per command in the same order.
Boxes:     an example body of five keys; the seven commands in their order, each key over its
           own; the four successes
Arrows:    none in the still; the commands follow one another
Highlight: on the site, each key dropping to its command, then each command with its success
Motion:    one loop of 12 s: the keys in the body's order, then the commands in theirs, as
           apiWriteLightCommands calls them; no timing of the code is claimed
Left out:  errors and their order, bri_inc and ct_inc, the fade in from off, a warning device
           and a covering, transitiontime
