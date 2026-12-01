# api-lights-ct

Question:  What colour temperature does a light get for the ct a client asks?
Point:     ct is taken into the light's own ctmin to ctmax first, then into the ct command's
           153 to 500 mired; a light whose range isn't known gets only the command's.
Boxes:     a mired scale with kelvin under it; the command's range; the IKEA bulb's range; a
           light not read yet; two asked values each
Arrows:    each asked value to the value sent
Highlight: the command's range behind both
Left out:  a ctmin of 500 or more, which is not believed; ct_inc; the config's ct.startup;
           hue, sat and xy
