# discovery-address

Question:  Which of the host's addresses does the gateway tell a client?
Point:     The first question that holds picks it: the one --http-listen names; for
           /description.xml, the one the client reached; the host's address on the asker's subnet;
           the one the system sends to the group from; else the first neither loopback nor
           link-local. A request's Host field is never asked.
Boxes:     five questions in turn, the address each tells, an example on a host of two interfaces
           (documentation addresses)
Arrows:    yes to the address, no down to the next question
Highlight: the host's address on the asker's subnet, a search's usual answer
Left out:  IPv6 and loopback listening (SSDP off), the port, link-local's test, how the interfaces
           are read again at each ask
