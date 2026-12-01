# search

Question:  What does GET /sensors/new answer before, during and after a search?
Point:     lastscan is "none" until the first search, "active" while the network is open, 60 s,
           listing each sensor that joins by its id, then the time the search began, the found
           still listed. A new search forgets them.
Boxes:     the three values of lastscan as states; the answer of GET /sensors/new
Arrows:    POST /sensors; 60 s passed; a sensor joining while open; POST again
Highlight: on the site, the value lastscan has; still, "active"
Motion:    one loop of 14 s, not to scale: the 60 s of API_WRITE_SEARCH_S counted down 10 s a
           second, Switch 7 joining at 30 s left
Left out:  the network opened by other means, which shows "active" too, the
           added event's JSON, a search refused while the network is down
