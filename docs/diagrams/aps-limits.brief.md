# aps-limits

Question:  Where does a request wait on its way out, and what holds it back at each point?
Point:     Each sender holds itself back in its own way, and one of them not at all; the
           network's request table, every device's requests together, is the one limit every
           request meets, and a full table answers at once.
Boxes:     the core thread: the five senders, each with its own limit; the one send that counts
           requests until their confirm. The network thread: zigbee's request table, queued and
           sent. Below: phoscon_zbstack (outside), the RCP.
Arrows:    each sender down into the one send, down into the table, from sent down to the stack;
           the confirm back up on the right, by zigbee's tag to the table, by the sender's own tag
           to the one send
Highlight: the request table
Left out:  indications, the stack's own queue sizes and what it does inside, beyond taking a
           request and reporting its outcome, the message ids, how a full table is retried
           (aps-confirm), the deadlines (aps-deadlines)
