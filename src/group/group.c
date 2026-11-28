/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "zcl_spec.h"
#include "group.h"

/* the Groups cluster's commands, client to server and back */
#define GROUP_CMD_ADD 0x00
#define GROUP_CMD_GET_MEMBERSHIP 0x02
#define GROUP_CMD_REMOVE 0x03

 /* the Scenes cluster's commands */
#define GROUP_SCENE_ADD 0x00
#define GROUP_SCENE_REMOVE 0x02
#define GROUP_SCENE_STORE 0x04
#define GROUP_SCENE_RECALL 0x05
#define GROUP_SCENE_ENHANCED_ADD 0x40

#define GROUP_HELD_MAX 255                  /* a membership answer's count, one octet */

void Group_Init(Group *group, Model *model, const GroupSink *sink)
{
    Dc_memset(group, 0, sizeof(*group));
    group->model = model;
    group->sink = *sink;
}

static ModelRestId *groupLight(Group *group, uint16_t lightId)
{
    uint32_t i;

    for (i = 0; lightId != 0 && i < group->model->lights.count; i++)
    {
        if (group->model->lights.entries[i].id == lightId)
            return &group->model->lights.entries[i];
    }

    return 0;
}

/* the light of a device's endpoint */
static ModelRestId *groupLightAt(Group *group, uint64_t ieee, uint8_t endpoint)
{
    uint32_t i;

    for (i = 0; i < group->model->lights.count; i++)
    {
        if (group->model->lights.entries[i].ieee == ieee && group->model->lights.entries[i].endpoint == endpoint)
            return &group->model->lights.entries[i];
    }

    return 0;
}

/* address listed by the light, told; 0 when it lists as many as it may */
static int groupList(Group *group, ModelRestId *light, uint16_t address)
{
    if (ModelRestId_HasGroup(light, address))
        return 1;

    if (light->groupCount == MODEL_REST_GROUPS_MAX)
        return 0;

    light->groups[light->groupCount++] = address;
    light->isGroupsChanged = 1;

    if (group->sink.lightChanged)
        group->sink.lightChanged(group->sink.context, light->id);

    return 1;
}

static int groupUnlist(Group *group, ModelRestId *light, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < light->groupCount; i++)
    {
        if (light->groups[i] != address)
            continue;

        light->groupCount--;
        Dc_memmove(&light->groups[i], &light->groups[i + 1], (light->groupCount - i) * sizeof(light->groups[0]));
        light->isGroupsChanged = 1;

        if (group->sink.lightChanged)
            group->sink.lightChanged(group->sink.context, light->id);

        return 1;
    }

    return 0;
}

static GroupOp *groupFind(Group *group, uint8_t kind, uint16_t lightId, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        if (group->ops[i].kind == kind && group->ops[i].lightId == lightId && group->ops[i].address == address)
            return &group->ops[i];
    }

    return 0;
}

static GroupOp *groupFindScene(Group *group, uint16_t lightId, uint16_t address, uint8_t scene)
{
    uint32_t i;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        if (group->ops[i].kind == GROUP_OP_REMOVE_SCENE && group->ops[i].lightId == lightId &&
            group->ops[i].address == address && group->ops[i].scene == scene)
            return &group->ops[i];
    }

    return 0;
}

/* a Remove Scene queued, once a light and a scene */
static void groupQueueScene(Group *group, uint16_t lightId, uint16_t address, uint8_t scene)
{
    GroupOp *free = groupFind(group, 0, 0, 0);

    if (groupFindScene(group, lightId, address, scene))
        return;

    if (!free)
    {
        group->stats.full++;
        return;
    }

    free->kind = GROUP_OP_REMOVE_SCENE;
    free->lightId = lightId;
    free->address = address;
    free->scene = scene;
}

/* A command queued, the other of the same light and group taken back: the later stands. */
static void groupQueue(Group *group, uint8_t kind, uint16_t lightId, uint16_t address)
{
    GroupOp *other = 0;
    uint32_t i;

    if (kind == GROUP_OP_ADD)
        other = groupFind(group, GROUP_OP_REMOVE, lightId, address);
    else if (kind == GROUP_OP_REMOVE)
        other = groupFind(group, GROUP_OP_ADD, lightId, address);

    if (other)
        Dc_memset(other, 0, sizeof(*other));

    if (groupFind(group, kind, lightId, address))
        return;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        if (group->ops[i].kind == 0)
        {
            group->ops[i].kind = kind;
            group->ops[i].lightId = lightId;
            group->ops[i].address = address;
            return;
        }
    }

    group->stats.full++;
}

