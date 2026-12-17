/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_deadline.h"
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

void Group_Init(Groups *groups, Model *model, const GroupSink *sink)
{
    Dc_memset(groups, 0, sizeof(*groups));
    groups->model = model;
    groups->sink = *sink;
}

static ModelRestId *groupLight(Groups *groups, uint16_t lightId)
{
    uint32_t i;

    for (i = 0; lightId != 0 && i < groups->model->lights.count; i++)
    {
        if (groups->model->lights.entries[i].id == lightId)
            return &groups->model->lights.entries[i];
    }

    return 0;
}

static ModelRestId *groupLightAt(Groups *groups, uint64_t ieee, uint8_t endpoint)
{
    uint32_t i;

    for (i = 0; i < groups->model->lights.count; i++)
    {
        if (groups->model->lights.entries[i].ieee == ieee && groups->model->lights.entries[i].endpoint == endpoint)
            return &groups->model->lights.entries[i];
    }

    return 0;
}

/* address listed by the light, told; 0 when it lists as many as it may */
static int groupList(Groups *groups, ModelRestId *light, uint16_t address)
{
    if (ModelRestId_HasGroup(light, address))
        return 1;

    if (light->groupCount == MODEL_REST_GROUPS_MAX)
        return 0;

    light->groups[light->groupCount] = address;
    light->groupCount++;
    light->isGroupsChanged = 1;

    if (groups->sink.lightGroupsChanged)
        groups->sink.lightGroupsChanged(groups->sink.context, light->id);

    return 1;
}

static int groupUnlist(Groups *groups, ModelRestId *light, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < light->groupCount; i++)
    {
        if (light->groups[i] != address)
            continue;

        light->groupCount--;
        Dc_memmove(&light->groups[i], &light->groups[i + 1], (light->groupCount - i) * sizeof(light->groups[0]));
        light->isGroupsChanged = 1;

        if (groups->sink.lightGroupsChanged)
            groups->sink.lightGroupsChanged(groups->sink.context, light->id);

        return 1;
    }

    return 0;
}

static GroupOp *groupFind(Groups *groups, uint8_t kind, uint16_t lightId, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        if (groups->ops[i].kind == kind && groups->ops[i].lightId == lightId && groups->ops[i].address == address)
            return &groups->ops[i];
    }

    return 0;
}

static GroupOp *groupFindScene(Groups *groups, uint16_t lightId, uint16_t address, uint8_t scene)
{
    uint32_t i;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        if (groups->ops[i].kind == GROUP_OP_REMOVE_SCENE && groups->ops[i].lightId == lightId &&
            groups->ops[i].address == address && groups->ops[i].scene == scene)
            return &groups->ops[i];
    }

    return 0;
}

/* a Remove Scene queued, once a light and a scene */
static void groupQueueScene(Groups *groups, uint16_t lightId, uint16_t address, uint8_t scene)
{
    GroupOp *free = groupFind(groups, 0, 0, 0);

    if (groupFindScene(groups, lightId, address, scene))
        return;

    if (!free)
    {
        groups->stats.full++;
        return;
    }

    free->kind = GROUP_OP_REMOVE_SCENE;
    free->lightId = lightId;
    free->address = address;
    free->scene = scene;
}

/* A command queued, the other of the same light and group taken back: the later stands. */
static void groupQueue(Groups *groups, uint8_t kind, uint16_t lightId, uint16_t address)
{
    GroupOp *other = 0;
    uint32_t i;

    if (kind == GROUP_OP_ADD)
        other = groupFind(groups, GROUP_OP_REMOVE, lightId, address);
    else if (kind == GROUP_OP_REMOVE)
        other = groupFind(groups, GROUP_OP_ADD, lightId, address);

    if (other)
        Dc_memset(other, 0, sizeof(*other));

    if (groupFind(groups, kind, lightId, address))
        return;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        if (groups->ops[i].kind == 0)
        {
            groups->ops[i].kind = kind;
            groups->ops[i].lightId = lightId;
            groups->ops[i].address = address;
            return;
        }
    }

    groups->stats.full++;
}

