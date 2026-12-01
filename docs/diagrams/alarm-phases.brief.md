# alarm-phases

Question:  Which phases does the alarm system pass, and what moves it from one to the next?
Point:     A new mode, set by its code, begins the mode's exit delay from any phase; the exit
           delay ends in disarmed or, through one tick of arming, in armed. Only armed watches its
           devices: one of the mode's mask begins the entry delay, then the alarm for the trigger
           duration, then armed again. Each change is a state event, the delays counting down a
           second at a time.
Boxes:     the six phases as states: disarmed, exit_delay, arming_<mode>, armed_<mode>,
           entry_delay, in_alarm; the state event's armstate and seconds_remaining
Arrows:    arm by code; exit delay passed to arming or, disarming, to disarmed; the tick to armed;
           set off by a device of the mask; entry delay passed; trigger duration passed; disarm or
           another mode from armed, entry_delay and in_alarm back to exit_delay
Highlight: armed, where a device sets it off; on the site, the phase it is in, played through an
           arm away, a door opening, the alarm, and a disarm
Motion:    one loop of 26 s at the real tick: the away delays set to 5 s, the trigger duration to
           3 s; the event's armstate and seconds_remaining as each change sends them
Left out:  keypads, the code's hash, the arm mask's letters, what is kept, a failed arm
