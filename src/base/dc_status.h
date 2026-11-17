/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_STATUS_H
#define DC_STATUS_H

/* The status every operation in this tree returns. Values are never renumbered. */
typedef enum DcStatus
{
    DC_OK = 0,
    DC_ERR_INVALID = 1,         /* an argument is out of its stated range */
    DC_ERR_NO_SPACE = 2,        /* a fixed pool or buffer is full */
    DC_ERR_NOT_FOUND = 3,
    DC_ERR_STATE = 4,           /* the operation is not allowed in the current state */
    DC_ERR_IO = 5,              /* the platform refused or failed */
    DC_ERR_UNSUPPORTED = 6,     /* not implemented on this platform or in this build */
    DC_ERR_WOULD_BLOCK = 7,     /* nothing can be done now without waiting: try again when ready */
    DC_ERR_CLOSED = 8           /* the other end closed or reset the connection */
} DcStatus;

/* Fails the build when cond is false; name says what it guards. */
#define DC_STATIC_ASSERT(name, cond) typedef char dc_static_assert_##name[1 - 2 * !(cond)]

#endif /* DC_STATUS_H */