static GroupRemoved *groupRemoved(Groups *groups, uint16_t lightId, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < GROUP_REMOVED_MAX; i++)
    {
        if (groups->removed[i].lightId == lightId && groups->removed[i].address == address)
            return &groups->removed[i];
    }

    return 0;
}

/* a client's removal kept until the light is seen not to hold the group */
static void groupRemember(Groups *groups, uint16_t lightId, uint16_t address)
{
    GroupRemoved *free = groupRemoved(groups, 0, 0);

    if (groupRemoved(groups, lightId, address))
        return;

    if (!free)
    {
        groups->stats.full++;
        return;
    }

    free->lightId = lightId;
    free->address = address;
}

static void groupForget(Groups *groups, uint16_t lightId, uint16_t address)
{
    GroupRemoved *removed = groupRemoved(groups, lightId, address);

    if (removed)
        Dc_memset(removed, 0, sizeof(*removed));
}

int Group_AddLight(Groups *groups, uint16_t lightId, uint16_t address)
{
    ModelRestId *light = groupLight(groups, lightId);

    if (!light || !groupList(groups, light, address))
        return 0;

    groupForget(groups, lightId, address);
    groupQueue(groups, GROUP_OP_ADD, lightId, address);
    return 1;
}

int Group_RemoveLight(Groups *groups, uint16_t lightId, uint16_t address)
{
    ModelRestId *light = groupLight(groups, lightId);
    uint32_t i;
    uint32_t j;

    if (!light || !groupUnlist(groups, light, address))
        return 0;

    /* it leaves the group's scenes; its Remove Group removes them on the light */
    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        ModelScene *scene = &groups->model->scenes.scenes[i];

        if (scene->group != address || scene->isDeleted)
            continue;

        for (j = 0; j < scene->lightCount && scene->lights[j].lightId != lightId; j++)
        {
        }

        if (j < scene->lightCount)
            scene->isSaveDue = 1;
    }

    (void)ModelScenes_RemoveLight(&groups->model->scenes, address, lightId);

    groupRemember(groups, lightId, address);
    groupQueue(groups, GROUP_OP_REMOVE, lightId, address);
    return 1;
}

const ModelDevice *Group_NextLight(const Model *model, uint16_t address, uint32_t *at, uint32_t *resource)
{
    const ModelRestId *light;
    const ModelDevice *device;

    while (*at < model->lights.count)
    {
        light = &model->lights.entries[*at];
        *at += 1;

        if (!ModelRestId_HasGroup(light, address))
            continue;

        device = Model_ByRestId(model, MODEL_REST_KIND_LIGHTS, light->id, resource);

        if (device)
            return device;
    }

    return 0;
}

/* the light's item of name when the light is reachable and the item told, else 0 */
static const ModelItem *groupReachableItem(const Model *model, const ModelDevice *device, uint32_t resource,
                                           const char *name)
{
    const ModelItem *item = Model_Value(model, Model_ItemOf(model, device, resource, name));
    const ModelItem *reachable = Model_Value(model, Model_ItemOf(model, device, resource, "state/reachable"));

    if (!item || !item->isSet || !reachable || !reachable->isSet || reachable->number == 0)
        return 0;

    return item;
}

int Group_State(const Model *model, uint16_t address, int *anyOn, int *allOn)
{
    const ModelDevice *device;
    const ModelItem *on;
    uint32_t resource = 0;
    uint32_t onCount = 0;
    uint32_t reachableCount = 0;
    uint32_t at = 0;

    *anyOn = 0;
    *allOn = 0;

    if (!ModelGroups_Of(&model->groups, address))
        return 0;

    while ((device = Group_NextLight(model, address, &at, &resource)) != 0)
    {
        on = groupReachableItem(model, device, resource, "state/on");

        if (on)
        {
            reachableCount++;
            onCount += on->number != 0;
        }
    }

    *anyOn = onCount > 0;
    *allOn = reachableCount > 0 && onCount == reachableCount;
    return 1;
}

