# zdp-pairs

Question:  Which device profile requests does p4 send, who sends them, and what answers each?
Point:     A response's cluster is its request's with the top bit set, ZDP_RESPONSE, and repeats
           the sequence number; the interview, the binding round and the network map read a
           response; a delete's Mgmt_Leave_req is sent once and nothing waits for an answer.
Boxes:     each request and its response with their clusters, grouped by who sends them
Arrows:    request to response
Highlight: | 0x8000
Left out:  the payloads, the stack's own answers to the coordinator (NWK_addr_req, IEEE_addr_req)
