# zcl-text

Question:  What text does a DDF script get for a string attribute?
Point:     The text is what legacy deCONZ makes of the octets, quirks included: its own UTF-8 test
           decides, then Latin-1 for a character string, else the octets in hex.
Boxes:     a character string's octets, the trailing NULs dropped, legacy's UTF-8 test, the
           Latin-1 test, the three texts that can come out; an octet string's octets, its own
           test, the two texts that can come out
Arrows:    left to right through the tests, yes to the right, no down to the next test
Highlight: legacy's two UTF-8 tests, where the codec follows legacy rather than the standard
Left out:  the longest string read, buffer sizes, how Qt's decoder handles each ill-formed sequence
