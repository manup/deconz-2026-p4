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

static void httpMsgPutAddress(struct am_message *msg, const PlAddress *address)
{
    uint64_t high = 0;
    uint64_t low = 0;
    uint32_t i;

    for (i = 0; i < 8; i++)
    {
        high = high << 8 | address->octets[i];
        low = low << 8 | address->octets[8 + i];
    }

    AM_MessagePutU8(msg, address->family);
    AM_MessagePutU16(msg, address->port);
    AM_MessagePutU64(msg, high);
    AM_MessagePutU64(msg, low);
}

static void httpMsgGetAddress(struct am_message *msg, PlAddress *address)
{
    uint64_t high;
    uint64_t low;
    uint32_t i;

    address->family = AM_MessageGetU8(msg);
    address->port = AM_MessageGetU16(msg);
    high = AM_MessageGetU64(msg);
    low = AM_MessageGetU64(msg);

    for (i = 0; i < 8; i++)
    {
        address->octets[7 - i] = (uint8_t)(high >> (8 * i));
        address->octets[15 - i] = (uint8_t)(low >> (8 * i));
    }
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
    httpMsgPutAddress(msg, &request->local);
    AM_MessagePutU8(msg, (uint8_t)(request->isHeld != 0));
    httpMsgPutText(msg, request->bodyFile);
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
    httpMsgGetAddress(msg, &request->local);
    request->isHeld = AM_MessageGetU8(msg) != 0;
    request->bodyFile = httpMsgGetText(msg);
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
    httpMsgPutText(msg, answer->file);
    httpMsgPutText(msg, answer->etag);
    AM_MessagePutU32(msg, answer->fileLength);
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
    answer->file = httpMsgGetText(msg);
    answer->etag = httpMsgGetText(msg);
    answer->fileLength = AM_MessageGetU32(msg);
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

void HttpMsg_PutEvent(struct am_message *msg, uint32_t place, uint32_t object, uint8_t kind, uint8_t stream,
                      uint8_t wants)
{
    AM_MessagePutU32(msg, place);
    AM_MessagePutU32(msg, object);
    AM_MessagePutU8(msg, kind);
    AM_MessagePutU8(msg, stream);
    AM_MessagePutU8(msg, wants);
}

DcStatus HttpMsg_GetEvent(struct am_message *msg, uint32_t *place, uint32_t *object, uint8_t *kind, uint8_t *stream,
                          uint8_t *wants)
{
    *place = AM_MessageGetU32(msg);
    *object = AM_MessageGetU32(msg);
    *kind = AM_MessageGetU8(msg);
    *stream = AM_MessageGetU8(msg);
    *wants = AM_MessageGetU8(msg);

    if (*kind != HTTP_MSG_EVENT_QUEUED && *kind != HTTP_MSG_EVENT_LATEST && *kind != HTTP_MSG_EVENT_DROPPABLE)
        return DC_ERR_INVALID;

    /* a latest event replaces the site's last of all its own sockets' */
    if (*kind == HTTP_MSG_EVENT_LATEST && (*stream != HTTP_MSG_STREAM_SITE || *wants != 0))
        return DC_ERR_INVALID;

    return httpMsgEnd(msg);
}

void HttpMsg_PutSocketText(struct am_message *msg, uint32_t tag, DcStr text)
{
    AM_MessagePutU32(msg, tag);
    httpMsgPutText(msg, text);
}

DcStatus HttpMsg_GetSocketText(struct am_message *msg, uint32_t *tag, DcStr *text)
{
    *tag = AM_MessageGetU32(msg);
    *text = httpMsgGetText(msg);
    return httpMsgEnd(msg);
}

void HttpMsg_PutSocketKinds(struct am_message *msg, uint32_t tag, uint8_t kinds)
{
    AM_MessagePutU32(msg, tag);
    AM_MessagePutU8(msg, kinds);
}

DcStatus HttpMsg_GetSocketKinds(struct am_message *msg, uint32_t *tag, uint8_t *kinds)
{
    *tag = AM_MessageGetU32(msg);
    *kinds = AM_MessageGetU8(msg);
    return httpMsgEnd(msg);
}

void HttpMsg_PutKindsWanted(struct am_message *msg, uint8_t kinds)
{
    AM_MessagePutU32(msg, kinds);
}

DcStatus HttpMsg_GetKindsWanted(struct am_message *msg, uint8_t *kinds)
{
    uint32_t value = AM_MessageGetU32(msg);

    if (value > 0xff)
        return DC_ERR_INVALID;

    *kinds = (uint8_t)value;
    return httpMsgEnd(msg);
}
