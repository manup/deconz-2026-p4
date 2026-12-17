# overview

Question:  What is the network module made of, and who does it talk to?
Point:     One network runs on a thread of its own: zigbee turns phoscon_zbstack's stack into this
           tree's types, the actor around it turns that into messages for the model and the
           supervisor, and the db sync keeps it in zll.db through the store's thread.
Boxes:     outside: supervisor, model (the client), app setup; the store actor; Zb_Stack; the RCP
           zigbee0 thread: zigbee_actor, zigbee (with zigbee_requests, zigbee_channel, zigbee_permit), zigbee_db_sync
           store thread: zigbee_state_db, zll.db
           beside: zigbee_rcp, which app setup asks for the ConBee
Arrows:    supervisor <-> zigbee_actor (start, stop / started, failed, stopped)
           model <-> zigbee_actor (ZIGBEE_M_* messages)
           zigbee_actor <-> zigbee (calls / events); zigbee_actor <-> zigbee_db_sync (load, tick, last save)
           zigbee_db_sync <-> store (jobs) -> zigbee_state_db -> zll.db
           zigbee <-> Zb_Stack <-> RCP; app setup -> zigbee_rcp
Highlight: zigbee, the part that knows no thread, clock or actor
Left out:  zigbee_msg and zigbee_types as boxes (the arrow label names the messages), the stats actor,
           queue sizes, the turn period, which tables are in zll.db
