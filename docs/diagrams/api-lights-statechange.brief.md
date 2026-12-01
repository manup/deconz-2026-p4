# api-lights-statechange

Question:  What does the gateway do after it answered a light's PUT, until the light is there?
Point:     It sends the commands, waits for the value, reads it back when it isn't heard as sent
           and sends again only when the read disagrees too; heard at its value it is finished,
           and 180 s after its start it has failed.
Boxes:     the states by the names GET of a request on /devices shows: queued (a send due),
           sending, verifying, queued (a read due), reading; the results finished, refused,
           failed; GET's bri meanwhile
Arrows:    turn, confirmed, not sent or no confirm in 20 s, heard at its value, 5 s not heard,
           confirmed back to verifying, sent again 5 s after a read; any state to refused and failed
Highlight: finished, the result a request hopes for, as device-state-change marks it; on the
           site the state it is in
Motion:    one loop of 27 s in real time: STATE_CHANGE_STATE_MS, 5 s, waited in verifying each time;
           first a report lost, read back at 254; then a light that missed it, its report and
           the read both 180, so it is sent again and reports 254. The confirms and the turns
           are drawn at a few tenths of a second, as a near light answers.
Left out:  WRITING, the item writes of /config; a change that verifies first; a transition's
           longer wait; REPLACED, CANCELLED, GONE; how many changes run at once
