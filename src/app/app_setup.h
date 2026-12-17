/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef APP_SETUP_H
#define APP_SETUP_H

/* What the process runs, settled from its options and their defaults, each choice logged.
   The components, in the supervisor's order: the store, the model, the rest actor with the
   REST API, the http actor when there is a port, the discovery actor with the REST API,
   then network 0, whose client the model is: the page is up while the network comes up. */

#include <stdint.h>
#include "dc_status.h"
#include "args.h"
#include "zigbee_actor.h"
#include "zigbee_rcp.h"
#include "discovery_actor.h"
#include "http_actor.h"
#include "supervisor.h"

#define APP_PATH_MAX 1024
#define APP_COMPONENT_MAX 6

typedef struct AppSetup
{
    char appdata[APP_PATH_MAX];
    char database[APP_PATH_MAX];
    char ddfRoot[APP_PATH_MAX];     /* the DDFs that come with the program, when hasDdfRoot */
    char ddfUser[APP_PATH_MAX];     /* the user's own, <appdata>/devices */
    char graphicsRoot[APP_PATH_MAX];    /* the graphic files that come with the program */
    char graphicsUploads[APP_PATH_MAX]; /* those uploaded, <appdata>/graphics */
    int hasDdfRoot;
    char device[ZIGBEE_RCP_PATH_MAX];
    char radioName[32];             /* the RCP's, as deCONZ v2 names it: a ConBee's kind, else RaspBee */
    int hasNetwork;
    ZigbeeActorConfig net;
    int hasWebapp;                  /* on --http-port: the stats actor and the page */
    char webappRoot[APP_PATH_MAX];  /* the page's files, its site's root */
    HttpActorConfig http;
    int hasRest;                    /* on --http-port: the rest actor */
    uint16_t httpPort;              /* --http-port, deCONZ v2's websocketport too: one port serves both */
    int hasDiscovery;               /* with the REST API: the discovery actor, /description.xml */
    DiscoveryActorConfig discovery;
    uint32_t componentCount;
    SupervisorComponent components[APP_COMPONENT_MAX];
} AppSetup;

/* Settles every choice and logs it; DC_ERR_* when the data directory cannot be had. */
DcStatus AppSetup_FromArgs(const AppArgs *args, AppSetup *setup);

#endif /* APP_SETUP_H */
