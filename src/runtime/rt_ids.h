/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef RT_IDS_H
#define RT_IDS_H

/* Every actor and message queue id in the process, in one place so that no two
   collide. 0 is the actor service's empty id. */

#define RT_QUEUE_CORE           1   /* the supervisor, the model, the stats and the REST API */
#define RT_QUEUE_TIMER          2
#define RT_QUEUE_ZIGBEE0           3
#define RT_QUEUE_STORE          4
#define RT_QUEUE_IO             5   /* the http actor's thread, which polls its sockets */
#define RT_QUEUE_DISCOVERY      6   /* the discovery actor's thread, which polls its SSDP socket */
#define RT_QUEUE_TEST_FIRST     100 /* test/ only */

#define RT_ACTOR_PROCESS        1   /* the main and signal threads: they send, never receive */
#define RT_ACTOR_SUPERVISOR     2
#define RT_ACTOR_TIMER          3
#define RT_ACTOR_STORE          4
#define RT_ACTOR_CORE           5
#define RT_ACTOR_HTTP           6
#define RT_ACTOR_STATS          7   /* the web app's stats, on the core queue */
#define RT_ACTOR_REST           8   /* the REST API, on the core queue */
#define RT_ACTOR_DISCOVERY      9   /* SSDP and /description.xml, on the discovery queue */
#define RT_ACTOR_ZIGBEE0           10

#define RT_ACTOR_TEST_FIRST     1000 /* test/ only */

#endif /* RT_IDS_H */
