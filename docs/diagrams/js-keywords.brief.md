# js-keywords

Question:  Which JavaScript may a DDF write, and when does a script outside it fail?
Point:     A keyword the DDFs never use is refused when the DDF is compiled, and the DDF loads
           without that program; a built-in the interpreter lacks compiles and fails only at a run
           that calls it.
Boxes:     the keywords taken and refused, split at JS_KW_UNSUPPORTED; two examples of failing
Arrows:    none
Highlight: none
Left out:  punctuators; regular expressions, which the lexer never reads
