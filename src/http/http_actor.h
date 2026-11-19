/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_ACTOR_H
#define HTTP_ACTOR_H

/* The http actor (docs/internals/http-plan.md §2, webapp-plan.md §3): HTTP/1.1 on a
   thread and queue of its own, the io thread, a component of the supervisor
   (lifecycle.h). The thread polls its sockets for HTTP_ACTOR_POLL_MS, then serves its
   queue, so a message waits at most that long.

   Each connection is an HttpConn (http_conn.h); the actor reads and writes its socket.
   A GET or HEAD of a file of its table is answered here, 304 when the client has it;
   any other GET or HEAD goes to the handler as HTTP_M_REQUEST (http_msg.h) with a body
   slot, and is answered 504 when the answer has not come in HTTP_ACTOR_ANSWER_MS, or
   503 when no slot is free; another method is 405, a path with no file and no handler
   404. Every answer carries the config's Content-Security-Policy.

   A WebSocket handshake (RFC 6455) is checked here, 426 for another version and 400
   for a bad key, and goes to the handler as an upgrade, which it takes with a 101. While
   sockets are open, the handler is lent a slot for the next event and gives it back
   written (http_msg.h), and the next is lent at once. A queued event is copied to each
   socket's queue of HTTP_ACTOR_RING_BYTES, sent first; a socket whose queue is full is
   closed with 1008, and an event longer than a queue can hold is refused. A latest one
   is sent from its slot, each socket skipping to the newest when it reads slowly
   (http_events.h), so no socket holds another back; at most HTTP_ACTOR_EVENT_SLOTS
   slots are the events', the rest kept for requests, and at that cap the next is lent
   once a socket lets one go. A socket that takes no frame in HTTP_CONN_FRAME_MS is gone.

   Each listener serves a site: its files, its handler and its policy. An API site's
   (the REST API's, http-plan.md §1) every method goes to its handler with its body in
   the slot, OPTIONS is answered here as legacy answers it, and every answer carries
   legacy's Access-Control-Allow-Origin; a request is local only when its peer is the
   loopback and it names no proxy's forwarding (http_view.h). Events go to the sockets
   of the site whose handler sent them.

   A listener that cannot be bound is logged and left out: the process runs on without
   it. Everything is in static storage; one per process. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "pl_net.h"
#include "http_files.h"
#include "http_ring.h"

#define HTTP_ACTOR_POLL_MS 5
#define HTTP_ACTOR_QUEUE_CAPACITY 32
#define HTTP_ACTOR_LISTENER_MAX 6
#define HTTP_ACTOR_SITE_MAX 2               /* the web app's and the REST API's */
#define HTTP_ACTOR_CONN_MAX 32              /* every site's: the plan's 64 wait for the events' 32-bit masks */
#define HTTP_ACTOR_SLOT_COUNT 8
#define HTTP_ACTOR_SLOT_BYTES (64u * 1024)  /* the stats with 64 devices at their longest fit (unit.stats_json) */
#define HTTP_ACTOR_ANSWER_MS 2000u
#define HTTP_ACTOR_RING_BYTES (16u * 1024)  /* a socket's queue of events that must arrive */
#define HTTP_ACTOR_QUEUED_MAX (HTTP_ACTOR_RING_BYTES - HTTP_RING_ENTRY_HEAD) /* a queued event at most */
#define HTTP_ACTOR_EVENT_SLOTS 4u           /* of HTTP_ACTOR_SLOT_COUNT, the events' at most */
#define HTTP_ACTOR_BACKLOG 16

typedef struct HttpActorSite
{
    const HttpFiles *files;         /* 0 for none; must outlive the actor */
    am_actor_id handler;            /* what the files do not answer; 0: 404 */
    DcStr securityPolicy;           /* empty: none; must outlive the actor */
    int isApi;                      /* every method to the handler, with legacy's CORS headers */
} HttpActorSite;

typedef struct HttpActorConfig
{
    uint32_t listenerCount;
    PlAddress listeners[HTTP_ACTOR_LISTENER_MAX];
    uint8_t listenerSites[HTTP_ACTOR_LISTENER_MAX]; /* each listener's site, an index of sites */
    uint32_t siteCount;
    HttpActorSite sites[HTTP_ACTOR_SITE_MAX];
} HttpActorConfig;

typedef struct HttpActorStats
{
    uint32_t listening;             /* listeners open */
    uint32_t accepted;
    uint32_t refusedFull;           /* connections closed at once: no room */
    uint32_t requests;
    uint32_t files;                 /* answered from the table, 304s among them */
    uint32_t forwarded;
    uint32_t answerTimeouts;        /* 504 */
    uint32_t slotsBusy;             /* 503 */
    uint32_t connsOpen;
    uint32_t connsPeak;
    uint32_t slotsLent;
    uint32_t slotsPeak;
    uint32_t upgrades;              /* WebSockets opened */
    uint32_t socketsOpen;
    uint32_t eventsSent;            /* frames, one a socket */
    uint32_t eventsReplaced;        /* latest events a socket skipped for a newer one */
    uint32_t eventsTooLarge;        /* queued events longer than a queue */
    uint32_t socketsFull;           /* closed with 1008: their queue full */
    uint32_t socketsSlow;           /* closed: a frame not taken in time */
    uint32_t framesRefused;         /* the client's, by the closed connections */
} HttpActorStats;

/* Creates the queue, registers the actor and starts its thread; the listeners open on
   the supervisor's LIFECYCLE_M_START. */
DcStatus HttpActor_Init(const HttpActorConfig *config);

/* A body slot's memory, for the handler it is lent to; 0 for no such slot. */
uint8_t *HttpActor_Slot(uint32_t slot, uint32_t *cap);

/* The port listener index is bound to, once the actor has reported started: its
   reader learns of that by the lifecycle's messages, which order it after the write. */
uint16_t HttpActor_ListenerPort(uint32_t index);

/* Its counters, copied on its own thread: for a test that has stopped the runtime. */
void HttpActor_GetStats(HttpActorStats *stats);

#endif /* HTTP_ACTOR_H */
