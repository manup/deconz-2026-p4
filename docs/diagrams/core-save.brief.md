# core-save

Question:  How does the core write what changed without the store's buffer being overwritten?
Point:     core_db_sync submits one save job at a time, and only once the store answers it the next:
           a changed device, its row and up to 64 items, and one of the other rows take turns.
Boxes:     device slots with their changed marks; the save job; the store; the other rows in their order
Arrows:    the next changed device, or the next other row, into the save job; Store_Submit; STORE_M_JOB_DONE
Highlight: the save job, with the store until answered
Motion:    one loop of 12 s, not to scale: A, a rule's row, C, then E, each after the answer to the
           one before
Left out:  a refused submit (the row stays due), deletes (queued, submitted before any row), the load,
           the flush's log line,
           which items are written