int Group_BriRange(const Model *model, uint16_t address, int64_t *lowest, int64_t *highest)
{
    const ModelDevice *device;
    const ModelItem *bri;
    uint32_t resource = 0;
    uint32_t at = 0;
    int isFound = 0;

    while ((device = Group_NextLight(model, address, &at, &resource)) != 0)
    {
        bri = groupReachableItem(model, device, resource, "state/bri");

        if (!bri)
            continue;

        if (!isFound || bri->number < *lowest)
            *lowest = bri->number;

        if (!isFound || bri->number > *highest)
            *highest = bri->number;

        isFound = 1;
    }

    return isFound;
}

void Group_ReadBack(Groups *groups, uint16_t address, uint32_t delayMs, uint32_t nowMs)
{
    GroupOp *op;
    uint32_t i;

    for (i = 0; i < groups->model->lights.count; i++)
    {
        if (!ModelRestId_HasGroup(&groups->model->lights.entries[i], address))
            continue;

        groupQueue(groups, GROUP_OP_READ_BACK, groups->model->lights.entries[i].id, 0);
        op = groupFind(groups, GROUP_OP_READ_BACK, groups->model->lights.entries[i].id, 0);

        /* a later action's read back is due after its own transition */
        if (op)
        {
            op->isSent = 1;
            op->sentAtMs = (nowMs + delayMs) | 1u;
        }
    }
}

void Group_RemoveGroup(Groups *groups, uint16_t address)
{
    uint32_t i;

    /* its scenes gone with it, their rows deleted with its row */
    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        if (groups->model->scenes.scenes[i].group == address)
            Dc_memset(&groups->model->scenes.scenes[i], 0, sizeof(groups->model->scenes.scenes[i]));
    }

    for (i = 0; i < groups->model->lights.count; i++)
    {
        if (ModelRestId_HasGroup(&groups->model->lights.entries[i], address))
            (void)Group_RemoveLight(groups, groups->model->lights.entries[i].id, address);
    }
}

DcStatus Group_Delete(Groups *groups, uint16_t address)
{
    ModelGroup *group = ModelGroups_ByAddress(&groups->model->groups, address);

    if (!group || group->isDeleted)
        return DC_ERR_NOT_FOUND;

    Group_RemoveGroup(groups, address);
    group->isDeleted = 1;
    group->isSaveDue = 1;
    return DC_OK;
}

const char *Group_ReadBackItem(uint32_t i)
{
    static const char *const names[GROUP_READ_BACK_ITEM_COUNT] = { "state/on",  "state/bri", "state/ct", "state/x",
                                                                   "state/y",   "state/hue", "state/sat" };

    return names[i];
}

/* A group the behaviour keeps on lights: not deCONZ v2's All group. */
static int groupIsKept(const Groups *groups, uint16_t address)
{
    return address != 0 && address != groups->model->groups.allAddress;
}

/* A group to add again to a light that lost it: one there is, not deleted. */
static int groupIsLive(Groups *groups, uint16_t address)
{
    const ModelGroup *found = ModelGroups_ByAddress(&groups->model->groups, address);

    return groupIsKept(groups, address) && found && !found->isDeleted;
}

/* A group a light has, which no row holds, made as deCONZ v2's foundGroup makes it. */
static void groupFound(Groups *groups, uint16_t address)
{
    ModelGroup made;
    char name[16];
    U_SStream ss;
    uint32_t i;

    for (i = 0; i < groups->model->groups.count; i++)
    {
        if (groups->model->groups.groups[i].address == address)
            return;
    }

    Dc_memset(&made, 0, sizeof(made));
    made.address = address;
    U_sstream_init(&ss, name, sizeof(name));
    U_sstream_put_str(&ss, "Group ");
    U_sstream_put_ulonglong(&ss, address);
    (void)DC_TEXT_SET(made.name, DcStr_Make(name, U_sstream_pos(&ss)));
    (void)DC_TEXT_SET(made.type, DC_STR("LightGroup"));
    made.isSaveDue = 1;
    (void)ModelGroups_Add(&groups->model->groups, &made);
}

