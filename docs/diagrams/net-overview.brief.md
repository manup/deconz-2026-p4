# overview

Question:  What is the network module made of, and who does it talk to?
Point:     One network runs on a thread of its own: net turns phoscon_zbstack's stack into this
           tree's types, the actor around it turns that into messages for the model and the
           supervisor, and the db sync keeps it in zll.db through the store's thread.
Boxes:     outside: supervisor, model (the client), app setup; the store actor; Zb_Stack; the RCP
           net0 thread: net_actor, net (with net_flow, net_channel, net_permit), net_db_sync
           store thread: net_state_db, zll.db
           beside: net_rcp, which app setup asks for the ConBee
Arrows:    supervisor <-> net_actor (start, stop / started, failed, stopped)
           model <-> net_actor (NET_M_* messages)
           net_actor <-> net (calls / events); net_actor <-> net_db_sync (load, tick, last save)
           net_db_sync <-> store (jobs) -> net_state_db -> zll.db
           net <-> Zb_Stack <-> RCP; app setup -> net_rcp
Highlight: net, the part that knows no thread, clock or actor
Left out:  net_msg and net_types as boxes (the arrow label names the messages), the stats actor,
           queue sizes, the turn period, which tables are in zll.db
