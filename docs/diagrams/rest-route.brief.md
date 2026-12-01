# rest-route

Question:  Where does the REST actor send a request?
Point:     Questions in turn: a path not under /api is 404; /api itself makes an API key, for this
           host as localhost or while unlocked; an API key not known is 403, but for the basic
           config; the API key alone gives the full state; anything else goes to its resource's
           call, one line of a table each.
Boxes:     five questions, each with its answer; the last no, 404
Arrows:    the exit of each question to its answer, the other way down to the next
Highlight: a resource's call, where nearly every request goes, in the still alone; in motion amber is the
           question asked and the answer reached, and the legend says so
Motion:    one loop of 15 s, the order alone: POST /api, a GET with an API key not known, a GET
           of a light, each lighting the questions it passes and the answer it ends at
Left out:  the WebSocket's upgrade (rest-streams), the resources' own paths, the answer's way back
