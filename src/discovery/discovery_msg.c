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
#include "dc_mem.h"
#include "discovery_msg.h"

static void discoveryMsgPutText(struct am_message *msg, DcStr text)
{
    AM_MessagePutU8(msg, (uint8_t)(text.length > 0));

    if (text.length > 0)
        AM_MessagePutString(msg, text.text, text.length);
}

/* the text into out, terminated, cut at cap - 1 */
static void discoveryMsgGetText(struct am_message *msg, char *out, uint32_t cap)
{
    am_string text;
    uint32_t length = 0;

    if (AM_MessageGetU8(msg) != 0)
    {
        text = AM_MessageGetString(msg);
        length = text.size;

        if (length > cap - 1)
            length = cap - 1;

        Dc_memcpy(out, text.data, length);
    }

    out[length] = '\0';
}

void DiscoveryMsg_PutIdentity(struct am_message *msg, const DiscoveryIdentity *identity)
{
    AM_MessagePutU64(msg, identity->bridgeId);
    discoveryMsgPutText(msg, DcStr_Bounded(identity->uuid, sizeof(identity->uuid)));
    discoveryMsgPutText(msg, DcStr_Bounded(identity->name, sizeof(identity->name)));
    AM_MessagePutU16(msg, identity->httpPort);
}

DcStatus DiscoveryMsg_GetIdentity(struct am_message *msg, DiscoveryIdentity *identity)
{
    identity->bridgeId = AM_MessageGetU64(msg);
    discoveryMsgGetText(msg, identity->uuid, sizeof(identity->uuid));
    discoveryMsgGetText(msg, identity->name, sizeof(identity->name));
    identity->httpPort = AM_MessageGetU16(msg);

    if (msg->status != AM_MSG_STATUS_OK || msg->pos != msg->size)
        return DC_ERR_INVALID;

    return DC_OK;
}