static GroupRemoved *groupRemoved(Group *group, uint16_t lightId, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < GROUP_REMOVED_MAX; i++)
    {
        if (group->removed[i].lightId == lightId && group->removed[i].address == address)
            return &group->removed[i];
    }

    return 0;
}

/* a client's removal kept until the light is seen not to hold the group */
static void groupRemember(Group *group, uint16_t lightId, uint16_t address)
{
    GroupRemoved *free = groupRemoved(group, 0, 0);

    if (groupRemoved(group, lightId, address))
        return;

    if (!free)
    {
        group->stats.full++;
        return;
    }

    free->lightId = lightId;
    free->address = address;
}

static void groupForget(Group *group, uint16_t lightId, uint16_t address)
{
    GroupRemoved *removed = groupRemoved(group, lightId, address);

    if (removed)
        Dc_memset(removed, 0, sizeof(*removed));
}

int Group_AddLight(Group *group, uint16_t lightId, uint16_t address)
{
    ModelRestId *light = groupLight(group, lightId);

    if (!light || !groupList(group, light, address))
        return 0;

    groupForget(group, lightId, address);
    groupQueue(group, GROUP_OP_ADD, lightId, address);
    return 1;
}

int Group_RemoveLight(Group *group, uint16_t lightId, uint16_t address)
{
    ModelRestId *light = groupLight(group, lightId);
    uint32_t i;
    uint32_t j;

    if (!light || !groupUnlist(group, light, address))
        return 0;

    /* it leaves the group's scenes, as legacy's deleteLightFromScenes; its Remove Group removes
       them on the light */
    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        ModelScene *scene = &group->model->scenes.scenes[i];

        if (scene->group != address || scene->isDeleted)
            continue;

        for (j = 0; j < scene->lightCount && scene->lights[j].lightId != lightId; j++)
        {
        }

        if (j < scene->lightCount)
            scene->isSaveDue = 1;
    }

    (void)ModelScenes_RemoveLight(&group->model->scenes, address, lightId);

    groupRemember(group, lightId, address);
    groupQueue(group, GROUP_OP_REMOVE, lightId, address);
    return 1;
}

int Group_State(const Model *model, uint16_t address, int *anyOn, int *allOn)
{
    const ModelRestId *light;
    const ModelDevice *device;
    const ModelItem *on;
    const ModelItem *reachable;
    uint32_t resource = 0;
    uint32_t onCount = 0;
    uint32_t reachableCount = 0;
    uint32_t i;

    *anyOn = 0;
    *allOn = 0;

    if (!ModelGroups_Of(&model->groups, address))
        return 0;

    for (i = 0; i < model->lights.count; i++)
    {
        light = &model->lights.entries[i];
        device = 0;

        if (ModelRestId_HasGroup(light, address))
            device = Model_ByRestId(model, 1, light->id, &resource);

        if (!device)
            continue;

        on = Model_Value(model, Model_ItemOf(model, device, resource, "state/on"));
        reachable = Model_Value(model, Model_ItemOf(model, device, resource, "state/reachable"));

        if (on && on->isSet && reachable && reachable->isSet && reachable->number != 0)
        {
            reachableCount++;
            onCount += on->number != 0;
        }
    }

    *anyOn = onCount > 0;
    *allOn = reachableCount > 0 && onCount == reachableCount;
    return 1;
}

void Group_ReadBack(Group *group, uint16_t address, uint32_t delayMs, uint32_t nowMs)
{
    GroupOp *op;
    uint32_t i;

    for (i = 0; i < group->model->lights.count; i++)
    {
        if (!ModelRestId_HasGroup(&group->model->lights.entries[i], address))
            continue;

        groupQueue(group, GROUP_OP_READ_BACK, group->model->lights.entries[i].id, 0);
        op = groupFind(group, GROUP_OP_READ_BACK, group->model->lights.entries[i].id, 0);

        /* a later action's read back is due after its own transition */
        if (op)
        {
            op->isSent = 1;
            op->sentAtMs = (nowMs + delayMs) | 1u;
        }
    }
}

