/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GROUP_H
#define GROUP_H

/* The group behaviour: a light's groups kept on
   the light, as legacy's processGroupTasks keeps them. The groups a light lists are the model's
   (model_rest_id.h); what is to be sent to it is this behaviour's:
   - a light added to a group, or removed from one by a client, is sent Add Group or Remove
     Group (Groups cluster), one command at a time each GROUP_PACE_MS, a light not reachable
     left until it is;
   - a command is done when its answer comes: SUCCESS, an add DUPLICATE_EXISTS, a remove
     NOT_FOUND; a Default Response of another status refuses it, not sent again; else sent
     again each GROUP_RETRY_MS, GROUP_TRIES_MAX times;
   - a light heard within GROUP_READ_HEARD_MS is asked Get Group Membership every
     GROUP_READ_EVERY_MS, as legacy's idle check asks it: a group it has that it does not list
     is learnt, one the model has no row of made as legacy's "Group <id>"; one it lists that the
     light lost is added again. A group a client removed the light from is removed again
     while the light still holds it, until a read shows it gone, where deCONZ v2 gives up a lost
     Remove Group; a deleted group it holds is removed, not learnt. Nothing else is removed for
     what the light holds: only a client removes a light from a group.
   - deCONZ v2's All group is left alone.
   - after a group's action (Device_RequestGroup) each member is read back, its state items
     read at its next visit, one member each GROUP_PACE_MS once the action's transition has
     passed, a member not reachable left until it is: its items are what it says, nothing set
     at once.
   - a group's scenes (model_scene.h) as legacy's: a scene stored as two groupcasts, an empty Add
     Scene that carries its transition time and Store Scene, each reachable member's state
     taken into it; recalled as a groupcast of Recall Scene, its members read back; deleted
     by a Remove Scene to each member. A light taken out of a group leaves its scenes, its
     Remove Group removing them on the light.
   Its frames go out through the sink, on the device layer's budget; its answers are taken, so
   zcl_server answers no Default Response of them as unsupported. */

#include <stdint.h>
#include "model.h"
#include "net_types.h"
#include "zcl_codec.h"

#define GROUP_OPS_MAX 64                    /* commands to send: lights times their groups' changes */
#define GROUP_REMOVED_MAX 64                /* a client's removals not yet seen done */
#define GROUP_PACE_MS 250u                  /* legacy's processGroupTasks timer */
#define GROUP_RETRY_MS 10000u               /* an answer awaited this long: sent again */
#define GROUP_TRIES_MAX 3u                  /* sent this often, then given up, counted */
#define GROUP_READ_EVERY_MS (30u * 60u * 1000u)    /* legacy's idle check of a light's groups */
#define GROUP_READ_HEARD_MS (5u * 60u * 1000u)     /* only of a light heard this lately */

typedef enum GroupOpKind
{
    GROUP_OP_ADD = 1,
    GROUP_OP_REMOVE = 2,
    GROUP_OP_READ = 3,                      /* Get Group Membership */
    GROUP_OP_READ_BACK = 4,                 /* a member's state read after its group's action */
    GROUP_OP_REMOVE_SCENE = 5
} GroupOpKind;

/* A light a client removed from a group, until it is seen not to hold it. */
typedef struct GroupRemoved
{
    uint16_t lightId;                       /* 0: free */
    uint16_t address;
} GroupRemoved;

typedef struct GroupOp
{
    uint8_t kind;                           /* GroupOpKind; 0: free */
    uint8_t tries;
    uint8_t isSent;
    uint16_t lightId;
    uint16_t address;                       /* the group's; 0 of a read */
    uint8_t scene;                          /* a Remove Scene's */
    uint32_t sentAtMs;                      /* a read back's: when it is due */
} GroupOp;

/* How the behaviour reaches the rest of the core. */
typedef struct GroupSink
{
    /* DC_OK when the request went to the network, on the device layer's budget */
    DcStatus (*send)(void *context, const ModelDevice *device, NetDataRequest *request);
    uint8_t (*nextSequence)(void *context);
    void (*lightChanged)(void *context, uint16_t lightId);  /* its groups changed: its row to be written */
    void (*groupMade)(void *context, uint16_t address);     /* a group learnt from a light: its row to be written */
    void (*readBack)(void *context, uint16_t lightId);      /* its state items read at its next visit */
    void *context;
} GroupSink;

