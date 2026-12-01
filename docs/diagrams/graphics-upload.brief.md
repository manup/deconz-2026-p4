# graphics-upload

Question:  What happens to an uploaded graphic before it is in the library?
Point:     A body past 1 MiB is refused at once (413); its name and the uploads' room are allowed
           before a byte is written (400, 507 otherwise); the http actor writes the body to a part
           file; once it is all there the library reads it back, checks it, and renames it into
           place, or removes it (400). Only a good file takes its place, and its event follows.
Boxes:     the PUT, Take, the part file, Put, the file in place; the three refusals; the event
Arrows:    left to right, taken, all in, good; down to a refusal or the event
Highlight: the file in its place
Motion:    a loop of 18 s, the order alone, not to scale: a good file all the way; one the check
           refuses at Put; one of 1.5 MiB refused by the http actor; a caption per step
Left out:  the http actor's held head and 100 Continue, the 2 s drain's details, the index's
           order, the hash text, the messages between the actors