void Group_RemoveGroup(Group *group, uint16_t address)
{
    uint32_t i;

    /* its scenes gone with it, their rows deleted with its row */
    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        if (group->model->scenes.scenes[i].group == address)
            Dc_memset(&group->model->scenes.scenes[i], 0, sizeof(group->model->scenes.scenes[i]));
    }

    for (i = 0; i < group->model->lights.count; i++)
    {
        if (ModelRestId_HasGroup(&group->model->lights.entries[i], address))
            (void)Group_RemoveLight(group, group->model->lights.entries[i].id, address);
    }
}

/* A group the behaviour keeps on lights: not the All group, kept off until it is built
   (docs/internal/groups-plan.md). */
static int groupIsKept(const Group *group, uint16_t address)
{
    return address != 0 && (address != group->model->groups.allAddress || group->model->groups.isAllKept);
}

/* With the All group kept, a light that does not list it added, as legacy adds each light. */
static void groupKeepAll(Group *group)
{
    uint16_t all = group->model->groups.allAddress;
    uint32_t i;

    if (!group->model->groups.isAllKept || all == 0 || !ModelGroups_ByAddress(&group->model->groups, all))
        return;

    for (i = 0; i < group->model->lights.count; i++)
    {
        if (!ModelRestId_HasGroup(&group->model->lights.entries[i], all))
            (void)Group_AddLight(group, group->model->lights.entries[i].id, all);
    }
}

/* A group to add again to a light that lost it: one there is, not deleted. */
static int groupIsLive(Group *group, uint16_t address)
{
    const ModelGroup *found = ModelGroups_ByAddress(&group->model->groups, address);

    return groupIsKept(group, address) && found && !found->isDeleted;
}

/* A group a light has, which no row holds, made as legacy's foundGroup makes it. */
static void groupFound(Group *group, uint16_t address)
{
    ModelGroup made;
    char name[16];
    U_SStream ss;
    uint32_t i;

    for (i = 0; i < group->model->groups.count; i++)
    {
        if (group->model->groups.groups[i].address == address)
            return;
    }

    Dc_memset(&made, 0, sizeof(made));
    made.address = address;
    U_sstream_init(&ss, name, sizeof(name));
    U_sstream_put_str(&ss, "Group ");
    U_sstream_put_ulonglong(&ss, address);
    (void)DC_TEXT_SET(made.name, DcStr_Make(name, U_sstream_pos(&ss)));
    (void)DC_TEXT_SET(made.type, DC_STR("LightGroup"));

    if (ModelGroups_Add(&group->model->groups, &made) && group->sink.groupMade)
        group->sink.groupMade(group->sink.context, address);
}

/* A Get Group Membership Response: what the light has learnt, what it lost added again. */
static void groupMembership(Group *group, ModelRestId *light, const uint8_t *payload, uint32_t length)
{
    uint16_t held[GROUP_HELD_MAX];
    const ModelGroup *row;
    uint32_t heldCount = 0;
    uint32_t count;
    uint32_t i;
    uint32_t j;
    uint16_t address;
    int isHeld;

    if (length < 2)
        return;

    count = payload[1];

    for (i = 0; i < count && 2 + 2 * i + 1 < length; i++)
    {
        address = (uint16_t)(payload[2 + 2 * i] | payload[3 + 2 * i] << 8);

        if (heldCount < GROUP_HELD_MAX)
            held[heldCount++] = address;

        if (!groupIsKept(group, address) || ModelRestId_HasGroup(light, address))
            continue;

        /* removed by a client, or deleted: removed again, not learnt */
        row = ModelGroups_ByAddress(&group->model->groups, address);

        if (groupRemoved(group, light->id, address) || (row && row->isDeleted))
        {
            groupQueue(group, GROUP_OP_REMOVE, light->id, address);
            continue;
        }

        groupFound(group, address);

        if (groupList(group, light, address))
            group->stats.learnt++;
    }

    /* a removal the light is seen done */
    for (i = 0; i < GROUP_REMOVED_MAX; i++)
    {
        if (group->removed[i].lightId != light->id)
            continue;

        isHeld = 0;

        for (j = 0; j < heldCount; j++)
            isHeld = isHeld || held[j] == group->removed[i].address;

        if (!isHeld)
            Dc_memset(&group->removed[i], 0, sizeof(group->removed[i]));
    }

    /* a group it lists that the light does not hold: added again, as legacy re-adds it */
    for (i = 0; i < light->groupCount; i++)
    {
        isHeld = 0;

        for (j = 0; j < heldCount; j++)
            isHeld = isHeld || held[j] == light->groups[i];

        if (!isHeld && groupIsLive(group, light->groups[i]) &&
            !groupFind(group, GROUP_OP_ADD, light->id, light->groups[i]))
            groupQueue(group, GROUP_OP_ADD, light->id, light->groups[i]);
    }
}

