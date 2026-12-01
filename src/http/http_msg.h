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

/* What the http actor and the actor that answers its requests say.
   Both are notifications: an answer may take longer than the service lets a request
   wait, and the http actor keeps its own deadline (a 504).

   A request lends its handler a body slot, memory of the http actor's own, its body at
   the slot's start; the handler gives the slot back with HTTP_M_ANSWER. From the request
   until the answer the slot is the handler's alone, after it the http actor's; the
   messages between them are what orders the two threads' writes and reads. The answer's
   body is an object the handler kept in the http actor's store (HttpActor_Store,
   http_store.h), of any length: its id goes with the answer, the http actor its one
   reader, who lets it go once it is sent or no longer can be.

   The WebSocket's events go the same way: while a socket is open, the http actor tells
   the handler it may send the next event, at a place of its own (HTTP_M_EVENT_READY),
   and the handler sends it, an object it kept in the store, back to that place
   (HTTP_M_EVENT); one at a time, the next told once the last is there. An event of
   HTTP_MSG_EVENT_QUEUED goes to every socket's queue, a reader each, and must arrive,
   in order; one of HTTP_MSG_EVENT_LATEST replaces the last of its kind, as a snapshot
   does, held at its place until no socket holds it, a socket that reads slowly
   skipping to the newest.

   A socket also has kinds, 0 when it opens: a text frame its client sends is passed to
   the handler (HTTP_M_SOCKET_TEXT), which names the kinds of event the socket takes from
   then on (HTTP_M_SOCKET_KINDS). An event that wants a kind goes only to sockets that
   take it, as a client's own choice of events; the handler is told which kinds any
   socket takes (HTTP_M_KINDS_WANTED), so it makes none of them while none does.

   A site's sockets are of streams: a handler that takes a handshake names the socket's
   in its 101, 0 the site's own, and an event goes to the sockets of the stream it names
   alone. So a handler keeps a socket a client asked for apart from the site's others,
   whose clients would not know its events; a latest event is of stream 0 only, as one
   replaces the last of the site's. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "dc_str.h"
#include "pl_net.h"

/* notify, http actor to handler: u32 tag, u8 method, string path, string query,
   u32 slot, u8 upgrade: 1 for a WebSocket handshake, which the handler takes with a
   101 or refuses with any other status; u32 body length, u8 local, string host, and the
   address its client reached: u8 family, u16 port, its 16 octets as two u64; u8 held: 1
   for a head whose body, of body length, is not read yet, which the handler takes with
   HTTP_MSG_TAKE and the file to write it to, or refuses with any other status; string
   body file: the file the body is in, of body length, its slot empty */
#define HTTP_M_REQUEST  AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)
/* notify, handler to http actor: u32 tag, u32 slot, u16 status, u32 object: the body's id
   in the store, HTTP_STORE_NONE for none, string Content-Type, string Cache-Control, u8
   stream: a 101's socket's; string file: HTTP_MSG_TAKE's to write the body to, or the
   file the body is sent from in place of an object; string etag, a file's, answered 304
   when the request names it; u32 file length */
#define HTTP_M_ANSWER   AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)
/* notify, http actor to handler: u32 place, the next event's */
#define HTTP_M_EVENT_READY AM_MESSAGE_ID_SPECIFIC_NOTIFY(3)
/* notify, handler to http actor: u32 place, u32 object: the event's id in the store, u8
   kind (HTTP_MSG_EVENT_*), u8 stream: the sockets it goes to, u8 wants: the bits of a
   socket's kinds it needs, 0 for every socket; HTTP_STORE_NONE gives the place back with
   none */
#define HTTP_M_EVENT    AM_MESSAGE_ID_SPECIFIC_NOTIFY(4)
/* notify, http actor to handler: u32 tag, the socket's as a request's, string text: a
   whole text frame its client sent, at most HTTP_CONN_TEXT_MAX octets */
#define HTTP_M_SOCKET_TEXT AM_MESSAGE_ID_SPECIFIC_NOTIFY(5)
/* notify, handler to http actor: u32 tag, u8 kinds: the kinds of event the socket takes */
#define HTTP_M_SOCKET_KINDS AM_MESSAGE_ID_SPECIFIC_NOTIFY(6)
/* notify, http actor to handler: u32 kinds: those any of the site's open sockets takes,
   sent whenever that changes, a socket closed among the reasons; a u32, as the actor
   model takes no message shorter than three octets */
#define HTTP_M_KINDS_WANTED AM_MESSAGE_ID_SPECIFIC_NOTIFY(7)

#define HTTP_MSG_EVENT_QUEUED 0
#define HTTP_MSG_EVENT_LATEST 1
#define HTTP_MSG_EVENT_DROPPABLE 2      /* queued below half its socket's queue, else dropped and counted; never closes a socket */

#define HTTP_MSG_STREAM_SITE 0          /* a site's own sockets' */

#define HTTP_MSG_TAKE 100               /* a held body taken: written to the answer's file, then asked again */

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
    PlAddress local;                /* the host's address its client reached; family 0: not known */
    int isHeld;                     /* its body, of bodyLength, not read: to take or refuse */
    DcStr bodyFile;                 /* the file its body is in, of bodyLength; empty: in the slot */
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
    DcStr file;                     /* HTTP_MSG_TAKE's to write; else sent in place of an object; empty: none */
    DcStr etag;                     /* a file's; empty: none */
    uint32_t fileLength;
} HttpMsgAnswer;

/* A path or query longer than HTTP_MSG_PATH_MAX is cut there: the http actor answers
   414 before it sends one. */
void HttpMsg_PutRequest(struct am_message *msg, const HttpMsgRequest *request);
DcStatus HttpMsg_GetRequest(struct am_message *msg, HttpMsgRequest *request);

void HttpMsg_PutAnswer(struct am_message *msg, const HttpMsgAnswer *answer);
DcStatus HttpMsg_GetAnswer(struct am_message *msg, HttpMsgAnswer *answer);

void HttpMsg_PutEventReady(struct am_message *msg, uint32_t place);
DcStatus HttpMsg_GetEventReady(struct am_message *msg, uint32_t *place);

/* A latest event of a stream other than the site's own, or one that wants a kind, is
   refused, DC_ERR_INVALID. */
void HttpMsg_PutEvent(struct am_message *msg, uint32_t place, uint32_t object, uint8_t kind, uint8_t stream,
                      uint8_t wants);
DcStatus HttpMsg_GetEvent(struct am_message *msg, uint32_t *place, uint32_t *object, uint8_t *kind, uint8_t *stream,
                          uint8_t *wants);

void HttpMsg_PutSocketText(struct am_message *msg, uint32_t tag, DcStr text);
DcStatus HttpMsg_GetSocketText(struct am_message *msg, uint32_t *tag, DcStr *text);

void HttpMsg_PutSocketKinds(struct am_message *msg, uint32_t tag, uint8_t kinds);
DcStatus HttpMsg_GetSocketKinds(struct am_message *msg, uint32_t *tag, uint8_t *kinds);

void HttpMsg_PutKindsWanted(struct am_message *msg, uint8_t kinds);
DcStatus HttpMsg_GetKindsWanted(struct am_message *msg, uint8_t *kinds);

#endif /* HTTP_MSG_H */
