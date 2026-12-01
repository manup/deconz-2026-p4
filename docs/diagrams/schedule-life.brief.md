# schedule-life

Question:  What becomes of a schedule after its time?
Point:     At its time a schedule is due, fired or, 5 s late or more, missed; a weekly one and a
           timer with runs left wait again, a timer from its last time; the rest end disabled, or
           deleted with autodelete, its default.
Boxes:     waiting, due, disabled, deleted as states; the case played
Arrows:    POST; its time; again; to disabled; to deleted with autodelete; PUT status disabled and
           enabled; DELETE
Highlight: due; on the site the state it is in
Motion:    one loop of 20 s at the real second: a timer R02/PT00:00:04 with autodelete false counts
           down 4 s, fires, counts 4 s from its last time, fires its last run, is disabled, enabled
           again for 3 s, disabled and deleted
Left out:  the random delay, local time, the core's one-day cap on its deadline, the row's JSON
