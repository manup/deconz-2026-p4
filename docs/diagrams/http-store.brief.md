# http-store

Question:  How does the store keep bodies of any length in one block of memory?
Point:     Objects lie in chunks from the store's start. A writer is given all the room above the
           last one; when it begins, freed objects at the top are let go and live ones slide down
           over freed ones below, their ids the same, so a reader holds an id, never a pointer.
Boxes:     the memory four times: four live objects; two let go; a writer begun; its object kept
Arrows:    none; the top marked in each row
Highlight: the room a writer is given
Motion:    one loop of 13 s, the order alone: each row in turn with a caption, C sliding down from
           its place in the second row to the third
Left out:  the two locks' order, readers' counts, an id's generation, refusals when no entry is free
