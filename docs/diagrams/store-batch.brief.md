# store-batch

Question:  When is a job lent to the store written, and what if one fails?
Point:     The jobs that arrived together run in one transaction, each in a savepoint of its own: a job
           that fails takes back only its own writes; every answer goes out after the commit, so
           DC_OK means written.
Boxes:     three lenders and their jobs; the store thread's wake: BEGIN, three savepoints, COMMIT;
           the three answers
Arrows:    each job in; the answers out after the commit
Highlight: the commit, before any answer
Motion:    one loop of 11 s, not to scale: the jobs run in turn, 1.6 s each, the commit, then the
           three answers together
Left out:  the store's start and stop, its stats, SQLite's heap, the job's address in the message
