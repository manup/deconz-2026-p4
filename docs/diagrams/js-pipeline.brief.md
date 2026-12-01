# js-pipeline

Question:  When is a DDF script compiled, and into what?
Point:     A script is compiled once, when its DDF is: its text cut into tokens, the tokens built
           into a tree kept in the DDF arena; every run walks that same tree.
Boxes:     the source; the tokens with their types; the program; Js_Run; the scratch arena
Arrows:    each run, from the program to Js_Run, and on to the scratch arena
Highlight: the program; on the site each token lit in the source and in the row as JsLex_Next
           reads it, then the program made and run
Motion:    one loop of 13 s, not to scale: a token every 0.6 s
Left out:  automatic semicolon insertion, string escapes, the tree's shape (js-tree)
