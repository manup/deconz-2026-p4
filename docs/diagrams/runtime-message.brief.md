# runtime-message

Question:  What happens to a message between the sender and the receiver?
Point:     A send copies the message into the receiver's queue and puts the sender's message back in
           the pool at once, delivered or not; the receiver reads the copy on its own thread, and
           only while its callback runs.
Boxes:     the sender's thread: take a message, fill it, send it; the message pool under it; the
           receiver's queue; the receiver's thread: take the next copy, call the actor
Arrows:    pool -> take -> fill -> send -> queue -> take the next -> callback; send -> pool, at once
Highlight: the receiver's queue, holding the copy
Left out:  the locks, the ring's layout, message sizes, request tracking, subscriptions
