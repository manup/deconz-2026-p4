# mask

Question:  Which added device sets the alarm system off, and when?
Point:     A device sets the system off by its item only while the system is armed in a mode
           its arm mask holds; in a delay, in alarm or disarmed, nothing does. A keypad added
           with no mask never does.
Boxes:     five devices, each with the item that counts and its mask; a column per armed
           mode; a column for every other phase
Arrows:    none
Highlight: the cells of the mode the system is in; still, armed_away
Motion:    one loop of 14 s, the phases a reader might ask about in turn, 3.5 s each:
           armed_away, armed_stay, armed_night, then the other phases; not a run of the system
Left out:  the delays, how a device is added, what a trigger leads to (the phases figure)
