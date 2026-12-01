# api-config-unlock

Question:  Who may make an API key, and what does PUT /config's unlock change about it?
Point:     POST /api makes a key for a client on the gateway's own host at any time; a client on
           another host gets one only while the unlock holds, linkbutton true, else 403 with
           error 101.
Boxes:     POST /api; this host?, unlocked?; a key; 403, error 101; the unlock's window
Arrows:    the request through the two questions to a key or the refusal; the window read by
           unlocked?
Highlight: on the site, each request's path in turn, and where it ends
Motion:    one loop of 13 s, three requests: one from the gateway itself, one from another host
           inside the unlock's window, one after it; the window's 60 s are not to scale
           (CoreGateway_IsUnlocked: until now + seconds)
Left out:  the body's devicetype and username checks, a key known already, forwarding headers,
           the 503s
