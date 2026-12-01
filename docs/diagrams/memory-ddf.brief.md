# memory-ddf

Question:  How does the DDF arena fill, and what if a DDF does not fit?
Point:     It only grows: the generic items at start-up, then each DDF the first time a device asks
           for it, kept until the stop; a compile that runs out of room is rewound to its mark and
           the DDF left out, its refusal kept.
Boxes:     the DDF arena, its size read from the code, its parts not to scale; the same arena with a
           DDF that does not fit
Arrows:    none
Highlight: what is compiled and kept
Motion:    one loop of 10 s, not to scale: the parts appear one by one, then the last compile grows
           into the free room and is rewound
Left out:  the index, the reader's buffer, scripts refused, the file checks
