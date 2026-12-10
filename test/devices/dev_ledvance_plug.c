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
#include "dev_ledvance_plug.h"

#define DEV_PLUG_DEVICE_ID 0x010a      /* the Home Automation smart plug */
#define DEV_GP_ENDPOINT 0xf2
#define DEV_GP_PROFILE 0xa1e0
#define DEV_GP_DEVICE_ID 0x0061         /* the Green Power proxy basic */

#define DEV_CMD_OFF 0x00
#define DEV_CMD_ON 0x01
#define DEV_CMD_TOGGLE 0x02
#define DEV_CMD_IDENTIFY 0x00

/* The plug's load when on, as the bench's plug carries an E14 bulb: estimated, not measured
   on the real one, as are its ZCL version and StartUpOnOff. */
#define DEV_PLUG_VOLTAGE 230
#define DEV_PLUG_CURRENT_MA 21
#define DEV_PLUG_POWER 40               /* in tenths of a watt: the divisor below */
#define DEV_PLUG_DIVISOR 10
#define DEV_PLUG_ZCL_VERSION 0x03
#define DEV_PLUG_STARTUP_PREVIOUS 0xff

static const uint16_t s_inputClusters[] = { 0x0000, 0x0003, 0x0004, 0x0005, 0x0006,
                                            0x0b05, 0x0b04, 0x0702, 0xfc10, 0xfc07 };
static const uint16_t s_outputClusters[] = { 0x0019, 0x0400, 0x0401, 0x0406 };

static void devPlugPutU16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static void devPlugU16(DevAttribute *attribute, uint16_t id, uint8_t type, uint16_t value)
{
    uint8_t octets[2];

    devPlugPutU16(octets, value);
    Dev_InitAttribute(attribute, id, type, octets, 2);
}

static void devPlugU8(DevAttribute *attribute, uint16_t id, uint8_t type, uint8_t value)
{
    Dev_InitAttribute(attribute, id, type, &value, 1);
}

/* The load follows the relay: none when it is off. */
static void devPlugSwitch(DevDevice *device, uint8_t isOn)
{
    uint8_t octets[2];

    Dev_SetValue(Dev_Attribute(device, DEV_PLUG_ENDPOINT, DEV_CLUSTER_ON_OFF, DEV_ATTR_ON_OFF), &isOn, 1);
    devPlugPutU16(octets, 0);

    if (isOn)
        devPlugPutU16(octets, DEV_PLUG_CURRENT_MA);

    Dev_SetValue(Dev_Attribute(device, DEV_PLUG_ENDPOINT, DEV_CLUSTER_ELECTRICAL, DEV_ATTR_RMS_CURRENT), octets, 2);
    devPlugPutU16(octets, 0);

    if (isOn)
        devPlugPutU16(octets, DEV_PLUG_POWER);

    Dev_SetValue(Dev_Attribute(device, DEV_PLUG_ENDPOINT, DEV_CLUSTER_ELECTRICAL, DEV_ATTR_ACTIVE_POWER), octets, 2);
}

static uint8_t devPlugCommand(DevDevice *device, DevCluster *cluster, uint8_t command, const uint8_t *payload,
                              uint32_t length)
{
    const DevAttribute *onOff;

    (void)payload;
    (void)length;

    if (cluster->id == DEV_CLUSTER_IDENTIFY && command == DEV_CMD_IDENTIFY)
        return DEV_ZCL_SUCCESS;

    if (cluster->id != DEV_CLUSTER_ON_OFF)
        return DEV_ZCL_UNSUP_CLUSTER_COMMAND;

    onOff = Dev_Attribute(device, DEV_PLUG_ENDPOINT, DEV_CLUSTER_ON_OFF, DEV_ATTR_ON_OFF);

    switch (command)
    {
    case DEV_CMD_OFF:
        devPlugSwitch(device, 0);
        return DEV_ZCL_SUCCESS;

    case DEV_CMD_ON:
        devPlugSwitch(device, 1);
        return DEV_ZCL_SUCCESS;

    case DEV_CMD_TOGGLE:
        devPlugSwitch(device, (uint8_t)!onOff->value[0]);
        return DEV_ZCL_SUCCESS;

    default:
        return DEV_ZCL_UNSUP_CLUSTER_COMMAND;
    }
}

static DevCluster *devPlugCluster(DevProfile *profile, uint16_t id)
{
    DevCluster *cluster = &profile->clusters[profile->clusterCount];

    profile->clusterCount++;
    cluster->endpoint = DEV_PLUG_ENDPOINT;
    cluster->id = id;
    return cluster;
}

