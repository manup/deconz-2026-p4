# keypad

Question:  What does a keypad send, and what does it get back from the alarm system?
Point:     Only Arm and Get Panel Status are answered, from the alarm system: the Arm by its
           code, with one notification, the status with the phase and the seconds left.
           Emergency, Fire and Panic are taken unanswered and set the system off only as a
           device of its mask would. What a client sees of the keypad, its panel and its
           action, are its own items, set without a frame to it.
Boxes:     keypad, the gateway as one participant, the event stream
Arrows:    Arm; the code checked; the two changed events; Arm Response; Get Panel Status and its
           response; Panic and the two events
Highlight: the two responses: all the keypad hears back
Motion:    each message in turn, 1.1 s apart, in the order the code sends them: the events
           go out before the Arm Response, as the change is told inside the arm
Left out:  what inside the gateway answers, the frame's bytes, the zone id, a malformed Arm, a
           keypad not added, the keypad's own polling interval
