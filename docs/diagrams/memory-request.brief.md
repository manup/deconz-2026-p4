# memory-request

Question:  Where does a REST request's data sit, from arrival to answer, and when is each piece
           of memory free again?
Point:     The bytes are copied from one owner's memory to the next; the messages between the
           threads carry only a slot's number and an answer's id. The two lent pieces are held
           only while they must be: the slot until the handler answers, the answer until its last
           piece is sent.
Boxes:     lifelines for pieces of memory, not actors: the client, the connection's buffers (io),
           the body slot (lent), the REST actor's buffers (core), the model (core), the answer
           store (lent)
Arrows:    copies between the pieces, in order; the two messages as notes across the threads
Highlight: how long the slot and the answer are held, as bars on their lifelines
Motion:    one loop of 13 s, not to scale: the steps in order, 1.1 s apart
Left out:  sizes, tags, the 504 and 503 cases (http.md), WebSocket events, the stats actor
