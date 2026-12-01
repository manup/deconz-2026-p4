# ddf-load-states

Question:  What happens the first time a device's match asks for a DDF?
Point:     ddf_load reads the file again, compiles it only when its length and hash are still the
           index's, and keeps whatever comes of it: one of five outcomes, never tried again; only a
           compiled DDF takes part in the match.
Boxes:     the states of DdfLoadState: NOT_TRIED and the five outcomes; the three checks as
           contracts: DdfReader_File, the FNV-1a hash, Ddf_Compile
Arrows:    asked; read; same; DC_OK; not read; differs; DC_ERR_INVALID; DC_ERR_NO_SPACE
Highlight: COMPILED; on the site the outcome under way, played through a plug's DDF compiled, a
           sensor's edited DDF found changed, and a second plug answered from what was kept
Motion:    one loop of 16 s, not to scale: a check a second and a half
Left out:  the reader's tokens; script refusals, which leave the DDF compiled; the stats
