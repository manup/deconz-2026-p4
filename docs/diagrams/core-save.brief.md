# core-save

Question:  How does the core keep what changed without the store's buffer being overwritten?
Point:     core_db_sync lends the store one save at a time: the first device due, its rows and up to 64
           items, and only once that is answered the next; when no device is due, one of the other
           rows a save.
Boxes:     device slots with their due marks; the save; the store; the other rows in their order
Arrows:    the first due into the save; Store_Submit; STORE_M_JOB_DONE
Highlight: the save, lent until answered
Motion:    one loop of 12 s, not to scale: A, C and E lent one after the other, each after the answer
           to the one before, then a rule's row
Left out:  a failed save (due again), deletes, the load, the flush's log line, the items' choice
