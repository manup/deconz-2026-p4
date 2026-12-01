# device-state-change

Question:  How does a request see a value through to the device?
Point:     A change writes its targets, then awaits the values; a target heard not at its value is
           written again, one not heard is read back; it ends the moment every target is heard at
           its value, or after 180 s, or when the device refuses.
Boxes:     the states of StateChangeState but IDLE: CALL, WRITING, SYNC, READ, READING, SENDING;
           the results FINISHED, FAILED, REFUSED, and cancelled, replaced or gone
Arrows:    turn; another due or not sent; the last confirmed; 5 s passed and one heard not at its
           value; 5 s passed and one unheard; turn; confirmed back to SYNC; a command's frames
           through SENDING, and from it to SYNC once the last is confirmed with nothing to write
Highlight: FINISHED; on the site, the state, played through a thermostat's setpoint written,
           whose first report is stale
Motion:    one loop of 14 s at the real pace: the values awaited 5 s (STATE_CHANGE_STATE_MS),
           counted down a second at a time; a write's confirm about 0.6 s; the change ends at the
           report of 2200, before its second wait is over, as StateChange_Handle ends it on HEARD
Left out:  verify-first changes; a move's longer wait; the deadlines' arithmetic; StateChange_DropTargets
