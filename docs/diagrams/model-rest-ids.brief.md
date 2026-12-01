# model-rest-ids

Question:  Which id does a new light or a new sensor get?
Point:     Every id a row holds, a deleted one's too, is never drawn again; a light takes the lowest
           free from 1, a sensor the first free up from the largest held below 1000, so a sensor's
           gaps are never filled, as in deCONZ v2.
Boxes:     ids 1 to 12 for /lights and /sensors, the same ones held
Arrows:    none; the draw's walk on the site
Highlight: the id each draws
Motion:    one loop of 10 s, not to scale: each draw walks from where it starts to its id, 0.7 s an id
Left out:  MODEL_REST_ID_LIMIT, names, a uniqueid kept twice
