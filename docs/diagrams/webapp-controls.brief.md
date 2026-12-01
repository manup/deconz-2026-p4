# webapp-controls

Question:  What happens when someone moves a light's slider or opens joining on the page?
Point:     The write goes through the REST API with the pasted key, and its answer only says the
           command was taken; what the control shows comes from the device's report in a later
           snapshot. Until then the page holds the value it asked for.
Boxes:     page (a key held: the device table, the joining control), the core thread (REST actor
           and model), the stats actor (the snapshot), the device
Arrows:    once a device: its sub-devices and their commands listed, which decides the controls;
           POST of a command, taken; the command to the device; its report into the model on the
           core thread; the stats actor reading the model in its next round; the next snapshot
           back to the page, which lets the hold go. Joining: PUT /config, and
           the next snapshot says it is open
Highlight: the hold on the page's lifeline
Motion:    each message in turn, 1.1 s apart, a token along its arrow; a loop of 15 s, the order
           alone, not the code's timing
Left out:  the hold's timeout, the key-settle delay of the keyboard, request ids, the requests
           WebSocket the page does not use, error texts
