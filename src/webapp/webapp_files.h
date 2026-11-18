/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef WEBAPP_FILES_H
#define WEBAPP_FILES_H

/* The web app's page (webapp/, docs/internals/webapp-plan.md §4), built into the
   program by cmake/embed_files.cmake: its suites in webapp/test/ are left out. */

#include "http_files.h"

const HttpFiles *WebappFiles(void);

#endif /* WEBAPP_FILES_H */
