/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_DEVICES_API_H
#define REST_DEVICES_API_H

/* The /devices resource's calls, answered from the model on the core thread, the rest
   actor's: its listing, a device, a sub-device's commands and a request of them, an open
   request read or cancelled (rest_devices.h writes their JSON). One per process: a POST's
   commands are read into this module's own state. */

#include <stdint.h>
#include "rest_api.h"

#define REST_DEVICES_STREAM_REQUESTS 1  /* the API site's sockets of handled requests (http_msg.h) */

RestCallResult RestDevicesApi_Call(const RestCall *call);

/* The stream a WebSocket of route's path is of: REST_DEVICES_STREAM_REQUESTS for
   /devices/requests, else 0, none. */
uint8_t RestDevicesApi_Stream(const RestRoute *route);

#endif /* REST_DEVICES_API_H */
