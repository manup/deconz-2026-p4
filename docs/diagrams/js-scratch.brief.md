# js-scratch

Question:  Where does a run keep what it makes, and for how long?
Point:     All a run makes is in the caller's scratch arena between its mark and its rewind, the
           result too; a run's names and constant strings point into the program, which outlives
           every run.
Boxes:     the DDF arena with the program; the scratch arena with what a run makes
Arrows:    a pointer into the program; the rewind
Highlight: the program; on the site the result as the caller reads it
Motion:    one loop of 12 s, not to scale
Left out:  sizes; the arena's alignment; what runs out of room (a limit error)
