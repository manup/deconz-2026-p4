# zigbee-join

Question:  What does a device's join set going, from the radio to its first report?
Point:     The stack lets the device in; its announcement comes up as a join, not a frame; the
           device layer adds it and interviews it; a DDF matched starts the binding round, which
           binds and configures reporting; from then on the device reports by itself.
Boxes:     the device layer, net, phoscon_zbstack with the RCP, the device
Arrows:    the join and announcement up; the interview's four questions and answers; the binding
           round's requests and answers; the first report
Highlight: the report, what the round is for
Motion:    each message in turn, 1 s apart, in a loop of 21 s; the order is the code's, the pace
           is not
Left out:  the binding round's Mgmt_Bind_req and Read Reporting Configuration, the key exchange, a device already known, item reads, a sleeper's polls, retries
