# ddf-loading

Question:  In what order is everything loaded, and what happens to one DDF file?
Point:     Loading is one pass in a fixed order. Each DDF is indexed, then compiled, and the compile
           copies in what it leaves out from the generic items loaded so far, so the order decides
           what a DDF gets.
Boxes:     the order: built-in items, built-in commands, the user's commands, legacy's DDFs, the
           user's items and DDFs; one DDF file: the file, ddf_index, ddf_compile, the compiled DDF;
           the generic item of the same name; js
Arrows:    the order left to right; the last two steps down into the file's path; file -> index ->
           compile -> compiled DDF; generic item -> compile; compile <-> js
Highlight: the generic item as loaded so far, copied in
Left out:  constants.json, what is refused and why, sizes and counts, the JSON reader, bundles
