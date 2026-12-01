# keypad

Question:  What does a keypad send, and what does it get back from the alarm system?
Point:     Only Arm and Get Panel Status are answered, from the alarm system: the Arm by its
           code, with one notification, the status with the phase and the seconds left.
           Emergency, Fire and Panic are taken unanswered and set the system off only as a
           device of its mask would. What a client sees of the keypad, its panel and its
           action, are its own items, set without a frame to it.
Boxes:     keypad, zcl_server, core with the alarm system, the event stream
Arrows:    Arm, Alarm_KeypadArm, the two changed events, the notification, Arm Response;
           Get Panel Status, Alarm_KeypadPanel, its answer, its response; Panic,
           Alarm_Trigger, the two events
Highlight: the two responses: all the keypad hears back
Motion:    each message in turn, 1.1 s apart, in the order the code sends them: the events
           go out before the Arm Response, as the change is told inside Alarm_KeypadArm
Left out:  the frame's bytes, the zone id, a malformed Arm, a keypad not added, the keypad's
           own polling interval