/* A Default Response to the command a light was sent: SUCCESS done; another status refused,
   the command not sent again (a light that has no Get Group Membership, say). */
static void groupDefaultResponse(Group *group, const ModelRestId *light, uint16_t cluster, const uint8_t *payload,
                                 uint32_t length)
{
    uint8_t kind = GROUP_OP_READ;
    uint32_t i;

    if (length < 2)
        return;

    if (cluster == ZCL_CLUSTER_SCENES && payload[0] != GROUP_SCENE_REMOVE)
        return;

    if (cluster == ZCL_CLUSTER_SCENES)
        kind = GROUP_OP_REMOVE_SCENE;
    else if (payload[0] == GROUP_CMD_ADD)
        kind = GROUP_OP_ADD;
    else if (payload[0] == GROUP_CMD_REMOVE)
        kind = GROUP_OP_REMOVE;
    else if (payload[0] != GROUP_CMD_GET_MEMBERSHIP)
        return;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        if (group->ops[i].kind != kind || group->ops[i].lightId != light->id || !group->ops[i].isSent)
            continue;

        if (payload[1] == ZCL_STATUS_SUCCESS)
            group->stats.done++;
        else
            group->stats.refused++;

        Dc_memset(&group->ops[i], 0, sizeof(group->ops[i]));
        return;
    }
}

ZclCodecTaken Group_OnIndication(Group *group, const NetDataIndication *indication, ZclCodecTaken taken)
{
    ZclCodecHeader header;
    const uint8_t *payload;
    ModelDevice *device;
    ModelRestId *light;
    GroupOp *op;
    uint32_t length;
    uint16_t address;
    uint8_t status;

    /* its sender by its network address, which the stack gives in either address mode, as the
       device layer finds it */
    if ((indication->clusterId != ZCL_CLUSTER_GROUPS && indication->clusterId != ZCL_CLUSTER_SCENES) ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        (header.frameControl & ZCL_FC_SERVER_TO_CLIENT) == 0)
        return taken;

    device = Model_ByAddress(group->model, indication->srcAddress);
    light = 0;

    if (device)
        light = groupLightAt(group, device->ieee, indication->srcEndpoint);

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    /* a Default Response: what it says applied, left to zcl_server as the core had it */
    if ((header.frameControl & ZCL_FC_FRAME_TYPE_MASK) != ZCL_FC_CLUSTER_SPECIFIC)
    {
        if (light && header.command == ZCL_CMD_DEFAULT_RESPONSE)
            groupDefaultResponse(group, light, indication->clusterId, payload, length);

        return taken;
    }

    /* a Scenes cluster's answer: a Remove Scene Response done, any other taken */
    if (indication->clusterId == ZCL_CLUSTER_SCENES)
    {
        if (light && header.command == GROUP_SCENE_REMOVE && length >= 4 &&
            (payload[0] == ZCL_STATUS_SUCCESS || payload[0] == ZCL_STATUS_NOT_FOUND))
        {
            op = groupFindScene(group, light->id, (uint16_t)(payload[1] | payload[2] << 8), payload[3]);

            if (op)
            {
                Dc_memset(op, 0, sizeof(*op));
                group->stats.done++;
            }
        }

        return ZCL_CODEC_TAKEN;
    }

    if (!light)
        return ZCL_CODEC_TAKEN;

    if (header.command == GROUP_CMD_GET_MEMBERSHIP)
    {
        groupMembership(group, light, payload, length);
        op = groupFind(group, GROUP_OP_READ, light->id, 0);

        if (op)
        {
            Dc_memset(op, 0, sizeof(*op));
            group->stats.done++;
        }

        return ZCL_CODEC_TAKEN;
    }

    if (length < 3 || (header.command != GROUP_CMD_ADD && header.command != GROUP_CMD_REMOVE))
        return ZCL_CODEC_TAKEN;

    status = payload[0];
    address = (uint16_t)(payload[1] | payload[2] << 8);

    if (header.command == GROUP_CMD_ADD)
    {
        op = groupFind(group, GROUP_OP_ADD, light->id, address);

        /* no room in the light's table: it does not list it after all */
        if (op && status == ZCL_STATUS_INSUFFICIENT_SPACE)
        {
            (void)groupUnlist(group, light, address);
            group->stats.refused++;
        }
        else if (op && status != ZCL_STATUS_SUCCESS && status != ZCL_STATUS_DUPLICATE_EXISTS)
        {
            return ZCL_CODEC_TAKEN;
        }
    }
    else
    {
        op = groupFind(group, GROUP_OP_REMOVE, light->id, address);

        if (op && status != ZCL_STATUS_SUCCESS && status != ZCL_STATUS_NOT_FOUND)
            return ZCL_CODEC_TAKEN;

        if (status == ZCL_STATUS_SUCCESS || status == ZCL_STATUS_NOT_FOUND)
            groupForget(group, light->id, address);
    }

    if (op)
    {
        Dc_memset(op, 0, sizeof(*op));
        group->stats.done++;
    }

    return ZCL_CODEC_TAKEN;
}

