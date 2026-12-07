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

/* The http actor: HTTP/1.1 on a
   thread and queue of its own, the io thread, a component of the supervisor
   (lifecycle.h). The thread polls its sockets for HTTP_ACTOR_POLL_MS, then serves its
   queue, so a message waits at most that long.

   Each connection is an HttpConn (http_conn.h); the actor reads and writes its socket.
   A GET or HEAD of a site's file is answered here, 304 when the client has
   it; any other GET or HEAD goes to its site's handler as HTTP_M_REQUEST (http_msg.h)
   with a body slot, the request's body in it. The answer's body is the handler's object
   in the store (HttpActor_Store, http_store.h), of any length, sent from there in pieces
   of HTTP_ACTOR_PIECE_BYTES and let go once sent. Another method is 405. A request that
   finds every slot lent waits for one, oldest first, and is answered 503 when none is
   let go in HTTP_ACTOR_WAIT_MS. Once at its handler, it is answered 504 when the answer
   has not come in HTTP_ACTOR_ANSWER_MS.

   A WebSocket handshake (RFC 6455) is checked here, 426 for another version and 400
   for a bad key, and goes to the handler as an upgrade, which it takes with a 101. While
   sockets are open, the handler is told it may send the next event, its object in the
   store, to a place lent for it (http_msg.h), and the next is told once it comes. A
   queued event goes to each socket's queue of HTTP_ACTOR_QUEUE_MAX, sent first; a
   socket whose queue is full is closed with 1008. A droppable one goes only to the
   sockets that take its kind, and is dropped where the queue is half full, never
   closing a socket. A client's whole text frame of a socket goes to the handler, which
   names the socket's kinds, at most one a socket in HTTP_ACTOR_TEXT_MS, a newer one
   replacing one that waits, so no client floods the handler's queue; the handler is told
   when the kinds any socket takes change.
   A latest one is held at its place,
   each socket skipping to the newest when it reads slowly (http_events.h), so no socket
   holds another back; at most a site's eventSlots places are its events', and at that
   cap the next is lent once a socket lets one go; of every site's together at most
   HTTP_ACTOR_EVENTS_MAX. Frames are sent from the store in pieces, as answers are. A
   socket that takes no frame in HTTP_CONN_FRAME_MS is gone.

   A site is a handler with its files, its policy and its paths; a listener serves one
   or more sites, so the web app and the REST API share one port.
   Each request is a site's, by its path: the site whose own path it is, or under whose
   prefix it lies; else, for a GET or HEAD, one with a file of that name, in its table or
   under its root, a root's sent from there in pieces; else the one that takes every path
   no other does, the REST API's, as legacy's port serves any path not a file. A WebSocket's
   handshake is so too, its files left out: on the web app's path its, on any other
   the REST API's, as legacy upgrades on any path. A path no site takes is 404. Every
   answer carries its site's Content-Security-Policy. An API site's
   every method goes to its handler with its body in the slot, OPTIONS is answered here
   as legacy answers it, and every answer carries legacy's Access-Control-Allow-Origin;
   a request is local only when its peer is the loopback and it names no proxy's
   forwarding (http_view.h). Each site's events go to its own sockets from slots of its
   own, lent to its handler, so no site's events wait for another's.

   A site may name the paths whose bodies go to a file (takesFile): such a request's head
   goes to the handler marked held, no body read, the connection's heads held for it
   (http_conn.h). Taken with HTTP_MSG_TAKE and a file, the body is written to that new
   file as it comes, synced, and the request sent to the handler again, its body in the
   file; the handler owns the file from then on. Refused with any other status, or longer
   than the site's fileBytesMax, 0 refusing every body, the answer is sent, the body drained
   and the connection closed. At most
   HTTP_ACTOR_FILES_AT_ONCE bodies go to files at once, 503 past them; a connection gone
   before its body's end removes the file. An answer may name a file in place of an
   object: sent from it in pieces, or 304 when the request names its etag.

   A listener that cannot be bound is logged and left out: the process runs on without
   it. Everything is in static storage; one per process. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "pl_net.h"
#include "http_conn.h"
#include "http_files.h"
#include "http_root.h"
#include "http_store.h"

#define HTTP_ACTOR_POLL_MS 5
#define HTTP_ACTOR_QUEUE_CAPACITY 32
#define HTTP_ACTOR_LISTENER_MAX 6
#define HTTP_ACTOR_SITE_MAX 3               /* the web app's, the REST API's and /description.xml's */
#define HTTP_ACTOR_CONN_MAX 32              /* every site's together: no more while the events' masks are 32 bits */
#define HTTP_ACTOR_SLOT_COUNT 4             /* requests at the handlers at once, each its body's slot */
#define HTTP_ACTOR_SLOT_BYTES HTTP_CONN_IN_MAX
#define HTTP_ACTOR_ANSWER_MS 2000u
#define HTTP_ACTOR_WAIT_MS 2000u            /* a request waits for a slot this long at most */
#define HTTP_ACTOR_TEXT_MS 250u             /* a socket's texts passed at most so often, the latest kept */
#define HTTP_ACTOR_QUEUE_MAX 32u            /* a socket's events that must arrive, not sent yet */
#define HTTP_ACTOR_EVENT_SLOTS 4u           /* a site's latest events' places by default, as many as its slow readers need */
#define HTTP_ACTOR_EVENTS_MAX (HTTP_ACTOR_EVENT_SLOTS + 2u)  /* every site's places: the web app's slots, one each of the others' */
#define HTTP_ACTOR_BACKLOG 16
#define HTTP_ACTOR_PIECE_BYTES 4096u        /* a connection's piece of an answer, copied out of the store */
#define HTTP_ACTOR_FILES_AT_ONCE 2u         /* bodies going to files, held, streamed or at their handler */

