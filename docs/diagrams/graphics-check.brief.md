# graphics-check

Question:  How is a graphic file checked without keeping it?
Point:     The check gathers one field at a time as the octets come: the RIFF's head, then each
           chunk's head, which says what its body holds: HEAD's version, STRS's texts, a known
           chunk's count and record size, or a body skipped whole. Each part of the file has the
           verdicts it can give, and the first wrong field ends the check.
Boxes:     a small file of 110 octets, not to scale: the RIFF head; HEAD; STRS with one text of 7
           octets and its pad; PNTS of two records; a chunk not known; the verdicts under each
           part; a readout of the step
Arrows:    none: the strip is read left to right, row after row
Highlight: in motion, the field being gathered
Motion:    each step lit in turn, 1.2 s apart, the step's name (STEP_RIFF … STEP_END) and what it
           checks in the readout; a loop of 18 s, the order alone: the check runs as fast as the
           octets come
Left out:  the SHA-1 taken beside, the pieces' sizes, every chunk's record size, the 64 chunks' cap
