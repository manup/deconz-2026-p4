# aps-ack

Question:  What does a good confirm tell the sender?
Point:     With an APS acknowledgement, the confirm comes once the device acknowledged the frame,
           so it has it; without one, the confirm says only that the frame left, and only the
           device's answer shows that it arrived.
Boxes:     a sender on the core thread, net, the stack with the RCP, the device
Arrows:    the request, the stack's request, the frame, the ack, the confirms back, the answer;
           once acknowledged, once not
Highlight: what tells the sender the device has the frame: the confirm, or the answer
Motion:    each message in turn, 1.15 s apart, in a loop of 17 s; the order is the code's, the
           pace is not
Left out:  retries in the stack, routing, a failed confirm, the answer coming before the confirm
