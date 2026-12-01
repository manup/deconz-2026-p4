# webapp-hold

Question:  What does a slider show between being let go and the device reaching the value?
Point:     It holds the value asked for, a faint mark on its track showing where the device is, and
           lets go once a snapshot reports the value; if none does, the hold lapses after 10 s and
           the slider shows what the device reported.
Boxes:     two panels, the light moves and no report comes, each with the slider at one moment and
           a chart over 12 s of what the control shows and what the device reported
Arrows:    none
Highlight: the hold, under the time it lasts
Motion:    one loop of 13.5 s at the code's pace: a playhead over 12 s, the slider redrawn each
           second as a snapshot comes (STATS_ACTOR_PUSH_MS), the hold let go at the report of 80 %,
           or lapsing after HOLD_MS, 10 s
Left out:  the switch, which holds the same way; the colour temperature; keys moving a slider; a
           command refused, which lets the hold go at once