/* A Get Group Membership Response: what the light has learnt, what it lost added again. */
static void groupMembership(Groups *groups, ModelRestId *light, const uint8_t *payload, uint32_t length)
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
        {
            held[heldCount] = address;
            heldCount++;
        }

        if (!groupIsKept(groups, address) || ModelRestId_HasGroup(light, address))
            continue;

        /* removed by a client, or deleted: removed again, not learnt */
        row = ModelGroups_ByAddress(&groups->model->groups, address);

        if (groupRemoved(groups, light->id, address) || (row && row->isDeleted))
        {
            groupQueue(groups, GROUP_OP_REMOVE, light->id, address);
            continue;
        }

        groupFound(groups, address);

        if (groupList(groups, light, address))
            groups->stats.learnt++;
    }

    /* a removal the light is seen done */
    for (i = 0; i < GROUP_REMOVED_MAX; i++)
    {
        if (groups->removed[i].lightId != light->id)
            continue;

        isHeld = 0;

        for (j = 0; j < heldCount; j++)
            isHeld = isHeld || held[j] == groups->removed[i].address;

        if (!isHeld)
            Dc_memset(&groups->removed[i], 0, sizeof(groups->removed[i]));
    }

    /* a group it lists that the light does not hold: added again */
    for (i = 0; i < light->groupCount; i++)
    {
        isHeld = 0;

        for (j = 0; j < heldCount; j++)
            isHeld = isHeld || held[j] == light->groups[i];

        if (!isHeld && groupIsLive(groups, light->groups[i]) &&
            !groupFind(groups, GROUP_OP_ADD, light->id, light->groups[i]))
            groupQueue(groups, GROUP_OP_ADD, light->id, light->groups[i]);
    }
}

/* A Default Response to the command a light was sent: SUCCESS done; another status refused,
   the command not sent again (a light that has no Get Group Membership, say). */
static void groupDefaultResponse(Groups *groups, const ModelRestId *light, uint16_t cluster, const uint8_t *payload,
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
        if (groups->ops[i].kind != kind || groups->ops[i].lightId != light->id || !groups->ops[i].isSent)
            continue;

        if (payload[1] == ZCL_STATUS_SUCCESS)
            groups->stats.done++;
        else
            groups->stats.refused++;

        Dc_memset(&groups->ops[i], 0, sizeof(groups->ops[i]));
        return;
    }
}

ZclCodecTaken Group_OnIndication(Groups *groups, const ZigbeeApsDataIndication *indication, ZclCodecTaken taken)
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

    device = Model_ByAddress(groups->model, indication->srcAddress);
    light = 0;

    if (device)
        light = groupLightAt(groups, device->ieee, indication->srcEndpoint);

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    /* a Default Response: what it says applied, left to zcl_server as the core had it */
    if ((header.frameControl & ZCL_FC_FRAME_TYPE_MASK) != ZCL_FC_CLUSTER_SPECIFIC)
    {
        if (light && header.command == ZCL_CMD_DEFAULT_RESPONSE)
            groupDefaultResponse(groups, light, indication->clusterId, payload, length);

        return taken;
    }

    /* a Scenes cluster's answer: a Remove Scene Response done, any other taken */
    if (indication->clusterId == ZCL_CLUSTER_SCENES)
    {
        if (light && header.command == GROUP_SCENE_REMOVE && length >= 4 &&
            (payload[0] == ZCL_STATUS_SUCCESS || payload[0] == ZCL_STATUS_NOT_FOUND))
        {
            op = groupFindScene(groups, light->id, (uint16_t)(payload[1] | payload[2] << 8), payload[3]);

            if (op)
            {
                Dc_memset(op, 0, sizeof(*op));
                groups->stats.done++;
            }
        }

        return ZCL_CODEC_TAKEN;
    }

    if (!light)
        return ZCL_CODEC_TAKEN;

    if (header.command == GROUP_CMD_GET_MEMBERSHIP)
    {
        groupMembership(groups, light, payload, length);
        op = groupFind(groups, GROUP_OP_READ, light->id, 0);

        if (op)
        {
            Dc_memset(op, 0, sizeof(*op));
            groups->stats.done++;
        }

        return ZCL_CODEC_TAKEN;
    }

    if (length < 3 || (header.command != GROUP_CMD_ADD && header.command != GROUP_CMD_REMOVE))
        return ZCL_CODEC_TAKEN;

    status = payload[0];
    address = (uint16_t)(payload[1] | payload[2] << 8);

    if (header.command == GROUP_CMD_ADD)
    {
        op = groupFind(groups, GROUP_OP_ADD, light->id, address);

        /* no room in the light's table: it does not list it after all */
        if (op && status == ZCL_STATUS_INSUFFICIENT_SPACE)
        {
            (void)groupUnlist(groups, light, address);
            groups->stats.refused++;
        }
        else if (op && status != ZCL_STATUS_SUCCESS && status != ZCL_STATUS_DUPLICATE_EXISTS)
        {
            return ZCL_CODEC_TAKEN;
        }
    }
    else
    {
        op = groupFind(groups, GROUP_OP_REMOVE, light->id, address);

        if (op && status != ZCL_STATUS_SUCCESS && status != ZCL_STATUS_NOT_FOUND)
            return ZCL_CODEC_TAKEN;

        if (status == ZCL_STATUS_SUCCESS || status == ZCL_STATUS_NOT_FOUND)
            groupForget(groups, light->id, address);
    }

    if (op)
    {
        Dc_memset(op, 0, sizeof(*op));
        groups->stats.done++;
    }

    return ZCL_CODEC_TAKEN;
}

