# vgor-text-form

Question:  How do the sections of a text form refer to each other?
Point:     Each object is named in its section, and a key of another object names it by that
           name: what is drawn sits in a group and names the points and styles it uses; an
           instance names a symbol, whose root is a group.
Boxes:     groups (top); paths, texts, instances (what is drawn); styles, textStyles, symbols
           (what they name); points (bottom)
Arrows:    drawn -> groups by group; paths -> styles by style, -> points by start and segments;
           texts -> textStyles by style, -> points by at; instances -> symbols by symbol,
           -> points by at; symbols -> groups by root
Highlight: what is drawn
Left out:  a group's parent, origin and clip; a label's input; tags; an instance's file; a
           symbol's behaviour, which vgor-symbol shows
