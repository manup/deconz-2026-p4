# ddf-loading

Question:  In what order is everything loaded, and what happens to one DDF?
Point:     The start loads the generic part, the user's included, and indexes every DDF, in a fixed
           order; a DDF is compiled only when a device's match first asks for it, so every DDF
           copies in what it leaves out from all the generic items, as deCONZ v2 merges them.
Boxes:     the order: constants, generic items, commands and functions, quirks, the DDFs indexed;
           one DDF asked for: its file, ddf_load, ddf_compile, the compiled DDF; the generic item
           of the same name; js
Arrows:    the order left to right; the index's entry down into the file's path; file -> load ->
           compile -> compiled DDF; generic item -> compile; compile <-> js
Highlight: the generic item, all of them, copied in
Left out:  what is refused and why, sizes and counts, the JSON reader, the reader's buffers, bundles
