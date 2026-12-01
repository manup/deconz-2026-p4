# device-command-verify

Question:  Why does a command such as a toggle never undo itself by being sent twice?
Point:     After a command's frame, a report not at the target may be from before the frame took:
           it is read back first, and only a read that disagrees too sends the frames again.
Boxes:     three lifelines: the REST API, the device layer (the request's change), a plug
Arrows:    POST toggle; On/Off Toggle; confirm; a stale report; 5 s passed; Read Attributes;
           confirm; the answer at its value; handled; as the alternative, the answer not at its
           value, 5 s, the toggle again
Highlight: the read back instead of a resend, and the only resend
Motion:    each message lit in turn by Replay, 1.15 s apart, in a loop of 16 s
Left out:  the change's states, which device-state-change shows; several sends; the 180 s timeout
