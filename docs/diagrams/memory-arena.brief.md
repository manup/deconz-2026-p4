# memory-arena

Question:  How does work borrow memory from an arena and give it back?
Point:     Work takes a mark, takes memory front to back, never frees a piece, and gives everything
           back with one rewind; an allocation that does not fit gets 0, is counted, and the rewind
           still gives it all back.
Boxes:     the device layer's scratch arena, its size read from the code, at a mark, in a run, after
           the rewind, and in a run that runs out
Arrows:    none; the mark as a bracket
Highlight: what the run has taken
Motion:    one loop of 12 s, not to scale: three script runs fill the bar part by part and rewind it,
           the third running out
Left out:  alignment, the peak and the stats, nested marks, the other arenas
