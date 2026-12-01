# states

Question:  Which states does an open request pass, and what moves it from one to the next?
Point:     A request is queued until its device may be sent to, sending until the frame is
           confirmed, then verifying while it waits up to 5 s for the values. All heard at
           their values, it is finished. Otherwise it is queued again: a target not heard is
           read (reading, then verifying again), one heard wrong is sent again. 180 s after
           the POST, whatever state it is in, it fails.
Boxes:     queued, sending, verifying, reading in the open band; finished, failed; the GET
           answer
Arrows:    its turn, confirmed, at its value; the wait over back to queued; its turn to a
           read, confirmed back to verifying; out of the band to failed
Highlight: on the site, the state it is in; still, verifying
Motion:    one loop of 15 s through an off on a plug whose report is lost: the 5 s of
           verifying run at the real STATE_CHANGE_STATE_MS, a second a step; the sends, the
           confirms and the turns are not to scale; the GET answer as it would read
Left out:  a write's own WRITING step (it shows as sending too), a frame not confirmed and
           sent again, a verify-first request that starts verifying, the other results
           (the lifecycle figure), how many requests may be open
