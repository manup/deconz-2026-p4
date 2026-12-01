# arch-life

Question:  What does main do over the process's life, and when do the threads run?
Point:     main reads the options, sets up the components, makes the atoms and the DDF index and the
           runtime before any thread runs, asks the supervisor to start, then only waits for a
           signal; at the stop it asks the supervisor to stop and frees everything at once.
Boxes:     main's eight phases; the six threads as bars
Arrows:    none; time runs left to right
Highlight: running, where main only waits
Motion:    one loop of 14 s, not to scale: a cursor walks the phases, 1.4 s each and 3 s for running,
           with a line on what main does in each
Left out:  the log thread, the signal thread, OpenSSL, a start that fails, the memory report
