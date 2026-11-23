/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/message_rw.h"
#include "http_msg.h"

static DcStatus httpMsgEnd(const struct am_message *msg)
{
    if (msg->status != AM_MSG_STATUS_OK || msg->pos != msg->size)
        return DC_ERR_INVALID;

    return DC_OK;
}

/* A text: an octet that says whether there is one, as the actor model reads no empty
   string back, then the string. */
static void httpMsgPutText(struct am_message *msg, DcStr text)
{
    if (text.length > HTTP_MSG_PATH_MAX)
        text.length = HTTP_MSG_PATH_MAX;

    AM_MessagePutU8(msg, (uint8_t)(text.length > 0));

    if (text.length > 0)
        AM_MessagePutString(msg, text.text, text.length);
}

static DcStr httpMsgGetText(struct am_message *msg)
{
    am_string text;

    if (AM_MessageGetU8(msg) == 0)
        return DC_STR("");

    text = AM_MessageGetString(msg);

    if (text.size > HTTP_MSG_PATH_MAX)
        return DcStr_Make(0, 0);

    return DcStr_Make((const char *)text.data, text.size);
}

void HttpMsg_PutRequest(struct am_message *msg, const HttpMsgRequest *request)
{
    AM_MessagePutU32(msg, request->tag);
    AM_MessagePutU8(msg, request->method);
    httpMsgPutText(msg, request->path);
    httpMsgPutText(msg, request->query);
    AM_MessagePutU32(msg, request->slot);
    AM_MessagePutU8(msg, (uint8_t)(request->isUpgrade != 0));
    AM_MessagePutU32(msg, request->bodyLength);
    AM_MessagePutU8(msg, (uint8_t)(request->isLocal != 0));
    httpMsgPutText(msg, request->host);
}

DcStatus HttpMsg_GetRequest(struct am_message *msg, HttpMsgRequest *request)
{
    request->tag = AM_MessageGetU32(msg);
    request->method = AM_MessageGetU8(msg);
    request->path = httpMsgGetText(msg);
    request->query = httpMsgGetText(msg);
    request->slot = AM_MessageGetU32(msg);
    request->isUpgrade = AM_MessageGetU8(msg) != 0;
    request->bodyLength = AM_MessageGetU32(msg);
    request->isLocal = AM_MessageGetU8(msg) != 0;
    request->host = httpMsgGetText(msg);
    return httpMsgEnd(msg);
}

void HttpMsg_PutAnswer(struct am_message *msg, const HttpMsgAnswer *answer)
{
    AM_MessagePutU32(msg, answer->tag);
    AM_MessagePutU32(msg, answer->slot);
    AM_MessagePutU16(msg, answer->status);
    AM_MessagePutU32(msg, answer->object);
    httpMsgPutText(msg, answer->contentType);
    httpMsgPutText(msg, answer->cacheControl);
    AM_MessagePutU8(msg, answer->stream);
}

DcStatus HttpMsg_GetAnswer(struct am_message *msg, HttpMsgAnswer *answer)
{
    answer->tag = AM_MessageGetU32(msg);
    answer->slot = AM_MessageGetU32(msg);
    answer->status = AM_MessageGetU16(msg);
    answer->object = AM_MessageGetU32(msg);
    answer->contentType = httpMsgGetText(msg);
    answer->cacheControl = httpMsgGetText(msg);
    answer->stream = AM_MessageGetU8(msg);
    return httpMsgEnd(msg);
}

void HttpMsg_PutEventReady(struct am_message *msg, uint32_t place)
{
    AM_MessagePutU32(msg, place);
}

DcStatus HttpMsg_GetEventReady(struct am_message *msg, uint32_t *place)
{
    *place = AM_MessageGetU32(msg);
    return httpMsgEnd(msg);
}

void HttpMsg_PutEvent(struct am_message *msg, uint32_t place, uint32_t object, uint8_t kind, uint8_t stream)
{
    AM_MessagePutU32(msg, place);
    AM_MessagePutU32(msg, object);
    AM_MessagePutU8(msg, kind);
    AM_MessagePutU8(msg, stream);
}

DcStatus HttpMsg_GetEvent(struct am_message *msg, uint32_t *place, uint32_t *object, uint8_t *kind, uint8_t *stream)
{
    *place = AM_MessageGetU32(msg);
    *object = AM_MessageGetU32(msg);
    *kind = AM_MessageGetU8(msg);
    *stream = AM_MessageGetU8(msg);

    if (*kind != HTTP_MSG_EVENT_QUEUED && *kind != HTTP_MSG_EVENT_LATEST)
        return DC_ERR_INVALID;

    if (*kind == HTTP_MSG_EVENT_LATEST && *stream != HTTP_MSG_STREAM_SITE)
        return DC_ERR_INVALID;

    return httpMsgEnd(msg);
}
