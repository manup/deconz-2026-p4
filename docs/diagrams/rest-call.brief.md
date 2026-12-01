# rest-call

Question:  How does a call of a deCONZ v2 resource get answered?
Point:     Every such resource is dispatched alike: the path's kind found, a GET answered from the
           object found in the core and written by its resource, a write carried out by api_write
           through the core's calls, its answers written in deCONZ v2's form. A rule's action and a
           schedule's command are routed as a call too, and go through the same write.
Boxes:     a REST call, a rule's action; ApiRoute_Of; ApiState_Find, ApiWrite_Call; its JSON, the
           sink, RestApi_WriteAnswers
Arrows:    the callers into ApiRoute_Of; a GET to ApiState_Find and its JSON; a write to
           ApiWrite_Call, its effects to the sink, its answers to RestApi_WriteAnswers
Highlight: ApiWrite_Call, the one write path
Motion:    one loop of 14 s, the order alone: a PUT of a light's state, a GET of the light, a
           rule's action on a group, a token along each step, a caption per call
Left out:  /devices and /graphics (their own calls), the etag, the error answers' types, the
           write's workspace
