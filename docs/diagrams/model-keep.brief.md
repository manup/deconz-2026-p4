# keep

Question:  How does what the model knows get into zll.db and back?
Point:     The tables never leave the core queue. At the start, model_keep reads deCONZ v2's rows on the
           store's thread into one copy, which the core queue turns back into devices and item
           values. While p4 runs, what is due is copied out one device at a time and written there.
Boxes:     zll.db (left), the tables (right); store thread: model_keep reading, model_keep writing;
           the two copies between the threads (the load, a save); core queue: the device layer
           restoring devices, model_restore giving values back, model_restore picking what is
           due, the core actor lending the save to the store
Arrows:    top row, at the start: zll.db -> read -> the load -> device layer -> model_restore ->
           tables; bottom row, while running and at the stop: tables -> model_restore picks ->
           core actor -> a save -> write -> zll.db
Highlight: the two copies, where the threads meet
Left out:  which tables of zll.db, who marks an item due, store delays, batch sizes, the store's
           transactions
