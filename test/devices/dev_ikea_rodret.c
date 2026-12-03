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
#include "dev_ikea_rodret.h"

#define DEV_RODRET_DEVICE_ID 0x0820     /* the Home Automation non-colour controller */
#define DEV_RODRET_SW_BUILD "1.0.57"

/* the DDF's fingerprint: Basic, Power Configuration and Touchlink in; On/Off and Level out */
static const uint16_t s_inputClusters[] = { 0x0000, 0x0001, 0x1000 };
static const uint16_t s_outputClusters[] = { 0x0006, 0x0008 };

static DevCluster *devRodretCluster(DevProfile *profile, uint16_t id)
{
    DevCluster *cluster = &profile->clusters[profile->clusterCount];

    profile->clusterCount++;
    cluster->endpoint = DEV_RODRET_ENDPOINT;
    cluster->id = id;
    return cluster;
}

void Dev_IkeaRodret(DevProfile *profile)
{
    Af_SimpleDescriptor *endpoint = &profile->endpoints[0];
    DevCluster *cluster;
    uint8_t octet;

    Dc_memset(profile, 0, sizeof(*profile));
    profile->name = "IKEA RODRET Dimmer";
    profile->role = ZB_STACK_END_DEVICE;
    profile->manufacturerCode = DEV_RODRET_MANUFACTURER_CODE;
    profile->endpointCount = 1;
    endpoint->endpoint = DEV_RODRET_ENDPOINT;
    endpoint->profileId = 0x0104;
    endpoint->deviceId = DEV_RODRET_DEVICE_ID;
    endpoint->deviceVersion = 1;
    endpoint->inputClusterCount = (uint8_t)(sizeof(s_inputClusters) / sizeof(s_inputClusters[0]));
    Dc_memcpy(endpoint->inputClusters, s_inputClusters, sizeof(s_inputClusters));
    endpoint->outputClusterCount = (uint8_t)(sizeof(s_outputClusters) / sizeof(s_outputClusters[0]));
    Dc_memcpy(endpoint->outputClusters, s_outputClusters, sizeof(s_outputClusters));

    cluster = devRodretCluster(profile, 0x0000);
    cluster->attributeCount = 3;
    Dev_InitString(&cluster->attributes[0], 0x0004, DEV_RODRET_MANUFACTURER);
    Dev_InitString(&cluster->attributes[1], 0x0005, DEV_RODRET_MODEL);
    Dev_InitString(&cluster->attributes[2], 0x4000, DEV_RODRET_SW_BUILD);

    cluster = devRodretCluster(profile, 0x0001);
    cluster->attributeCount = 1;
    octet = DEV_RODRET_BATTERY;
    Dev_InitAttribute(&cluster->attributes[0], 0x0021, DEV_ZCL_UINT8, &octet, 1);

    /* advertised, so it answers as a cluster it has; touchlink is not modelled */
    devRodretCluster(profile, 0x1000);
}
