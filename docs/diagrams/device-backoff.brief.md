# device-backoff

Question:  How often is a device that answers nothing asked again?
Point:     Binding rounds and reads back off the same way: each failure in a row doubles the wait,
           from 5 s to an hour at most; a round done, or any frame from the device, starts over.
Boxes:     twelve bars on a log scale, one per failure in a row, the capped ones dashed; two
           columns: what each machine counts and what starts it over
Arrows:    none
Highlight: on the site, the bars as the failures add up, then the count back at the first
Motion:    one loop of 16 s, not to scale: a bar a second; the waits are BindRound_RetryMs's and
           ItemRead_RestMs's, 5 s doubled per failure after the first, 3600 s at most
Left out:  deCONZ v2's own retry every tick; the busy retry of 1 s, which is no failure
