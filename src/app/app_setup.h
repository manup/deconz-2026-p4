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
     --dev       the first ConBee attached (net_stick.h), by its serial number;
                 none found, or --dev=none: no network, the rest runs
     --channel   for a new network only: a kept one keeps its own. Without it an
                 energy scan chooses among 11, 15, 20 and 25 (net_channel.h)
     --permit-join  joining closed; opened for that long once the network is up (D25)
     --ddf-root  legacy deCONZ's own DDFs (Pl_DdfRoot), and the user's in <appdata>/devices

   The components, in the supervisor's order: the store, the model, then network 0,
   whose client the model is. */

#include <stdint.h>
#include "dc_status.h"
#include "args.h"
#include "net_actor.h"
#include "net_stick.h"
#include "supervisor.h"

#define APP_PATH_MAX 1024
#define APP_COMPONENT_MAX 3

typedef struct AppSetup
{
    char appdata[APP_PATH_MAX];
    char database[APP_PATH_MAX];
    char ddfRoot[APP_PATH_MAX];     /* the DDFs that come with the program, when hasDdfRoot */
    char ddfUser[APP_PATH_MAX];     /* the user's own, <appdata>/devices */
    int hasDdfRoot;
    char device[NET_STICK_PATH_MAX];
    int hasNetwork;
    NetActorConfig net;
    uint32_t componentCount;
    SupervisorComponent components[APP_COMPONENT_MAX];
} AppSetup;

/* Settles every choice and logs it; DC_ERR_* when the data directory cannot be had. */
DcStatus AppSetup_FromArgs(const AppArgs *args, AppSetup *setup);

#endif /* APP_SETUP_H */
