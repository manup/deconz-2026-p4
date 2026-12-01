# http-held

Question:  What happens to a request whose body goes to a file?
Point:     Its head goes to the handler first, its body not read: HELD. Taken with a file, the body
           streams into it and the request goes to the handler again, its body in the file.
           Refused, the answer is written and the rest of the body drained, 2 s or 4 MiB at most,
           so the client reads the answer before the connection closes.
Boxes:     the states HEAD, HELD, STREAM, WAITING, WRITING, DRAIN, CLOSED, with their deadlines
Arrows:    a PUT of a graphic; taken, 100 Continue; all in, synced; refused (400, 403, 413, 503,
           507); not all in time, 408; sent; all come or the time up
Highlight: DRAIN, why a refusal is read before the close
Motion:    one loop of 19 s, the order alone, not to scale: an upload taken and streamed, then one
           refused for its name and drained; a caption names each step
Left out:  what the handler checks, the file's sync, the files' cap's count, a connection gone
           mid-body (its file removed), the request's answer after WAITING