/* The command's frame to the light, its group, as legacy's addTaskAddToGroup and its others
   make it: Add Group with no name, Remove Group, Get Group Membership of every group. */
static int groupSend(Group *group, const GroupOp *op, const ModelRestId *light, const ModelDevice *device)
{
    NetDataRequest request;
    uint8_t payload[3];
    uint32_t length = 0;
    uint8_t command = GROUP_CMD_GET_MEMBERSHIP;
    uint8_t sequence = 0;

    if (op->kind == GROUP_OP_ADD || op->kind == GROUP_OP_REMOVE)
    {
        payload[length++] = (uint8_t)op->address;
        payload[length++] = (uint8_t)(op->address >> 8);
        command = GROUP_CMD_REMOVE;
    }

    if (op->kind == GROUP_OP_ADD)
    {
        payload[length++] = 0;              /* its name, none */
        command = GROUP_CMD_ADD;
    }

    if (op->kind == GROUP_OP_READ)
        payload[length++] = 0;              /* no list: every group */

    /* legacy's addTaskRemoveScene: the group and the scene */
    if (op->kind == GROUP_OP_REMOVE_SCENE)
    {
        payload[length++] = (uint8_t)op->address;
        payload[length++] = (uint8_t)(op->address >> 8);
        payload[length++] = op->scene;
        command = GROUP_SCENE_REMOVE;
    }

    if (group->sink.nextSequence)
        sequence = group->sink.nextSequence(group->sink.context);

    Dc_memset(&request, 0, sizeof(request));
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.dstEndpoint = light->endpoint;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = ZCL_PROFILE_HA;
    request.clusterId = ZCL_CLUSTER_GROUPS;
    request.txOptions = NET_TX_OPTION_ACK;

    if (op->kind == GROUP_OP_REMOVE_SCENE)
        request.clusterId = ZCL_CLUSTER_SCENES;

    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC, 0, sequence, command, payload, length,
                                                    request.asdu, NET_ASDU_MAX);
    return request.asduLength > 0 && group->sink.send &&
           group->sink.send(group->sink.context, device, &request) == DC_OK;
}

