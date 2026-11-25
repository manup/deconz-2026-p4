# overview

Question:  What is the model made of, and who works on it?
Point:     The model is passive data on the core queue: the device layer fills it, the core actor
           owns it and hears its events, the REST API reads it. Only model_keep, on the store's
           thread, touches zll.db, a file legacy deCONZ reads and writes too.
Boxes:     core queue: core actor, device layer, REST API (neighbours); model (the tables),
           model_item, model_group, model_uid, model_restore (the model's parts)
           store thread: model_keep
           outside: zll.db, legacy deCONZ
Arrows:    device layer -> model (adds devices, makes resources, sets items);
           device layer -> core actor (events, through the model's sink);
           REST API -> model (reads); core actor -> model_restore (asks for copies to keep);
           model_restore <-> model_keep (copies, across the thread boundary);
           model_keep <-> zll.db; legacy deCONZ <-> zll.db
Highlight: the tables
Left out:  the network, the DDF index, the timer, function names, table sizes, which tables of
           zll.db
