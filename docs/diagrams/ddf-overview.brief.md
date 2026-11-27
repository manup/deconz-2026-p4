# ddf-overview

Question:  What does ddf read, what does it leave behind, and who uses that?
Point:     ddf reads three sources of device descriptions once, before any actor runs, and leaves
           one read-only set of loaded DDFs that the core thread's modules use for the rest of the run.
Boxes:     the three sources: this tree's devices/ (generic/ and quirks/, built in), legacy deCONZ's DDF
           directory, the user's; the parts: ddf_items + ddf_commands + ddf_functions + ddf_quirks, ddf_scan, ddf_index,
           ddf_compile;
           the neighbours it calls: platform (files), js (compiles scripts); the loaded DDFs;
           on the core thread: the device layer and zcl_server, the REST API, the stats page
Arrows:    sources down into the loaders; loaders into index and compile; scan out to the platform,
           compile out to js; index and compile into the loaded DDFs; the loaded DDFs down to their readers
Highlight: the loaded DDFs, where start-up ends and the run begins
Left out:  the atom table, the arena's size, constants.json, bundles, counts and limits