static void devPlugEndpoints(DevProfile *profile)
{
    Af_SimpleDescriptor *plug = &profile->endpoints[0];
    Af_SimpleDescriptor *greenPower = &profile->endpoints[1];

    profile->endpointCount = 2;
    plug->endpoint = DEV_PLUG_ENDPOINT;
    plug->profileId = 0x0104;
    plug->deviceId = DEV_PLUG_DEVICE_ID;
    plug->deviceVersion = 1;
    plug->inputClusterCount = (uint8_t)(sizeof(s_inputClusters) / sizeof(s_inputClusters[0]));
    Dc_memcpy(plug->inputClusters, s_inputClusters, sizeof(s_inputClusters));
    plug->outputClusterCount = (uint8_t)(sizeof(s_outputClusters) / sizeof(s_outputClusters[0]));
    Dc_memcpy(plug->outputClusters, s_outputClusters, sizeof(s_outputClusters));

    greenPower->endpoint = DEV_GP_ENDPOINT;
    greenPower->profileId = DEV_GP_PROFILE;
    greenPower->deviceId = DEV_GP_DEVICE_ID;
    greenPower->outputClusterCount = 1;
    greenPower->outputClusters[0] = 0x0021;
}

void Dev_LedvancePlug(DevProfile *profile)
{
    DevCluster *cluster;
    uint8_t summation[6] = { 0xd2, 0x04, 0, 0, 0, 0 };

    Dc_memset(profile, 0, sizeof(*profile));
    profile->name = "LEDVANCE PLUG EU EM T";
    profile->role = ZB_STACK_ROUTER;
    profile->manufacturerCode = DEV_PLUG_MANUFACTURER_CODE;
    profile->command = devPlugCommand;
    devPlugEndpoints(profile);

    cluster = devPlugCluster(profile, DEV_CLUSTER_BASIC);
    cluster->attributeCount = 5;
    devPlugU8(&cluster->attributes[0], 0x0000, DEV_ZCL_UINT8, DEV_PLUG_ZCL_VERSION);
    Dev_InitString(&cluster->attributes[1], 0x0004, DEV_PLUG_MANUFACTURER);
    Dev_InitString(&cluster->attributes[2], 0x0005, DEV_PLUG_MODEL);
    devPlugU8(&cluster->attributes[3], 0x0007, DEV_ZCL_ENUM8, 0x01);
    Dev_InitString(&cluster->attributes[4], 0x4000, DEV_PLUG_SW_BUILD);

    cluster = devPlugCluster(profile, DEV_CLUSTER_IDENTIFY);
    cluster->attributeCount = 1;
    devPlugU16(&cluster->attributes[0], 0x0000, DEV_ZCL_UINT16, 0);

    cluster = devPlugCluster(profile, DEV_CLUSTER_GROUPS);
    cluster->attributeCount = 1;
    devPlugU8(&cluster->attributes[0], 0x0000, DEV_ZCL_BITMAP8, 0x00);

    /* advertised, so they answer as clusters it has; their attributes are not modelled */
    devPlugCluster(profile, DEV_CLUSTER_SCENES);
    devPlugCluster(profile, DEV_CLUSTER_DIAGNOSTICS);
    devPlugCluster(profile, 0xfc10);
    devPlugCluster(profile, 0xfc07);

    cluster = devPlugCluster(profile, DEV_CLUSTER_ON_OFF);
    cluster->attributeCount = 2;
    devPlugU8(&cluster->attributes[0], DEV_ATTR_ON_OFF, DEV_ZCL_BOOLEAN, 1);
    devPlugU8(&cluster->attributes[1], 0x4003, DEV_ZCL_ENUM8, DEV_PLUG_STARTUP_PREVIOUS);

    cluster = devPlugCluster(profile, DEV_CLUSTER_METERING);
    cluster->attributeCount = 1;
    Dev_InitAttribute(&cluster->attributes[0], 0x0000, DEV_ZCL_UINT48, summation, sizeof(summation));

    cluster = devPlugCluster(profile, DEV_CLUSTER_ELECTRICAL);
    cluster->attributeCount = 4;
    devPlugU16(&cluster->attributes[0], DEV_ATTR_RMS_VOLTAGE, DEV_ZCL_UINT16, DEV_PLUG_VOLTAGE);
    devPlugU16(&cluster->attributes[1], DEV_ATTR_RMS_CURRENT, DEV_ZCL_UINT16, DEV_PLUG_CURRENT_MA);
    devPlugU16(&cluster->attributes[2], DEV_ATTR_ACTIVE_POWER, DEV_ZCL_INT16, DEV_PLUG_POWER);
    devPlugU16(&cluster->attributes[3], DEV_ATTR_POWER_DIVISOR, DEV_ZCL_UINT16, DEV_PLUG_DIVISOR);
}
