# zcl-default

Question:  Which Default Response does p4 send to a frame a device sent it?
Point:     None to a Default Response or a frame answered otherwise; SUCCESS to a frame taken, or
           to a report or a response, only when the frame asks for one; otherwise an error, sent
           even when the frame disabled the Default Response, but never to the broadcast endpoint.
Boxes:     the questions in the order the codec asks them, the three errors, SUCCESS, none
Arrows:    no to the next question, yes down
Highlight: the errors, sent always; on the site, three frames taking their way
Motion:    a report that asks for one, a command to a server the endpoint has not, and a Default
           Response from the device, each walked through the questions, in a loop of 18 s;
           the pace is not the code's, the order is
Left out:  broadcast and group frames, which get none; the Default Response's own fields
