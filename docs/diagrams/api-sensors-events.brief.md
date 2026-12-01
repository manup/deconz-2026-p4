# events

Question:  Which of a sensor's reports reach the event stream?
Point:     A state item makes an event each time the device reports it, changed or not, so a
           button pressed twice gives two events; a config or attr item only when it changed.
           Each event holds the whole group, and what one frame sets comes as one event.
Boxes:     five reports of a switch and a temperature sensor, what each was against the item's
           value, the event or none
Arrows:    each report to its event, or stopped
Highlight: on the site, the report under way and its event; still, the press again
Motion:    one loop of 12 s, the reports in turn, 2.2 s apart; not timed by the code
Left out:  the event's JSON (the page's example), a light's events, added and deleted events
