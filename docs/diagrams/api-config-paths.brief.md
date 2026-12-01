# api-config-paths

Question:  Which paths does /config have, and what can I do on each?
Point:     Three calls, all deCONZ v2's: the short configuration without an API key, the whole
           configuration with one, and a PUT that opens joining or unlocks the gateway.
Boxes:     one box per path and method, as a tree under /api
Arrows:    none; tree lines from /api to each path; each path's method beside it
Highlight: none: every path is deCONZ v2's
Left out:  deCONZ v2's paths below /config not served yet, GET /api/<apikey>, PATCH, status codes
