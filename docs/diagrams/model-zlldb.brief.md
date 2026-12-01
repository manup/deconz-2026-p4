# model-zlldb

Question:  Which tables of zll.db does p4 write, and who writes each?
Point:     One file holds deCONZ v2's tables and p4's own: the core actor's saves write deCONZ v2's
           device, resource and alarm tables through model_keep, network 0 its own net_ tables, the
           REST actor auth; model_keep reads three of the network's tables for their IEEE addresses
           only, never a key; all of it through the one store.
Boxes:     the tables, grouped by writer; the store; zll.db
Arrows:    each writer through the store; the store to the file
Highlight: the network's tables model_keep also reads
Left out:  columns, the tables deCONZ v2 has that p4 does not touch, deCONZ v2's nodes and sensors
           read-back, SQLite's heap
