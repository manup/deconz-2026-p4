# zigbee-seq

Question:  How is an answer told from another answer of the same device?
Point:     Every ZCL frame takes the next number of apsde's ZCL counter, every ZDP request the
           next of its ZDP counter, so two of them out to one device carry different sequence
           numbers, and each answer finds its sender by the number it keeps.
Boxes:     the counter, an item read, a request, one light
Arrows:    a number taken, a frame with it; the answers with the same numbers
Highlight: each answer matched to its sender
Left out:  the ZDP counter; the tag, which matches confirms; the cluster, which the senders also
           compare
