/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_MSG_H
#define HTTP_MSG_H

/* What the http actor and the actor that answers its requests say (http-plan.md §2).
   Both are notifications: an answer may take longer than the service lets a request
   wait, and the http actor keeps its own deadline (a 504).

   A request lends its handler a body slot, memory of the http actor's own, its body at
   the slot's start; the handler gives the slot back with HTTP_M_ANSWER. From the request
   until the answer the slot is the handler's alone, after it the http actor's; the
   messages between them are what orders the two threads' writes and reads. The answer's
   body is an object the handler kept in the http actor's store (HttpActor_Store,
   http_store.h), of any length: its id goes with the answer, the http actor its one
   reader, who lets it go once it is sent or no longer can be.

   The WebSocket's events go the same way: while a socket is open, the http actor lends
   the handler a slot for the next event (HTTP_M_EVENT_SLOT), and the handler gives it
   back with the event written in it (HTTP_M_EVENT). An event of HTTP_MSG_EVENT_QUEUED
   is copied to every socket's queue and must arrive, in order; one of
   HTTP_MSG_EVENT_LATEST replaces the last of its kind, as a snapshot does, and is sent
   from the slot, a socket that reads slowly skipping to the newest. One slot is lent at
   a time, the next once the last is back.

   A site's sockets are of streams: a handler that takes a handshake names the socket's
   in its 101, 0 the site's own, and an event goes to the sockets of the stream it names
   alone. So a handler keeps a socket a client asked for apart from the site's others,
   whose clients would not know its events; a latest event is of stream 0 only, as one
   replaces the last of the site's. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "dc_str.h"

/* notify, http actor to handler: u32 tag, u8 method, string path, string query,
   u32 slot, u8 upgrade: 1 for a WebSocket handshake, which the handler takes with a
   101 or refuses with any other status */
#define HTTP_M_REQUEST  AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)
/* notify, handler to http actor: u32 tag, u32 slot, u16 status, u32 object: the body's id
   in the store, HTTP_STORE_NONE for none, string Content-Type, string Cache-Control, u8
   stream: a 101's socket's */
#define HTTP_M_ANSWER   AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)
/* notify, http actor to handler: u32 slot, the next event's */
#define HTTP_M_EVENT_SLOT AM_MESSAGE_ID_SPECIFIC_NOTIFY(3)
/* notify, handler to http actor: u32 slot, u32 length of the event in it, text, u8
   kind (HTTP_MSG_EVENT_*), u8 stream: the sockets it goes to; a length of 0 gives the
   slot back with none */
#define HTTP_M_EVENT    AM_MESSAGE_ID_SPECIFIC_NOTIFY(4)

#define HTTP_MSG_EVENT_QUEUED 0
#define HTTP_MSG_EVENT_LATEST 1

#define HTTP_MSG_STREAM_SITE 0          /* a site's own sockets' */

#define HTTP_MSG_PATH_MAX 1024

#define HTTP_MSG_HOST_MAX 255

typedef struct HttpMsgRequest
{
    uint32_t tag;                   /* the connection's, given back with the answer */
    uint8_t method;                 /* HttpMethod */
    DcStr path;                     /* views into the message, for its handling only */
    DcStr query;
    uint32_t slot;
    int isUpgrade;
    uint32_t bodyLength;            /* the request's body, at the slot's start */
    int isLocal;                    /* its client is this host (http_view.h) */
    DcStr host;                     /* its Host field, at most HTTP_MSG_HOST_MAX; empty: none */
} HttpMsgRequest;

typedef struct HttpMsgAnswer
{
    uint32_t tag;
    uint32_t slot;
    uint16_t status;
    uint32_t object;                /* the body's id in the store; HTTP_STORE_NONE: none */
    DcStr contentType;
    DcStr cacheControl;
    uint8_t stream;                 /* a 101's: its socket's; HTTP_MSG_STREAM_SITE for the site's own */
} HttpMsgAnswer;

/* A path or query longer than HTTP_MSG_PATH_MAX is cut there: the http actor answers
   414 before it sends one. */
void HttpMsg_PutRequest(struct am_message *msg, const HttpMsgRequest *request);
DcStatus HttpMsg_GetRequest(struct am_message *msg, HttpMsgRequest *request);

void HttpMsg_PutAnswer(struct am_message *msg, const HttpMsgAnswer *answer);
DcStatus HttpMsg_GetAnswer(struct am_message *msg, HttpMsgAnswer *answer);

void HttpMsg_PutEventSlot(struct am_message *msg, uint32_t slot);
DcStatus HttpMsg_GetEventSlot(struct am_message *msg, uint32_t *slot);

/* A latest event of a stream other than the site's own is refused, DC_ERR_INVALID. */
void HttpMsg_PutEvent(struct am_message *msg, uint32_t slot, uint32_t length, uint8_t kind, uint8_t stream);
DcStatus HttpMsg_GetEvent(struct am_message *msg, uint32_t *slot, uint32_t *length, uint8_t *kind, uint8_t *stream);

#endif /* HTTP_MSG_H */