/* A membership read queued for one light due: heard lately, not read for a while. */
static void groupReadDue(Group *group, uint32_t nowMs)
{
    const ModelRestId *light;
    const ModelDevice *device;
    uint32_t i;

    for (i = 0; i < group->model->lights.count; i++)
    {
        light = &group->model->lights.entries[i];
        device = Model_ByIeee(group->model, light->ieee);

        if (!device || !device->isHeard || device->isUnreachable || light->id >= MODEL_REST_ID_LIMIT ||
            nowMs - device->heardMs > GROUP_READ_HEARD_MS ||
            (group->readAtMs[light->id] != 0 && nowMs - group->readAtMs[light->id] < GROUP_READ_EVERY_MS))
            continue;

        group->readAtMs[light->id] = nowMs | 1u;
        groupQueue(group, GROUP_OP_READ, light->id, 0);
        return;
    }
}

void Group_Turn(Group *group, uint32_t nowMs)
{
    const ModelRestId *light;
    const ModelDevice *device;
    GroupOp *op;
    uint32_t i;

    if (group->hasSent && nowMs - group->lastSentMs < GROUP_PACE_MS)
        return;

    groupKeepAll(group);
    groupReadDue(group, nowMs);

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        op = &group->ops[i];

        if (op->kind == GROUP_OP_READ_BACK)
        {
            if ((int32_t)(nowMs - op->sentAtMs) < 0)
                continue;

            light = groupLight(group, op->lightId);
            device = 0;

            if (light)
                device = Model_ByIeee(group->model, light->ieee);

            if (device && device->isUnreachable)
                continue;

            if (device && group->sink.readBack)
                group->sink.readBack(group->sink.context, op->lightId);

            Dc_memset(op, 0, sizeof(*op));

            if (!device)
                continue;

            group->lastSentMs = nowMs;
            group->hasSent = 1;
            return;
        }

        if (op->kind == 0 || (op->isSent && nowMs - op->sentAtMs < GROUP_RETRY_MS))
            continue;

        if (op->tries >= GROUP_TRIES_MAX)
        {
            Dc_memset(op, 0, sizeof(*op));
            group->stats.givenUp++;
            continue;
        }

        light = groupLight(group, op->lightId);
        device = 0;

        if (light)
            device = Model_ByIeee(group->model, light->ieee);

        /* a light gone is given up; one not reachable left until it is */
        if (!light || !device)
        {
            Dc_memset(op, 0, sizeof(*op));
            continue;
        }

        if (device->isUnreachable)
            continue;

        op->tries++;
        op->isSent = 1;
        op->sentAtMs = nowMs;
        group->lastSentMs = nowMs;
        group->hasSent = 1;

        if (groupSend(group, op, light, device))
            group->stats.sent++;

        return;
    }
}

/* an op Group_Turn would send: its light known and reachable */
static int groupIsSendable(const Group *group, const GroupOp *op)
{
    const ModelDevice *device;
    uint32_t i;

    for (i = 0; i < group->model->lights.count; i++)
    {
        if (group->model->lights.entries[i].id != op->lightId)
            continue;

        device = Model_DeviceOf(group->model, group->model->lights.entries[i].ieee);
        return !device || !device->isUnreachable;
    }

    return 1;                               /* a light gone: Group_Turn gives it up */
}

int Group_NextDeadline(const Group *group, uint32_t nowMs, uint32_t *atMs)
{
    uint32_t pace = nowMs;
    uint32_t at;
    uint32_t i;
    int has = 0;

    if (group->hasSent && nowMs - group->lastSentMs < GROUP_PACE_MS)
        pace = group->lastSentMs + GROUP_PACE_MS;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        /* a light not reachable is left out: its frames wake the core when it is heard again */
        if (group->ops[i].kind == 0 || !groupIsSendable(group, &group->ops[i]))
            continue;

        at = pace;

        if (group->ops[i].kind == GROUP_OP_READ_BACK && (int32_t)(group->ops[i].sentAtMs - pace) > 0)
            at = group->ops[i].sentAtMs;
        else if (group->ops[i].kind != GROUP_OP_READ_BACK && group->ops[i].isSent &&
                 (int32_t)(group->ops[i].sentAtMs + GROUP_RETRY_MS - pace) > 0)
            at = group->ops[i].sentAtMs + GROUP_RETRY_MS;

        if (!has || (int32_t)(at - *atMs) < 0)
            *atMs = at;

        has = 1;
    }

    return has;
}

