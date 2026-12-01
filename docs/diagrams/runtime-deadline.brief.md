# runtime-deadline

Question:  How does a component's start get its deadline, and how is a stale message told apart?
Point:     The command and its deadline both carry the supervisor's step: the component answers
           with the tag it was given, and an expiry whose id isn't the current step is ignored.
Boxes:     the supervisor, the timer, a component, the next component, as lifelines
Arrows:    start with tag 4 and its timer 4; the component's STARTED with tag 4; the next start with
           tag 5, timer 4 stopped and timer 5 armed; timer 4's expiry, already on its way, ignored;
           or, if the component never answers, timer 4's expiry while step 4 is current: failed
Highlight: the stale expiry
Motion:    one loop of 12 s, not to scale: the messages in order, 1.15 s apart
Left out:  the timer's start response, deadlines' lengths, the stop phase, the supervisor's states
