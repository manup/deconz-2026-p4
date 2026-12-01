# zdp-frames

Question:  What does a ZDP request hold, and how is its response read?
Point:     A request names the device's address and, for a simple descriptor, the endpoint; every
           response opens with the request's sequence number, a status and the address; a simple
           descriptor follows with its length, and must end exactly there. That body, from the
           endpoint on, is what zll.db keeps.
Boxes:     a Simple_Desc_req and its Simple_Desc_rsp as octet strips with invented values
Arrows:    none
Highlight: on the site, the field being written or read
Motion:    the request's fields lit in turn, then the response's, 1 s each, in a loop of 17 s, a
           line saying what each field holds; the pace is not the code's, the order is
Left out:  the other requests' layouts, the APS header, the node descriptor's bits