static int groupSend(Groups *groups, const GroupOp *op, const ModelRestId *light, const ModelDevice *device)
{
    ZigbeeApsDataRequest request;
    uint8_t payload[3];
    uint32_t length = 0;
    uint8_t command = GROUP_CMD_GET_MEMBERSHIP;
    uint8_t sequence = 0;

    if (op->kind == GROUP_OP_ADD || op->kind == GROUP_OP_REMOVE)
    {
        payload[0] = (uint8_t)op->address;
        payload[1] = (uint8_t)(op->address >> 8);
        length = 2;
        command = GROUP_CMD_REMOVE;
    }

    if (op->kind == GROUP_OP_ADD)
    {
        payload[length] = 0;              /* its name, none */
        length++;
        command = GROUP_CMD_ADD;
    }

    if (op->kind == GROUP_OP_READ)
    {
        payload[length] = 0;              /* no list: every group */
        length++;
    }

    if (op->kind == GROUP_OP_REMOVE_SCENE)
    {
        payload[0] = (uint8_t)op->address;
        payload[1] = (uint8_t)(op->address >> 8);
        payload[2] = op->scene;
        length = 3;
        command = GROUP_SCENE_REMOVE;
    }

    if (groups->sink.nextSequence)
        sequence = groups->sink.nextSequence(groups->sink.context);

    Dc_memset(&request, 0, sizeof(request));
    request.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.dstEndpoint = light->endpoint;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = ZCL_PROFILE_HA;
    request.clusterId = ZCL_CLUSTER_GROUPS;
    request.txOptions = ZIGBEE_TX_OPTION_ACK;

    if (op->kind == GROUP_OP_REMOVE_SCENE)
        request.clusterId = ZCL_CLUSTER_SCENES;

    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC, 0, sequence, command, payload, length,
                                                    request.asdu, ZIGBEE_ASDU_MAX);
    return request.asduLength > 0 && groups->sink.send &&
           groups->sink.send(groups->sink.context, device, &request) == DC_OK;
}

/* A membership read queued for one light due: heard lately, not read for a while. */
static void groupReadDue(Groups *groups, uint32_t nowMs)
{
    const ModelRestId *light;
    const ModelDevice *device;
    uint32_t i;

    for (i = 0; i < groups->model->lights.count; i++)
    {
        light = &groups->model->lights.entries[i];
        device = Model_ByIeee(groups->model, light->ieee);

        if (!device || !device->isHeard || device->isUnreachable || light->id >= MODEL_REST_ID_LIMIT ||
            nowMs - device->heardMs > GROUP_READ_HEARD_MS ||
            (groups->readAtMs[light->id] != 0 && nowMs - groups->readAtMs[light->id] < GROUP_READ_EVERY_MS))
            continue;

        groups->readAtMs[light->id] = nowMs | 1u;
        groupQueue(groups, GROUP_OP_READ, light->id, 0);
        return;
    }
}

