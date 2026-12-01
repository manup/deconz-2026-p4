# upload

Question:  What happens between a PUT of a graphic and its being served?
Point:     The head is checked before a byte of the body is read: name, length, room. The
           body goes to a part file of its own, is read back and checked, and only then moved
           into place and told; a refusal at either check keeps nothing.
Boxes:     the client, http, graphics, the event stream
Arrows:    the head; GraphicsFiles_Take; take it; 100 Continue; the body; written to the part
           file; GraphicsFiles_Put; moved into place; the event; the success; 200
Highlight: the 200: served from then on
Motion:    each message in turn, 1.1 s apart; not timed by the code, and the event may as
           well follow the 200, as it is queued and sent later
Left out:  the API key's check, two uploads at once, the part file's path, the RIFF check's
           steps (formats/graphics.md)
