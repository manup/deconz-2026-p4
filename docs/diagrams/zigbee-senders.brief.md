# senders

Question:  What starts a send, and where does each sender join the path?
Point:     All five senders live in the device layer on the core thread and join the path at the
           one send; only one of them is started by a user, through the REST API; the others start
           on their own, from what the network tells and from their deadlines.
Boxes:     the REST client (outside) and rest; the five senders: request, interview, binding round,
           item reads, OTA answer; the one send; the network thread as where it goes on
Arrows:    from each start into its sender, from each sender into the one send, from the send on
Highlight: the one send
Left out:  the steps of each sender, their limits on how many run at once, timeouts, the path past
           the send (drawn in Sending)