void Group_Turn(Groups *groups, uint32_t nowMs)
{
    const ModelRestId *light;
    const ModelDevice *device;
    GroupOp *op;
    uint32_t i;

    if (groups->hasSent && nowMs - groups->lastSentMs < GROUP_PACE_MS)
        return;

    groupReadDue(groups, nowMs);

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        op = &groups->ops[i];

        if (op->kind == GROUP_OP_READ_BACK)
        {
            if (!DcDeadline_IsReached(op->sentAtMs, nowMs))
                continue;

            light = groupLight(groups, op->lightId);
            device = 0;

            if (light)
                device = Model_ByIeee(groups->model, light->ieee);

            if (device && device->isUnreachable)
                continue;

            if (device && groups->sink.readBack)
                groups->sink.readBack(groups->sink.context, op->lightId);

            Dc_memset(op, 0, sizeof(*op));

            if (!device)
                continue;

            groups->lastSentMs = nowMs;
            groups->hasSent = 1;
            return;
        }

        if (op->kind == 0 || (op->isSent && nowMs - op->sentAtMs < GROUP_RETRY_MS))
            continue;

        if (op->tries >= GROUP_TRIES_MAX)
        {
            Dc_memset(op, 0, sizeof(*op));
            groups->stats.givenUp++;
            continue;
        }

        light = groupLight(groups, op->lightId);
        device = 0;

        if (light)
            device = Model_ByIeee(groups->model, light->ieee);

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
        groups->lastSentMs = nowMs;
        groups->hasSent = 1;

        if (groupSend(groups, op, light, device))
            groups->stats.sent++;

        return;
    }
}

/* an op Group_Turn would send: its light known and reachable */
static int groupIsSendable(const Groups *groups, const GroupOp *op)
{
    const ModelDevice *device;
    uint32_t i;

    for (i = 0; i < groups->model->lights.count; i++)
    {
        if (groups->model->lights.entries[i].id != op->lightId)
            continue;

        device = Model_DeviceOf(groups->model, groups->model->lights.entries[i].ieee);
        return !device || !device->isUnreachable;
    }

    return 1;                               /* a light gone: Group_Turn gives it up */
}

int Group_NextDeadline(const Groups *groups, uint32_t nowMs, uint32_t *atMs)
{
    uint32_t pace = nowMs;
    uint32_t at;
    uint32_t i;
    int has = 0;

    if (groups->hasSent && nowMs - groups->lastSentMs < GROUP_PACE_MS)
        pace = groups->lastSentMs + GROUP_PACE_MS;

    for (i = 0; i < GROUP_OPS_MAX; i++)
    {
        /* a light not reachable is left out: its frames wake the core when it is heard again */
        if (groups->ops[i].kind == 0 || !groupIsSendable(groups, &groups->ops[i]))
            continue;

        at = pace;

        if (groups->ops[i].kind == GROUP_OP_READ_BACK && (int32_t)(groups->ops[i].sentAtMs - pace) > 0)
            at = groups->ops[i].sentAtMs;
        else if (groups->ops[i].kind != GROUP_OP_READ_BACK && groups->ops[i].isSent &&
                 (int32_t)(groups->ops[i].sentAtMs + GROUP_RETRY_MS - pace) > 0)
            at = groups->ops[i].sentAtMs + GROUP_RETRY_MS;

        if (!has || (int32_t)(at - *atMs) < 0)
            *atMs = at;

        has = 1;
    }

    return has;
}

static int64_t groupItem(const Groups *groups, const ModelDevice *device, uint32_t resource, const char *name,
                         int *isSet)
{
    const ModelItem *item = Model_ItemOf(groups->model, device, resource, name);

    *isSet = item && item->isSet;

    if (!*isSet)
        return 0;

    return item->number;
}

/* a light reachable: its device known and not unreachable, its state/reachable not false */
static int groupIsReachable(const Groups *groups, const ModelDevice *device, uint32_t resource)
{
    int isSet;
    int64_t reachable = groupItem(groups, device, resource, "state/reachable", &isSet);

    return !device->isUnreachable && (!isSet || reachable != 0);
}

/* Each reachable member's state taken into the scene; a member not reachable keeps what the scene
   had of it. */
