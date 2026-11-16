/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rt.h"
#include "rt_ids.h"
#include "lifecycle.h"

DcStatus Lifecycle_ReadCommand(struct am_message *msg, uint16_t *tag)
{
    *tag = Rt_Api()->msg_get_u16(msg);

    if (msg->status != AM_MSG_STATUS_OK || msg->pos != msg->size)
        return DC_ERR_INVALID;

    return DC_OK;
}

DcStatus Lifecycle_Report(am_actor_id component, uint16_t tag, LifecycleState state)
{
    struct am_api_functions *am = Rt_Api();
    struct am_message *msg;

    msg = Rt_NewMessage(component, RT_ACTOR_SUPERVISOR, LIFECYCLE_M_STATE);

    if (!msg)
        return DC_ERR_NO_SPACE;

    am->msg_put_u16(msg, tag);
    am->msg_put_u8(msg, (unsigned char)state);
    return Rt_Send(msg);
}
