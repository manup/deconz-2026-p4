# ddf-merge

Question:  What does a compiled item hold when its DDF leaves fields out?
Point:     Whatever a DDF's item leaves out comes from the generic item of its name; what it states
           stands; a static item takes no function, interval or default, and the datatype and
           flags are always the generic item's.
Boxes:     three columns, the DDF's item state/temperature, its generic item, the compiled item;
           a row per field; the rules
Arrows:    from the generic item to the compiled item, for each field taken
Highlight: the fields taken from the generic item; on the site they fill in one by one
Motion:    one loop of 12 s: a field taken every 1.4 s
Left out:  the zonestatus mask, the stamp and format fields, scripts read relative to the DDF