static void groupSceneTake(Groups *groups, ModelScene *scene)
{
    const ModelRestId *light;
    const ModelDevice *device;
    const ModelItem *colormode;
    ModelSceneLight *state;
    uint32_t resource = 0;
    uint32_t i;
    int64_t value;
    int isSet;

    for (i = 0; i < groups->model->lights.count; i++)
    {
        light = &groups->model->lights.entries[i];
        device = 0;

        if (ModelRestId_HasGroup(light, scene->group))
            device = Model_ByRestId(groups->model, MODEL_REST_KIND_LIGHTS, light->id, &resource);

        if (!device || !groupIsReachable(groups, device, resource))
            continue;

        state = ModelScene_Light(scene, light->id);

        if (!state)
            continue;

        state->tt = scene->tt;
        state->on = (uint8_t)(groupItem(groups, device, resource, "state/on", &isSet) != 0);
        value = groupItem(groups, device, resource, "state/bri", &isSet);

        /* deCONZ v2's qMin(bri, 254) */
        if (value > 254)
            value = 254;

        state->bri = (uint8_t)value;
        colormode = Model_ItemOf(groups->model, device, resource, "state/colormode");
        Dc_memcpy(state->colormode, "none", 5);

        if (!colormode || !colormode->isSet || DC_TEXT_GET(colormode->text).length >= sizeof(state->colormode))
            continue;

        Dc_memcpy(state->colormode, DC_TEXT_GET(colormode->text).text, DC_TEXT_GET(colormode->text).length);
        state->colormode[DC_TEXT_GET(colormode->text).length] = '\0';

        if (Dc_streq(state->colormode, "xy") || Dc_streq(state->colormode, "hs"))
        {
            state->x = (uint16_t)groupItem(groups, device, resource, "state/x", &isSet);
            state->y = (uint16_t)groupItem(groups, device, resource, "state/y", &isSet);
            state->ehue = (uint16_t)groupItem(groups, device, resource, "state/hue", &isSet);
            state->sat = (uint8_t)groupItem(groups, device, resource, "state/sat", &isSet);
        }
        else if (Dc_streq(state->colormode, "ct"))
        {
            state->ct = (uint16_t)groupItem(groups, device, resource, "state/ct", &isSet);
        }
    }
}

/* A Scenes cluster command groupcast to the group of address, by a member's device; 1 when
   the network took it. */
static int groupSceneCast(Groups *groups, uint16_t address, uint8_t command, const uint8_t *payload, uint32_t length)
{
    const ModelDevice *device = 0;
    ZigbeeApsDataRequest request;
    uint32_t i;
    uint8_t sequence = 0;

    /* a member's device, for the request's tag alone */
    for (i = 0; !device && i < groups->model->lights.count; i++)
    {
        if (ModelRestId_HasGroup(&groups->model->lights.entries[i], address))
            device = Model_ByIeee(groups->model, groups->model->lights.entries[i].ieee);
    }

    if (!device || !groups->sink.send)
        return 0;

    if (groups->sink.nextSequence)
        sequence = groups->sink.nextSequence(groups->sink.context);

    Dc_memset(&request, 0, sizeof(request));
    request.dstAddrMode = ZIGBEE_ADDR_MODE_GROUP;
    request.dstAddress = address;
    request.dstEndpoint = 0xff;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = ZCL_PROFILE_HA;
    request.clusterId = ZCL_CLUSTER_SCENES;
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_DISABLE_DEFAULT_RESPONSE, 0, sequence,
                                                    command, payload, length, request.asdu, ZIGBEE_ASDU_MAX);

    if (request.asduLength == 0 || groups->sink.send(groups->sink.context, device, &request) != DC_OK)
        return 0;

    groups->stats.sent++;
    return 1;
}

static int groupSceneSend(Groups *groups, const ModelScene *scene)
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

    return groupSceneCast(groups, scene->group, command, payload, sizeof(payload)) &&
           groupSceneCast(groups, scene->group, GROUP_SCENE_STORE, payload, 3);
}