typedef struct GroupStats
{
    uint32_t sent;
    uint32_t done;
    uint32_t givenUp;                       /* GROUP_TRIES_MAX sent and no answer */
    uint32_t refused;                       /* a Default Response not SUCCESS, or an add the light had
                                               no room for */
    uint32_t learnt;                        /* a group a light had and its model did not list */
    uint32_t full;                          /* a command to send and no room for it */
} GroupStats;

typedef struct Groups
{
    Model *model;
    GroupSink sink;
    GroupOp ops[GROUP_OPS_MAX];
    GroupRemoved removed[GROUP_REMOVED_MAX];
    uint32_t lastSentMs;
    uint8_t hasSent;
    uint32_t readAtMs[MODEL_REST_ID_LIMIT]; /* a light's last membership read, by its id; 0: none */
    GroupStats stats;
} Groups;

void Group_Init(Groups *groups, Model *model, const GroupSink *sink);

/* The light of lightId added to the group of address: listed at once, Add Group to be sent;
   0 when the light is not known or lists as many groups as it may. */
int Group_AddLight(Groups *groups, uint16_t lightId, uint16_t address);

/* The light of lightId removed from the group of address by a client: no longer listed, Remove
   Group to be sent; 0 when it did not list it. */
int Group_RemoveLight(Groups *groups, uint16_t lightId, uint16_t address);

/* Every light removed from the group of address, as a group deleted is. */
void Group_RemoveGroup(Groups *groups, uint16_t address);

/* The next of the group's lights from *at, *at moved past it, its sub-device's index in *resource;
   0 when there is none more. */
const ModelDevice *Group_NextLight(const Model *model, uint16_t address, uint32_t *at, uint32_t *resource);

/* any_on and all_on of the group of address: of its reachable lights, as legacy's
   handleGroupEvent counts them. 0, and neither, for no such group. */
int Group_State(const Model *model, uint16_t address, int *anyOn, int *allOn);

/* The lowest and highest state/bri of the group's reachable lights, as deCONZ v2's wrap of a
   group's bri_inc reads them; 0 when none has one. */
int Group_BriRange(const Model *model, uint16_t address, int64_t *lowest, int64_t *highest);

/* Each light listing the group of address read back once delayMs have passed. */
void Group_ReadBack(Groups *groups, uint16_t address, uint32_t delayMs, uint32_t nowMs);

/* A scene of the group of address made at id, or the lowest free one when id is 0, named
   name, or legacy's "Scene <id>" when it is empty: each reachable member's state taken into
   it, and stored on the lights. Its id, or 0 when there is no room, or no member to send by. */
uint8_t Group_SceneMake(Groups *groups, uint16_t address, uint8_t id, DcStr name, uint32_t nowMs);

/* The scene stored again: each reachable member's state taken into it anew, its transition time
   tt when hasTt. 0 for no such scene, or no member to send by. */
int Group_SceneStore(Groups *groups, uint16_t address, uint8_t id, int hasTt, uint16_t tt, uint32_t nowMs);

/* The scene recalled, the group's action.scene set, its members read back after its
   transition. 0 for no such scene, or no member to send by. */
int Group_SceneRecall(Groups *groups, uint16_t address, uint8_t id, uint32_t nowMs);

/* The scene deleted: its row to be deleted, Remove Scene sent to each member. 0 for none. */
int Group_SceneDelete(Groups *groups, uint16_t address, uint8_t id);

/* A frame from a device: a Groups cluster's answer taken, what it says applied; else taken as
   the core had it. */
ZclCodecTaken Group_OnIndication(Groups *groups, const NetDataIndication *indication, ZclCodecTaken taken);

/* The next command sent, when its pace allows; a membership read asked of a light due. */
void Group_Turn(Groups *groups, uint32_t nowMs);

/* 1 and *atMs when the behaviour has a deadline: its next command's pace or retry; a command
   to a light not reachable has none, its frames waking the core when it is heard again. */
int Group_NextDeadline(const Groups *groups, uint32_t nowMs, uint32_t *atMs);

#endif /* GROUP_H */
