# zcl-frame

Question:  How does the codec find its way through a frame's attributes?
Point:     A value's type says where it ends, by its width or by a length read first; a type whose
           length is not known stops the reading there.
Boxes:     the frame (frame control, the manufacturer code only when frame control says so,
           sequence number, command, payload); one attribute of the payload (its id, a status in a
           read's answer only, type, value); four kinds of value and where each ends
Arrows:    none; the payload opens into an attribute, drawn as lines widening from it
Highlight: the type
Motion:    on the site, an amber ring follows the reader through the frame's fields, 1 s each,
           then the attribute's, 1.2 s each, in a loop of 12 s; the order is the codec's
Left out:  type codes, the frame control's bits, sizes and limits, the commands' own payloads