uint8_t Group_SceneMake(Groups *groups, uint16_t address, uint8_t id, DcStr name, uint32_t nowMs)
{
    char text[16];
    ModelScene *scene;
    U_SStream ss;

    (void)nowMs;

    if (id == 0)
        id = ModelScenes_FreeId(&groups->model->scenes, address);

    if (id == 0)
        return 0;

    scene = ModelScenes_Add(&groups->model->scenes, address, id);

    if (!scene)
        return 0;

    if (name.length == 0)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_str(&ss, "Scene ");
        U_sstream_put_ulonglong(&ss, id);
        name = DcStr_Make(text, U_sstream_pos(&ss));
    }

    (void)DC_TEXT_SET(scene->name, name);
    groupSceneTake(groups, scene);
    scene->isSaveDue = 1;

    if (!groupSceneSend(groups, scene))
    {
        Dc_memset(scene, 0, sizeof(*scene));
        return 0;
    }

    return id;
}

int Group_SceneStore(Groups *groups, uint16_t address, uint8_t id, int hasTt, uint16_t tt, uint32_t nowMs)
{
    ModelScene *scene = ModelScenes_Find(&groups->model->scenes, address, id);
    uint32_t i;

    (void)nowMs;

    if (!scene || scene->isDeleted)
        return 0;

    if (hasTt)
        scene->tt = tt;

    groupSceneTake(groups, scene);

    for (i = 0; i < scene->lightCount; i++)
        scene->lights[i].tt = scene->tt;

    scene->isSaveDue = 1;
    return groupSceneSend(groups, scene);
}

int Group_SceneRecall(Groups *groups, uint16_t address, uint8_t id, uint32_t nowMs)
{
    const ModelScene *scene = ModelScenes_FindConst(&groups->model->scenes, address, id);
    ModelGroup *row = ModelGroups_ByAddress(&groups->model->groups, address);
    uint8_t payload[3];

    if (!scene || scene->isDeleted || !row)
        return 0;

    payload[0] = (uint8_t)address;
    payload[1] = (uint8_t)(address >> 8);
    payload[2] = id;

    if (!groupSceneCast(groups, address, GROUP_SCENE_RECALL, payload, sizeof(payload)))
        return 0;

    row->action.hasScene = 1;
    row->action.scene = id;
    Group_ReadBack(groups, address, (uint32_t)scene->tt * 100u + 1000u, nowMs);
    return 1;
}

int Group_SceneDelete(Groups *groups, uint16_t address, uint8_t id)
{
    ModelScene *scene = ModelScenes_Find(&groups->model->scenes, address, id);
    uint32_t i;

    if (!scene || scene->isDeleted)
        return 0;

    scene->isDeleted = 1;
    scene->isSaveDue = 1;

    /* queued to every member, reachable or not */
    for (i = 0; i < groups->model->lights.count; i++)
    {
        if (!ModelRestId_HasGroup(&groups->model->lights.entries[i], address))
            continue;

        groupQueueScene(groups, groups->model->lights.entries[i].id, address, id);
    }

    return 1;
}

static void groupTellState(Groups *groups, uint16_t address, GroupStateItem item, int value, int previous)
{
    uint16_t groupId = address;

    if (!groups->sink.stateChanged)
        return;

    if (address == groups->model->groups.allAddress)
        groupId = 0;

    groups->sink.stateChanged(groups->sink.context, groupId, item, value, previous);
}

void Group_OnLightState(Groups *groups, uint16_t lightId)
{
    const Model *model = groups->model;
    const ModelRestId *light = ModelRestIds_ById(&model->lights, lightId);
    const ModelGroup *group;
    GroupOnTold *told;
    int anyOn;
    int allOn;
    uint32_t i;

    for (i = 0; light && i < light->groupCount; i++)
    {
        group = ModelGroups_Of(&model->groups, light->groups[i]);

        if (!group || !Group_State(model, group->address, &anyOn, &allOn))
            continue;

        told = &groups->onTold[group - model->groups.groups];

        if (!told->isTold || told->anyOn != anyOn)
            groupTellState(groups, group->address, GROUP_STATE_ANY_ON, anyOn, told->anyOn);

        if (!told->isTold || told->allOn != allOn)
            groupTellState(groups, group->address, GROUP_STATE_ALL_ON, allOn, told->allOn);

        told->isTold = 1;
        told->anyOn = (uint8_t)anyOn;
        told->allOn = (uint8_t)allOn;
    }
}
