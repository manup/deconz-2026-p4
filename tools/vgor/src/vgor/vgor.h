/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef VGOR_H
#define VGOR_H

/* vgor, the program: a command and its arguments run, what it says written to the
   standard error stream. */

#define VGOR_EXIT_DONE 0
#define VGOR_EXIT_REFUSED 1         /* a file or a gateway refused, a file past 1 MiB among them */
#define VGOR_EXIT_WRONG 2           /* the command was wrong, or a file it names cannot be read */

/* argv[0] is the program's name, argv[1] the command. */
int Vgor_Run(int argc, const char *const *argv);

#endif /* VGOR_H */
