# aps-deadlines

Question:  How long does each sender wait for a confirm, against the network's own deadline?
Point:     Interviews and binding rounds wait just past the network's deadline, so its own
           confirm reaches them first; item reads and a REST request's sends give up sooner, and
           a confirm that comes after that is stale to them.
Boxes:     one lane per waiter, to scale on one time axis: the network (from taken), interview,
           binding round, item read, REST request; the answer's wait once confirmed, as words
Arrows:    none; the shared axis and a rule at the network's deadline do the work
Highlight: the network's deadline
Motion:    on the site, a cursor runs the scale in real time from a request taken, a clock
           counting the seconds, each wait ringed as its deadline passes; a loop of the scale's
           span and 3 s
Left out:  a REST request's own timeout of minutes, the retry and back-off delays, the busy
           retry, the device's unreachable count, the shorter wait of a request held for a save
           (prose)
