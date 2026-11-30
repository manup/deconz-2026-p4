# memory-map

Question:  Where does the program's memory go, and in which form?
Point:     All of it is static storage, each share with one owner. Two pools filled from outside,
           the DDF arena and SQLite's heap, take most of it; the devices, the clients and the
           messages live in a few MiB beside them.
Boxes:     one bar to scale for all of src/'s static memory: the DDF arena, SQLite's heap and the
           rest; a second bar, to its own scale, for the rest, grouped by owner: the core thread's
           model and devices with its script scratch and the DDF compiles' table and reader, the io
           thread's connections, body slots and answer store, the runtime's queues and messages, the
           atoms, the start-up's DDF index and scan, and everything smaller
Arrows:    none; the second bar hangs from the first's "the rest" segment
Highlight: the arenas, in amber
Left out:  the 32 MiB budget (not in the code; the text says it), vendored code's own statics,
           thread stacks, struct names, the small tables one by one
