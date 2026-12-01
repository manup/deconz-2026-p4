# ddf-item-functions

Question:  What are an item's parse, read and write functions for?
Point:     Parse takes a value in from a frame; read and write make the frame that goes out, the
           read's answer coming back through parse; a function is a native kind or a function
           file's script.
Boxes:     three lanes for config/heatsetpoint: a report, the parse function, the item; the item
           due, the read function, a Read Attributes; a REST request, the write function, a Write
           Attributes; the kinds a function may be
Arrows:    which way a value goes in each lane
Highlight: on the site, a value travelling each lane in turn
Motion:    one loop of 13.5 s, not to scale: a block 1.1 s
Left out:  endpoints and manufacturer codes, the gate a parse passes, what a function file holds
