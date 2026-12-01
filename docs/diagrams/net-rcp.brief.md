# net-rcp

Question:  How does p4 find a ConBee when no device is named?
Point:     Each USB serial device the locator lists is asked in turn, by deCONZ v2's rule, which
           ConBee it is; every ConBee is named by its serial number, so the stack finds it again
           wherever the system puts it, and the first found is taken. A RaspBee is never listed.
Boxes:     the four questions, what each finds with its baud rate, the name usb-serial:<serial>,
           the RaspBee
Arrows:    yes down to what it found, no on to the next question
Highlight: the name by serial number
Left out:  a named path that is checked the same way, the firmware's version text