static int64_t groupItem(const Group *group, const ModelDevice *device, uint32_t resource, const char *name,
                         int *isSet)
{
    const ModelItem *item = Model_ItemOf(group->model, device, resource, name);

    *isSet = item && item->isSet;

    if (!*isSet)
        return 0;

    return item->number;
}

/* a light reachable: its device known and not unreachable, its state/reachable not false */
static int groupIsReachable(const Group *group, const ModelDevice *device, uint32_t resource)
{
    int isSet;
    int64_t reachable = groupItem(group, device, resource, "state/reachable", &isSet);

    return !device->isUnreachable && (!isSet || reachable != 0);
}

/* Each reachable member's state taken into the scene, as legacy's createScene and storeScene
   take it; a member not reachable keeps what the scene had of it. */
static void groupSceneTake(Group *group, ModelScene *scene)
{
    const ModelRestId *light;
    const ModelDevice *device;
    const ModelItem *colormode;
    ModelSceneLight *state;
    uint32_t resource = 0;
    uint32_t i;
    int64_t value;
    int isSet;

    for (i = 0; i < group->model->lights.count; i++)
    {
        light = &group->model->lights.entries[i];
        device = 0;

        if (ModelRestId_HasGroup(light, scene->group))
            device = Model_ByRestId(group->model, 1, light->id, &resource);

        if (!device || !groupIsReachable(group, device, resource))
            continue;

        state = ModelScene_Light(scene, light->id);

        if (!state)
            continue;

        state->tt = scene->tt;
        state->on = (uint8_t)(groupItem(group, device, resource, "state/on", &isSet) != 0);
        value = groupItem(group, device, resource, "state/bri", &isSet);

        /* legacy's qMin(bri, 254) */
        if (value > 254)
            value = 254;

        state->bri = (uint8_t)value;
        colormode = Model_ItemOf(group->model, device, resource, "state/colormode");
        Dc_memcpy(state->colormode, "none", 5);

        if (!colormode || !colormode->isSet || DC_TEXT_GET(colormode->text).length >= sizeof(state->colormode))
            continue;

        Dc_memcpy(state->colormode, DC_TEXT_GET(colormode->text).text, DC_TEXT_GET(colormode->text).length);
        state->colormode[DC_TEXT_GET(colormode->text).length] = '\0';

        if (Dc_streq(state->colormode, "xy") || Dc_streq(state->colormode, "hs"))
        {
            state->x = (uint16_t)groupItem(group, device, resource, "state/x", &isSet);
            state->y = (uint16_t)groupItem(group, device, resource, "state/y", &isSet);
            state->ehue = (uint16_t)groupItem(group, device, resource, "state/hue", &isSet);
            state->sat = (uint8_t)groupItem(group, device, resource, "state/sat", &isSet);
        }
        else if (Dc_streq(state->colormode, "ct"))
        {
            state->ct = (uint16_t)groupItem(group, device, resource, "state/ct", &isSet);
        }
    }
}

/* A Scenes cluster command groupcast to the group of address, by a member's device; 1 when
   the network took it. */
static int groupSceneCast(Group *group, uint16_t address, uint8_t command, const uint8_t *payload, uint32_t length)
{
    const ModelDevice *device = 0;
    NetDataRequest request;
    uint32_t i;
    uint8_t sequence = 0;

    /* a member's device, for the request's tag alone */
    for (i = 0; !device && i < group->model->lights.count; i++)
    {
        if (ModelRestId_HasGroup(&group->model->lights.entries[i], address))
            device = Model_ByIeee(group->model, group->model->lights.entries[i].ieee);
    }

    if (!device || !group->sink.send)
        return 0;

    if (group->sink.nextSequence)
        sequence = group->sink.nextSequence(group->sink.context);

    Dc_memset(&request, 0, sizeof(request));
    request.dstAddrMode = NET_ADDR_MODE_GROUP;
    request.dstAddress = address;
    request.dstEndpoint = 0xff;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = ZCL_PROFILE_HA;
    request.clusterId = ZCL_CLUSTER_SCENES;
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_DISABLE_DEFAULT_RESPONSE, 0, sequence,
                                                    command, payload, length, request.asdu, NET_ASDU_MAX);

    if (request.asduLength == 0 || group->sink.send(group->sink.context, device, &request) != DC_OK)
        return 0;

    group->stats.sent++;
    return 1;
}

