# ddf-arena

Question:  Where does a compiled DDF live, and what becomes of a refused one?
Point:     One arena holds the generic part, made at the start, and every DDF compiled after it,
           appended in the order first asked, never freed or moved; a refused compile is rewound.
Boxes:     the arena as a strip: the generic part, three compiled DDFs, the free rest; a second
           strip with a refused compile's bytes
Arrows:    the rewind
Highlight: on the site, the arena's top as it moves, and a refused compile growing then given back
Motion:    one loop of 12 s, not to scale
Left out:  sizes, which the strip does not draw to scale; the index's pool, which is another arena
