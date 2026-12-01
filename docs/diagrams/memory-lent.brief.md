# memory-lent

Question:  What does lending memory to another thread mean?
Point:     Lent memory has one owner at a time: the lender fills it, lends it by a message that
           carries only a number or an address, and touches it again only once it is given back.
Boxes:     a body slot between the io and core threads; a save between the core and store threads;
           each as owner's, lent, owner's again
Arrows:    the message that lends it; the one that gives it back
Highlight: the borrower's time with it
Motion:    one loop of 10 s, not to scale: a token for the owner along each timeline in turn
Left out:  the answer store, a refused lend, slot counts, the store's batch
