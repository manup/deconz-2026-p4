# core-frame

Question:  Which of the core's behaviours sees a device's frame, and who answers it?
Point:     A frame goes to the device layer, then group, then zcl_server, each handed what the one
           before made of it; zcl_server answers what the coordinator serves, and the Default
           Response follows from the last word: none when answered, SUCCESS when taken, an error
           when not taken.
Boxes:     a frame; the device layer, group, zcl_server; the three outcomes
Arrows:    the frame along the chain, taken or not passed on; zcl_server to its outcome
Highlight: zcl_server, whose outcome decides the answer
Motion:    one loop of 12 s, not to scale: a report of On/Off (taken, SUCCESS), then a Read
           Attributes of Time (not taken, answered)
Left out:  the APS watch, IAS Zone's enrolment, quirks' replies, a frame of no known device, the
           error statuses one by one
