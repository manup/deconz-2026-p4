# core-frame

Question:  Which of the core's behaviours sees a device's frame, and who answers it?
Point:     apsde reads a frame's ZCL header once and hands the frame to the device layer, then
           group, then zcl_server, each told what the one before made of it; zcl_server answers
           what the coordinator serves, and the Default Response follows from the last word: none
           when responded to, SUCCESS when processed, an error when not processed.
Boxes:     apsde; the device layer, group, zcl_server; the three outcomes
Arrows:    the frame along the chain, taken or not passed on; zcl_server to its outcome
Highlight: zcl_server, whose outcome decides the answer
Motion:    one loop of 12 s, not to scale: a report of On/Off (processed, SUCCESS), then a Read
           Attributes of Time (not processed, responded to)
Left out:  the Mgmt_Lqi round, apsde's first receiver, which takes ZDP frames alone; the APS watch, IAS Zone's enrolment, quirks' replies, a frame of no known device, the
           error statuses one by one
