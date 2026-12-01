# code

Question:  How is the code kept, and how is a code checked against it?
Point:     The code is never kept: an scrypt key of it is, in one string with the parameters
           and the salt it was made with. A check reads those back from the string and
           derives a key of the code sent; the same key means the system's code. So a code
           set by deCONZ v2 checks in p4, and the other way round.
Boxes:     code0, the salt, Tls_Scrypt and its key; the kept string's six fields with their
           first characters; code0 of an arm, Tls_Scrypt again, its key, the comparison
Arrows:    code and salt into scrypt, its key into the string; N, r, p and the salt read back
           into scrypt; the kept key and the new one into the comparison
Highlight: the comparison
Motion:    one loop of 13 s, not timed by the code: the set, the string written field by
           field, then a check reading N, r, p and the salt in turn
Left out:  real values of any salt or key, OpenSSL, the secrets row's columns, what a
           refusal answers
