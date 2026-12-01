# ddf-match

Question:  Which DDF does a device get?
Point:     A DDF is a candidate when it names the device's model and manufacturer, its status is
           enabled and its matchexpr holds; of the candidates the first read wins, and only the
           user's own DDF takes a system one's place.
Boxes:     the device; the three tests in order; the device layer, which runs a matchexpr when
           asked; three example candidates in read order: deCONZ v2's, deCONZ v2's, the user's
Arrows:    device through the three tests; the third test out to the device layer and back; the
           tests down to the candidates; the candidates left to right in read order
Highlight: the user's candidate, chosen over the deCONZ v2 one read first; on the site, the three candidates found in turn and the choice moving to the user's
Motion:    one loop of 14 s, not to scale
Left out:  the Draft rule, the candidate limit, the untested match the interview uses,
           atoms, how a manufacturer constant resolves
