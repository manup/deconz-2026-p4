# api-lights-change

Question:  When does a client learn that a light did what it asked?
Point:     The PUT's success comes at once and means the gateway took the commands; GET shows
           what the light said last until it reports the new value, and then the changed event
           tells the light's whole state.
Boxes:     client, gateway, bulb 5 as lifelines
Arrows:    PUT and its success; the command and its APS confirm; a GET meanwhile and its old
           value; the light's report; the changed event
Highlight: the success and the changed event: what a client waits for
Motion:    one loop of 11 s, the messages in order, 1.2 s apart; not to scale
Left out:  a read back, a send again, groups, errors, the event's other keys
