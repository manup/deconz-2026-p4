/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_actor.h"
#include "device.h"
#include "rest_lights.h"
#include "rest_lights_api.h"

RestCallResult RestLightsApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    RestLightsRoute path;

    RestLights_Route(call->route, call->method, &path);

    if (path.kind == REST_LIGHTS_NONE)
        return REST_CALL_NO_PATH;

    if (!path.isMethodKnown)
        return REST_CALL_NO_METHOD;

    if (path.kind == REST_LIGHTS_LIST)
    {
        answer->status = 200;
        RestLights_List(CoreActor_Model(), &answer->json);
        return REST_CALL_ANSWERED;
    }

    if (path.kind == REST_LIGHTS_STATE)
    {
        RestLights_SetState(call->write, CoreActor_Model(), CoreActor_Devices(), CoreActor_ActionSink(), path.id,
                            call->route, call->body, call->bodyLength, answer);
        return REST_CALL_ANSWERED;
    }

    /* legacy's getLightState: a light not known is "resource, /lights/<id>, not available" */
    if (!RestLights_Light(CoreActor_Model(), path.id, &answer->json))
    {
        RestApi_NotAvailableResource(answer, call->route);
        return REST_CALL_ANSWERED;
    }

    answer->status = 200;
    return REST_CALL_ANSWERED;
}
