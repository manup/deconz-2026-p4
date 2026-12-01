# upload

Question:  What happens between a PUT of a graphic and its being served?
Point:     The head is checked before a byte of the body is read: API key, name, length, room. The
           body goes to a part file of its own, is read back and checked, and only then moved
           into place and told; a refusal at either check keeps nothing.
Boxes:     the client, the gateway as one participant, the event stream
Arrows:    the head; the head alone checked: its API key, name, length, room; 100 Continue; the
           body; kept apart and checked; put in place; the event; 200 with the success
Highlight: the 200: served from then on
Motion:    each message in turn, 1.1 s apart; not timed by the code, and the event may as
           well follow the 200, as it is queued and sent later
Left out:  which part of the gateway does what, two uploads at once, the part file's path, the
           RIFF check's steps (formats/graphics.md)
