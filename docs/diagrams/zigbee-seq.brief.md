# zigbee-seq

Question:  How is an answer told from another answer of the same device?
Point:     Item reads, a request's frames and zcl_server's own take the next number of one
           counter, so two of them out to one device carry different sequence numbers, and each
           answer finds its sender by its number.
Boxes:     the counter, an item read, a request, one light
Arrows:    a number taken, a frame with it; the answers with the same numbers
Highlight: each answer matched to its sender
Motion:    each message in turn, 1.2 s apart, in a loop of 9 s
Left out:  the interview and the binding round, which number their frames by their step; the
           tag, which matches confirms; the cluster, which the senders also compare
