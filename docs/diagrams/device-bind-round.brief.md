# device-bind-round

Question:  How does a binding round go, and what happens when a step fails?
Point:     A round reads the binding table, then for each binding in turn makes it if needed and
           reads its reports back, configuring those not as the DDF has them; after the last it
           removes a stray, which starts a new round, or is done for an hour. Any step that fails
           ends the whole round, tried again later each time.
Boxes:     the states of BindRoundState: OFF, READY, READ_TABLE, CREATE, READ_CONFIG, CONFIGURE,
           REMOVE; a junction for the choice per binding; a band for what is done once per binding
Arrows:    BindRound_Start; due; the next page; read to its end, or no Mgmt_Bind_req; not bound or
           bound over 30 min ago into CREATE, bound already into READ_CONFIG; bound; differs and
           taken; the next binding; after the last: strays to REMOVE, else done; removed: a new
           round at once; refused: done; a failed step back to READY (dashed)
Highlight: on the site, the state the round is in, played through a first round of two bindings
           with one stray and the round the removal starts
Motion:    one loop of 30 s, not to scale: each request about 1.6 s, where the code waits up to
           31 s for a confirm and 2 s or 8 s for an answer; the step counts as BindRound_Handle
           counts it, a new step per request; the second round asks nothing because each binding
           is bound, made within 30 min, and each report was read back within the hour
Left out:  groupcast bindings, which have no reports read; the capacity of four rounds at once; the
           busy case; the manufacturer code that splits reads; the removal limit between rounds
