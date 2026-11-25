# request

Question:  What happens to a request after I POST commands, and where do I see its end?
Point:     A request is open until it ends in one of six ways; while it is open GET reads it and
           DELETE cancels it; when it ends its handled event comes once, and then it is gone.
Boxes:     the POST; the open request with the four states a GET shows; the six results; the
           handled event; the forgotten request
Arrows:    POST into the open request, or refused at once with no request; open to each result;
           every result to the handled event, then to forgotten
Highlight: the handled event: the one place the outcome arrives
Left out:  the order of the open states (it isn't fixed: a request can go back to queued),
           timeouts, how many requests may be open, the WebSocket's buffering
