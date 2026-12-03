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
#include "dev_heimgard_lock.h"

#define DEV_LOCK_DEVICE_ID 0x000a       /* the Home Automation door lock */
#define DEV_LOCK_BATTERY 200            /* BatteryPercentageRemaining in half percent: full */
#define DEV_LOCK_TYPE_DEADBOLT 0x00
#define DEV_DOOR_STATE_CLOSED 0x01

#define DEV_CMD_LOCK_DOOR 0x00
#define DEV_CMD_UNLOCK_DOOR 0x01

static const uint16_t s_inputClusters[] = { 0x0000, 0x0001, DEV_CLUSTER_DOOR_LOCK };

static void devLockU8(DevAttribute *attribute, uint16_t id, uint8_t type, uint8_t value)
{
    Dev_InitAttribute(attribute, id, type, &value, 1);
}

static uint8_t devLockCommand(DevDevice *device, DevCluster *cluster, uint8_t command, const uint8_t *payload,
                              uint32_t length)
{
    uint8_t state = DEV_LOCK_STATE_LOCKED;

    (void)payload;
    (void)length;

    if (cluster->id != DEV_CLUSTER_DOOR_LOCK || (command != DEV_CMD_LOCK_DOOR && command != DEV_CMD_UNLOCK_DOOR))
        return DEV_ZCL_UNSUP_CLUSTER_COMMAND;

    if (command == DEV_CMD_UNLOCK_DOOR)
        state = DEV_LOCK_STATE_UNLOCKED;

    Dev_SetValue(Dev_Attribute(device, DEV_LOCK_ENDPOINT, DEV_CLUSTER_DOOR_LOCK, DEV_ATTR_LOCK_STATE), &state, 1);
    return DEV_ZCL_SUCCESS;
}

static DevCluster *devLockCluster(DevProfile *profile, uint16_t id)
{
    DevCluster *cluster = &profile->clusters[profile->clusterCount];

    profile->clusterCount++;
    cluster->endpoint = DEV_LOCK_ENDPOINT;
    cluster->id = id;
    return cluster;
}

void Dev_HeimgardLock(DevProfile *profile)
{
    Af_SimpleDescriptor *endpoint = &profile->endpoints[0];
    DevCluster *cluster;

    Dc_memset(profile, 0, sizeof(*profile));
    profile->name = "Heimgard HC-SLM-1";
    profile->role = ZB_STACK_ROUTER;
    profile->command = devLockCommand;
    profile->endpointCount = 1;
    endpoint->endpoint = DEV_LOCK_ENDPOINT;
    endpoint->profileId = 0x0104;
    endpoint->deviceId = DEV_LOCK_DEVICE_ID;
    endpoint->deviceVersion = 1;
    endpoint->inputClusterCount = (uint8_t)(sizeof(s_inputClusters) / sizeof(s_inputClusters[0]));
    Dc_memcpy(endpoint->inputClusters, s_inputClusters, sizeof(s_inputClusters));

    cluster = devLockCluster(profile, 0x0000);
    cluster->attributeCount = 2;
    Dev_InitString(&cluster->attributes[0], 0x0004, DEV_LOCK_MANUFACTURER);
    Dev_InitString(&cluster->attributes[1], 0x0005, DEV_LOCK_MODEL);

    cluster = devLockCluster(profile, 0x0001);
    cluster->attributeCount = 1;
    devLockU8(&cluster->attributes[0], 0x0021, DEV_ZCL_UINT8, DEV_LOCK_BATTERY);

    cluster = devLockCluster(profile, DEV_CLUSTER_DOOR_LOCK);
    cluster->attributeCount = 4;
    devLockU8(&cluster->attributes[0], DEV_ATTR_LOCK_STATE, DEV_ZCL_ENUM8, DEV_LOCK_STATE_UNLOCKED);
    devLockU8(&cluster->attributes[1], 0x0001, DEV_ZCL_ENUM8, DEV_LOCK_TYPE_DEADBOLT);
    devLockU8(&cluster->attributes[2], 0x0002, DEV_ZCL_BOOLEAN, 1);
    devLockU8(&cluster->attributes[3], 0x0003, DEV_ZCL_ENUM8, DEV_DOOR_STATE_CLOSED);
}
