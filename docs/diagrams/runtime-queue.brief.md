# runtime-queue

Question:  What does it mean for several actors to share a queue?
Point:     A queue has one thread, which takes its messages one at a time, oldest first, and calls
           the actor each is for; while one callback runs, every message behind it waits,
           whichever actor it is for.
Boxes:     the core queue's slots, three messages waiting and a free one; the thread's wait and
           AM_Tick; the four actors of the core queue
Arrows:    the oldest taken; AM_Tick calls the actor's callback; then the thread waits again
Highlight: the message taken and the callback it runs
Motion:    one loop of 8 s, not to scale: a message taken every 2.2 s, the rest moving up a slot,
           the actor it is for lit while its callback runs
Left out:  the queue's capacity, the copy into the receiver's buffer, AM_Tick taking only what was
           queued when it began
