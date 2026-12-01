# ids

Question:  Which id does a new link get?
Point:     The lowest from 1 not given in this run. A deleted link's id is held until the
           gateway restarts; then only the ids zll.db holds are taken, and it is free again.
Boxes:     five calls in turn, each with the ids 1 to 5 after it: a link, held, free
Arrows:    none
Highlight: the ids each call touched
Motion:    one loop of 13 s, the calls in turn, 2.5 s each; not timed by the code
Left out:  the cap of 100 links, the text pool, ids read from rows that were skipped (held too)
