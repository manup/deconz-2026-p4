# core-lifecycle

Question:  When does the core actor read and write zll.db, and what does the supervisor wait for?
Point:     The core actor reports started only once the store has loaded the kept devices, so they
           are known before network 0 starts; it reports stopped only once every item due has been
           saved, so the store, which stops last, has written them. In between, saves go to the
           store one device at a time.
Boxes:     supervisor, core actor, store, network 0 as lifelines
Arrows:    start, the load and its answer, started; network 0 started, its state up, how long joining stays open; a save and its
           answer while running; at the stop, network 0 first, then the core actor's last saves and
           stopped, then the store
Highlight: started and stopped, each sent only after the store answered
Left out:  REST and http, deadlines, the save's rows and tables, a failed load or save, the log
