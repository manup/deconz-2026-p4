# rest-api-route

Question:  Which answer does a request get before any resource sees it?
Point:     The gateway asks in order: a path under /api, an API key in it, the key known, a
           resource named, one p4 serves; the first no answers. Only a served resource's call
           answers anything else, and a path or method it lacks is 404 too: error 3 for a GET,
           error 4 for any other.
Boxes:     a request; five questions; their answers; the resource's call
Arrows:    yes down the questions, no out to each answer; the call's lack back to the 404
Highlight: the call, where a served request is answered; on the site each request's way
Motion:    one loop of 18 s, four requests in turn, as restHandle asks: a known light, the short
           configuration, a key not known, a resource not served; no timing is claimed
Left out:  the http actor's files, the WebSocket, POST /api's own checks, the answer's store
