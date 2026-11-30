# ddf-overview

Question:  What does ddf read, what does it leave behind, and who uses that?
Point:     ddf indexes three sources of device descriptions before any actor runs, and compiles
           a DDF on the core thread the first time a device's match asks for it, keeping it until
           the stop.
Boxes:     the three sources: this tree's devices/ (generic/ and quirks/, built in), legacy deCONZ's DDF
           directory, the user's; at start: ddf_scan, ddf_items + ddf_commands + ddf_functions +
           ddf_quirks, ddf_index, the generic part; on the core thread: the device layer and
           zcl_server, the REST API, the stats page, ddf_load, js, the compiled DDFs
Arrows:    sources down into the loaders; loaders into the index and the generic part; the index
           down to the device layer's match; the device layer asks ddf_load; ddf_load out to js and
           down into the compiled DDFs
Highlight: the compiled DDFs, what a device's match leaves behind
Left out:  the atom table, the arena's size, constants.json, the reader, refusals, bundles, counts
           and limits
