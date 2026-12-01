# answers

Question:  How does what comes back find what was sent?
Point:     Answers come back at three levels, each found its own way: the network's confirm by the
           tag, a device's reply by the device, cluster and sequence number, and the user's result
           by the request id. A request of commands waits for its item to be heard at the target,
           not for a reply; a sender that waits for a reply takes it even before its confirm.
Boxes:     four lifelines: a REST client, the core thread, the network thread, the device
Arrows:    a REST request of commands: the POST and its id at once, the data request with its tag,
           the command, the confirm by tag, the device's report that sets the item, the handled
           event by id; then a sender waiting for a reply: its request, the reply found by its
           numbers, and the confirm after it
Highlight: in each part, the answer its sender waits for
Motion:    on the site, each message in turn, 1.1 s apart, in a loop of 17 s; the order is the
           code's, the pace is not
Left out:  the tag's layout, timeouts, a request's read-back and resend, the interview's and the
           binding round's own requests (they wait like the read drawn)
