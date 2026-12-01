# zdp-refused

Question:  What does the zdp codec refuse?
Point:     Every response is untrusted: one cut short, one holding more than the codec's limits,
           or a descriptor whose length is not exactly its fields is refused, and the caller's
           output stays as it was.
Boxes:     three responses as octet strips, the field that refuses each
Arrows:    each to its status
Highlight: the field that refuses it
Left out:  the binding and neighbour tables' own rules, the fuzz target
