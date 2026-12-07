/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ARGS_H
#define ARGS_H

/* The command line, in legacy deCONZ's form: `--name=value`.

   Every option has a default (main.c states them), so `deconz` alone runs. The
   options legacy deCONZ takes and this tree does not use yet are accepted and
   counted, so a service file written for legacy deCONZ starts this one too; any
   other is refused. Values point into argv. */

#include <stdint.h>
#include "dc_status.h"

#define ARGS_CHANNEL_MIN 11
#define ARGS_CHANNEL_MAX 26
#define ARGS_PERMIT_MAX 254          /* 255 would be for ever (Mgmt_Permit_Joining_req) */
#define ARGS_HTTP_PORT 8080          /* the REST API's and the web app's, legacy's compiled default */
#define ARGS_UPNP_MAX 255

typedef struct AppArgs
{
    const char *appdata;        /* --appdata=<dir>, the directory of zll.db; 0: the platform's */
    const char *dev;            /* --dev=<path or usb-serial:serial>; 0: the first RCP found */
    const char *ddfRoot;        /* --ddf-root=<dir>, the DDFs that come with the program; 0: the platform's */
    const char *graphicsRoot;   /* --graphics-root=<dir>, the graphic files that come with the program; 0: the shipped ones */
    const char *httpRoot;       /* --http-root=<dir>, the web app served on the HTTP port; 0: the shipped one */
    int hasNoNetwork;           /* --dev=none */
    uint8_t channel;            /* --channel=<11..26> for a new network; 0: chosen */
    uint16_t panId;             /* --pan=<0x0001..0xfffe> for a new network; 0: drawn */
    uint8_t permitSeconds;      /* --permit-join=<0..254>, once the network is up; 0: closed */
    uint16_t httpPort;          /* --http-port=<0..65535>; ARGS_HTTP_PORT by default, 0: no REST API, the web app not on it */
    const char *httpListen;     /* --http-listen=<address>, numeric; 0: every IPv4 and IPv6 address */
    uint8_t upnp;               /* --upnp=<n>, deCONZ v2's: 0 for no SSDP; 1 by default */
    uint32_t baud;              /* --baudrate=<n>, legacy's, one of the RCP link's rates; 0: by the RCP's kind */
    int isHelp;                 /* --help */
    int isVersion;              /* --version */
    uint32_t legacyIgnored;     /* legacy options accepted and not used yet */
} AppArgs;

/* DC_ERR_INVALID with *bad the index of the first argument refused. */
DcStatus Args_Parse(int argc, char **argv, AppArgs *args, int *bad);

#endif /* ARGS_H */
