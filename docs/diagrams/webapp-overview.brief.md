# webapp-overview

Question:  What is the web app made of, and what does it talk to?
Point:     The page reads snapshots from the stats actor, with no key, and writes through the
           REST API with a key; the two paths are separate and meet only in core's state (the model, joining).
Boxes:     browser: live, state, views (the Stats and Devices pages), api (the page in webapp/)
           io thread: the http actor's two sites on one port, the page's files read from its web
           root (--http-root) on each request
           core thread: stats actor, stats_json, core's state, REST actor
           their own threads: store, network 0, each asked for a report; the http actor, drawn
           once on the io thread, is asked too, which the report's label says
Arrows:    read path on the left: /stats in, the snapshot back up to the page;
           write path on the right: /api/<key>/... down to the REST actor and into core's state; the stats actor asks the other
           threads and gets a copy back
Highlight: this module's parts in amber, the read path left and the write path right
Left out:  the views one by one, the second port of the web app's own, sizes, timings, every
           message name
