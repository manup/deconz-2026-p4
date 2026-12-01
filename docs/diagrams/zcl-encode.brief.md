# zcl-encode

Question:  What becomes of a script's value when it is written to an attribute?
Point:     It takes as many octets as its type, low first, a string its length first; a value the
           type cannot hold is refused, never cut, so nothing is sent.
Boxes:     values, the attribute's type with its id, the octets sent or the refusal
Arrows:    value to type to octets
Highlight: the refusals
Left out:  floats, the frame around it, how the DDF names the type
