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

/* What the process runs, from its options and their defaults:

     --appdata   legacy deCONZ's directory (Pl_DataDir), made when missing, so an
                 existing installation keeps its zll.db
     --dev       the first ConBee attached (net_rcp.h), by its serial number;
                 none found, or --dev=none: no network, the rest runs
     --pan       for a new network only, as --channel; without it the stack draws one
     --channel   for a new network only: a kept one keeps its own. Without it an
                 energy scan chooses among 11, 15, 20 and 25 (net_channel.h)
     --permit-join  joining closed; opened for that long once the network is up
     --ddf-root  legacy deCONZ's own DDFs (Pl_DdfRoot), and the user's in <appdata>/devices
     --graphics-root  graphics/ in the data directory the program was built for, and the
                 uploads in <appdata>/graphics
     --http-port     8080, 0 for none: the REST API and the web app's page, one port
     --http-root     webapp/ in the data directory the program was built for, read on every
                     request; none there, the page is 404 and the REST API runs on
     --http-listen   every IPv4 and IPv6 address; or the one named
     --baudrate      the RCP's kind's: 57600 for a ConBee I, else 115200; a RaspBee I wants 57600

   The components, in the supervisor's order: the store, the model, the rest actor
   with the REST API, the http actor when there is a port, then network 0, whose
   client the model is: the page is up while the network comes up. */

#include <stdint.h>
#include "dc_status.h"
#include "args.h"
#include "net_actor.h"
#include "net_rcp.h"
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
    char device[NET_RCP_PATH_MAX];
    char radioName[32];             /* the RCP's, as legacy names it: a ConBee's kind, else RaspBee */
    int hasNetwork;
    NetActorConfig net;
    int hasWebapp;                  /* on --http-port: the stats actor and the page */
    char webappRoot[APP_PATH_MAX];  /* the page's files, its site's root */
    HttpActorConfig http;
    int hasRest;                    /* on --http-port: the rest actor */
    uint16_t httpPort;              /* --http-port, legacy's websocketport too: one port serves both */
    int hasDiscovery;               /* with the REST API: the discovery actor, /description.xml */
    DiscoveryActorConfig discovery;
    uint32_t componentCount;
    SupervisorComponent components[APP_COMPONENT_MAX];
} AppSetup;

/* Settles every choice and logs it; DC_ERR_* when the data directory cannot be had. */
DcStatus AppSetup_FromArgs(const AppArgs *args, AppSetup *setup);

#endif /* APP_SETUP_H */