/* legacy's storeScene: an empty Add Scene for its transition time, in seconds from 1 s (Add
   Scene), else in tenths (Enhanced Add Scene), then Store Scene */
static int groupSceneSend(Group *group, const ModelScene *scene)
{
    uint8_t payload[6];
    uint16_t tt = scene->tt;
    uint8_t command = GROUP_SCENE_ENHANCED_ADD;

    if (tt >= 10)
    {
        command = GROUP_SCENE_ADD;
        tt = (uint16_t)(tt / 10);
    }

    payload[0] = (uint8_t)scene->group;
    payload[1] = (uint8_t)(scene->group >> 8);
    payload[2] = scene->id;
    payload[3] = (uint8_t)tt;
    payload[4] = (uint8_t)(tt >> 8);
    payload[5] = 0;                         /* no name */

    return groupSceneCast(group, scene->group, command, payload, sizeof(payload)) &&
           groupSceneCast(group, scene->group, GROUP_SCENE_STORE, payload, 3);
}

uint8_t Group_SceneMake(Group *group, uint16_t address, uint8_t id, DcStr name, uint32_t nowMs)
{
    char text[16];
    ModelScene *scene;
    U_SStream ss;

    (void)nowMs;

    if (id == 0)
        id = ModelScenes_FreeId(&group->model->scenes, address);

    if (id == 0)
        return 0;

    scene = ModelScenes_Add(&group->model->scenes, address, id);

    if (!scene)
        return 0;

    /* legacy's tr("Scene %1") */
    if (name.length == 0)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_str(&ss, "Scene ");
        U_sstream_put_ulonglong(&ss, id);
        name = DcStr_Make(text, U_sstream_pos(&ss));
    }

    (void)DC_TEXT_SET(scene->name, name);
    groupSceneTake(group, scene);
    scene->isSaveDue = 1;

    if (!groupSceneSend(group, scene))
    {
        Dc_memset(scene, 0, sizeof(*scene));
        return 0;
    }

    return id;
}

int Group_SceneStore(Group *group, uint16_t address, uint8_t id, int hasTt, uint16_t tt, uint32_t nowMs)
{
    ModelScene *scene = ModelScenes_Find(&group->model->scenes, address, id);
    uint32_t i;

    (void)nowMs;

    if (!scene || scene->isDeleted)
        return 0;

    if (hasTt)
        scene->tt = tt;

    groupSceneTake(group, scene);

    /* legacy's: every light's transition time the scene's */
    for (i = 0; i < scene->lightCount; i++)
        scene->lights[i].tt = scene->tt;

    scene->isSaveDue = 1;
    return groupSceneSend(group, scene);
}

int Group_SceneRecall(Group *group, uint16_t address, uint8_t id, uint32_t nowMs)
{
    const ModelScene *scene = ModelScenes_FindConst(&group->model->scenes, address, id);
    ModelGroup *row = ModelGroups_ByAddress(&group->model->groups, address);
    uint8_t payload[3];

    if (!scene || scene->isDeleted || !row)
        return 0;

    payload[0] = (uint8_t)address;
    payload[1] = (uint8_t)(address >> 8);
    payload[2] = id;

    if (!groupSceneCast(group, address, GROUP_SCENE_RECALL, payload, sizeof(payload)))
        return 0;

    row->action.hasScene = 1;
    row->action.scene = id;
    Group_ReadBack(group, address, (uint32_t)scene->tt * 100u + 1000u, nowMs);
    return 1;
}

int Group_SceneDelete(Group *group, uint16_t address, uint8_t id)
{
    ModelScene *scene = ModelScenes_Find(&group->model->scenes, address, id);
    uint32_t i;

    if (!scene || scene->isDeleted)
        return 0;

    scene->isDeleted = 1;
    scene->isSaveDue = 1;

    /* legacy's removeScene: queued to every member, reachable or not */
    for (i = 0; i < group->model->lights.count; i++)
    {
        if (!ModelRestId_HasGroup(&group->model->lights.entries[i], address))
            continue;

        groupQueueScene(group, group->model->lights.entries[i].id, address, id);
    }

    return 1;
}
