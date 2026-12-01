# zigbee-join

Question:  What does a device's join set going, from the radio to its first report?
Point:     The stack lets the device in; its announcement comes up as a join, not a frame; the
           device layer adds it and interviews it; a DDF matched starts the binding round, which
           reads the binding table, makes each binding it lacks, reads the reports back and
           configures those not as the DDF has them; from then on the device reports by itself.
Boxes:     the device layer, net, phoscon_zbstack with the RCP, the device
Arrows:    the join and announcement up; the interview's four questions and answers; the binding
           round's four requests and answers, in the order bind_round.c sends them; the first report
Highlight: the report, what the round is for
Motion:    each message in turn, 1 s apart, in a loop of 26 s; the order is the code's, the pace
           is not
Left out:  the key exchange, a device already known, item reads, a sleeper's polls, retries,
           a stray binding removed, the round's paging and its per-binding loop
