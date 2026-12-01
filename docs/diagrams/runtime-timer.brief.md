# runtime-timer

Question:  How does a timer become a message, and how late can it be?
Point:     The timer thread runs in rounds: it takes its start and stop messages, sends every timer
           that has run out, earliest first, then sleeps one tick; a timer is sent on the first
           round after it runs out.
Boxes:     the round's three steps in the timer thread's band; the table, a row per armed timer;
           any actor; the owner's queue
Arrows:    starts and stops into the round; the take into the table; the expiry out to the owner
Highlight: the model's timer at 0 ms, sent
Motion:    one loop of 9 s, not to scale: five rounds of 1.6 s, each one tick of TIMER_TICK_MS
           (10 ms), the rows counting down 10 ms a round, the model's sent when it reaches 0
Left out:  the start's tag, TIMER_MAX's number, the table's order, the owners' ids' meaning
