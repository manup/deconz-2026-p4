# http-conn

Question:  What states does one connection pass, and what moves it on?
Point:     A connection reads one request at a time: its head, its body, then waits for the answer,
           writes it and reads the next, so pipelined requests keep their order. A 101 makes it a
           WebSocket; a request the connection refuses has its answer written here and is closed
           after it. Every state has its own deadline but WAITING, whose 504 is the http actor's.
Boxes:     the states HEAD, BODY, WAITING, WRITING, SOCKET, CLOSED, each with its deadline
Arrows:    a body, all in, no body, answered, sent and the next request; refused into WRITING; 101
           to SOCKET; a close; close after
Highlight: WAITING, whose deadline is the actor's
Motion:    one loop of 26 s, the order alone, not to scale: a GET and a PUT kept alive on one
           connection, a WebSocket opened and closed, a chunked POST refused with 501; a caption
           names each step
Left out:  HELD, STREAM and DRAIN (http-held), the pieces of an answer, pings and pongs, the 100
           Continue, the idle close without a word
