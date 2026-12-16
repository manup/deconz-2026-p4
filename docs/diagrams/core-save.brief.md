# core-save

Question:  How does the core write what changed without the store's buffer being overwritten?
Point:     core_db_sync submits one save job at a time: the first changed device, its row and up to
           64 items, and only once the store answers it the next; when no device is changed, one of
           the other rows per save job.
Boxes:     device slots with their changed marks; the save job; the store; the other rows in their order
Arrows:    the first changed device into the save job; Store_Submit; STORE_M_JOB_DONE
Highlight: the save job, with the store until answered
Motion:    one loop of 12 s, not to scale: A, C and E submitted one after the other, each after the
           answer to the one before, then a rule's row
Left out:  a failed save (not retried until it changes again), deletes, the load, the flush's log line,
           which items are written
