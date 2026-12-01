# webapp-live

Question:  How does the page keep its link to the process, and when does it poll?
Point:     The page keeps a WebSocket on /stats. One that closes after it opened is asked again a
           second later; one that never opened, 2 s later. After two that never opened, a GET of
           /stats asks why: answered, a proxy drops the upgrade and the page polls each second for
           good; not answered, p4 is down, and a socket is asked again in 5 s.
Boxes:     connecting, open, closed, GET /stats, polling
Arrows:    it opens; never opened; it closes; the wait back to connecting; two failed to the GET;
           answered to polling; not answered back to connecting
Highlight: polling, where the page gives up on sockets
Motion:    one loop of 14 s at live.js's waits (BACKOFF_MS 1, 2, 5 s; POLL_MS 1 s): a page behind a
           proxy, two sockets that never open 2 s apart, the GET answered, polling; then a working
           socket closed by a restart and opened again a second later. A socket's own failing is
           drawn quick, as the network decides it
Left out:  the frame's JSON, the link's word in the masthead, stop(), the state's age