/* The store of the answers' bodies and the events (http_store.h): for 1 to 2 clients of a network of up
   to 350 devices, whose full state is some 1 MB; a build may set it
   larger (DECONZ_HTTP_STORE_BYTES). */
#ifndef HTTP_ACTOR_STORE_BYTES
#define HTTP_ACTOR_STORE_BYTES (2u * 1024 * 1024)
#endif

typedef struct HttpActorSite
{
    const HttpFiles *files;         /* 0 for none; must outlive the actor */
    const char *root;               /* a web root (http_root.h); 0 for none; must outlive the actor */
    am_actor_id handler;            /* what the files do not answer; 0: 404 */
    DcStr path;                     /* the one its handler takes; empty: every path no other site takes */
    DcStr prefix;                   /* its handler's before any file: the prefix and every path under it; empty: none */
    DcStr securityPolicy;           /* empty: none; must outlive the actor */
    int isApi;                      /* every method to the handler, with legacy's CORS headers */
    uint32_t eventSlots;            /* its latest events' places, at most HTTP_ACTOR_EVENT_SLOTS, which 0
                                       stands for; 1 is enough when all are queued */
    int (*takesFile)(uint8_t method, DcStr path); /* 1 for a request whose body goes to a file; 0: none does */
    uint32_t fileBytesMax;          /* the most octets of such a body: a longer one 413 before its handler sees it */
} HttpActorSite;

typedef struct HttpActorConfig
{
    uint32_t listenerCount;
    PlAddress listeners[HTTP_ACTOR_LISTENER_MAX];
    uint8_t listenerSites[HTTP_ACTOR_LISTENER_MAX]; /* each listener's sites, a bit each of sites; 0: all */
    uint32_t siteCount;
    HttpActorSite sites[HTTP_ACTOR_SITE_MAX];
} HttpActorConfig;

typedef struct HttpActorStats
{
    uint32_t listening;             /* listeners open */
    uint32_t accepted;
    uint32_t refusedFull;           /* connections closed at once: no room */
    uint32_t requests;
    uint32_t files;                 /* answered from a site's root or table, 304s among them */
    uint32_t forwarded;
    uint32_t answerTimeouts;        /* 504 */
    uint32_t slotsBusy;             /* 503: no slot let go in HTTP_ACTOR_WAIT_MS */
    uint32_t slotsWaited;           /* requests that found every slot lent and waited */
    uint32_t connsOpen;
    uint32_t connsPeak;
    uint32_t slotsLent;
    uint32_t slotsPeak;
    uint32_t upgrades;              /* WebSockets opened */
    uint32_t socketsOpen;
    uint32_t eventsSent;            /* frames, one a socket */
    uint32_t eventsReplaced;        /* latest events a socket skipped for a newer one */
    uint32_t socketsFull;           /* closed with 1008: their queue full */
    uint32_t socketsSlow;           /* closed: a frame not taken in time */
    uint32_t framesRefused;         /* the client's, by the closed connections */
    uint32_t eventsDropped;         /* droppable events a socket's half-full queue refused */
    uint32_t textsPassed;           /* a client's text frames handed to its handler */
    uint32_t textsReplaced;         /* one waiting replaced by a newer within HTTP_ACTOR_TEXT_MS */
    uint32_t textsIgnored;          /* longer, fragmented or binary, by the closed connections */
    uint32_t objectsLive;           /* the store's objects not let go */
    uint32_t storePeak;             /* its highest use, in octets */
    uint32_t storeRefused;          /* objects a handler could not keep: answered 503 */
    uint32_t bodiesToFiles;         /* bodies written to a file its handler named */
    uint32_t bodiesBroken;          /* a file not made or not written, or its connection gone */
    uint32_t filesSent;             /* answers sent from a file, 304s among them */
    uint32_t filesOpen;             /* now: bodies being written, answers being sent from a file */
} HttpActorStats;

/* Creates the queue, registers the actor and starts its thread; the listeners open on
   the supervisor's LIFECYCLE_M_START. */
DcStatus HttpActor_Init(const HttpActorConfig *config);

/* A body slot's memory, for the handler it is lent to; 0 for no such slot. */
uint8_t *HttpActor_Slot(uint32_t slot, uint32_t *cap);

/* The store a handler keeps an answer's body in, its id going with HTTP_M_ANSWER. */
HttpStore *HttpActor_Store(void);

/* The port listener index is bound to, once the actor has reported started: its
   reader learns of that by the lifecycle's messages, which order it after the write. */
uint16_t HttpActor_ListenerPort(uint32_t index);

/* Its counters, copied on its own thread: for a test that has stopped the runtime. */
void HttpActor_GetStats(HttpActorStats *stats);

#endif /* HTTP_ACTOR_H */
