/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The zigbee actor's message readers over any bytes, the first byte choosing which and
   how: its low three bits the message, its top bit raw bytes (0) or a message
   written from the input's bytes and then damaged as they say (1): truncated,
   octets changed. The second way reaches past the first field even in replay.

   Held: a reader never reads past the message; what one accepts is in range (an
   ASDU no longer than ZIGBEE_ASDU_MAX, enums among their values); and what it accepts
   writes back and reads again to the same record. */

#include "dc_mem.h"
#include "actor/message_rw.h"
#include "fuzz.h"
#include "zigbee_msg.h"

#define FUZZ_MSG_MAX 512
#define FUZZ_KINDS 10

typedef union FuzzRecord
{
    ZigbeeApsDataRequest request;
    ZigbeeInfo info;
    ZigbeeApsDataConfirm confirm;
    ZigbeeApsDataIndication indication;
    ZigbeeDeviceAnnce joined;
    ZigbeeLeft left;
    ZigbeeAddressChange address;
    ZigbeePolled polled;
    ZigbeePermitJoin permit;
    ZigbeePermitJoining joining;
} FuzzRecord;

static uint8_t s_in[FUZZ_MSG_MAX];
static uint8_t s_out[FUZZ_MSG_MAX];

static DcStatus fuzzRead(uint8_t kind, struct am_message *msg, FuzzRecord *record)
{
    switch (kind % FUZZ_KINDS)
    {
    case 0:
        return ZigbeeMsg_GetApsDataRequest(msg, &record->request);

    case 1:
        return ZigbeeMsg_GetState(msg, &record->info);

    case 2:
        return ZigbeeMsg_GetApsDataConfirm(msg, &record->confirm);

    case 3:
        return ZigbeeMsg_GetApsDataIndication(msg, &record->indication);

    case 4:
        return ZigbeeMsg_GetDeviceAnnce(msg, &record->joined);

    case 5:
        return ZigbeeMsg_GetLeft(msg, &record->left);

    case 6:
        return ZigbeeMsg_GetAddress(msg, &record->address);

    case 7:
        return ZigbeeMsg_GetPolled(msg, &record->polled);

    case 8:
        return ZigbeeMsg_GetPermitJoin(msg, &record->permit);

    default:
        return ZigbeeMsg_GetPermitJoining(msg, &record->joining);
    }
}

static void fuzzWrite(uint8_t kind, struct am_message *msg, const FuzzRecord *record)
{
    switch (kind % FUZZ_KINDS)
    {
    case 0:
        ZigbeeMsg_PutApsDataRequest(msg, &record->request);
        break;

    case 1:
        ZigbeeMsg_PutState(msg, &record->info);
        break;

    case 2:
        ZigbeeMsg_PutApsDataConfirm(msg, &record->confirm);
        break;

    case 3:
        ZigbeeMsg_PutApsDataIndication(msg, &record->indication);
        break;

    case 4:
        ZigbeeMsg_PutDeviceAnnce(msg, &record->joined);
        break;

    case 5:
        ZigbeeMsg_PutLeft(msg, &record->left);
        break;

    case 6:
        ZigbeeMsg_PutAddress(msg, &record->address);
        break;

    case 7:
        ZigbeeMsg_PutPolled(msg, &record->polled);
        break;

    case 8:
        ZigbeeMsg_PutPermitJoin(msg, &record->permit);
        break;

    default:
        ZigbeeMsg_PutPermitJoining(msg, &record->joining);
        break;
    }
}

/* Lengths within the record's buffer and enums among their values, so that the
   message written is valid and only the damage decides whether it reads. */
static void fuzzNormalise(uint8_t kind, FuzzRecord *record)
{
    switch (kind % FUZZ_KINDS)
    {
    case 0:
        record->request.asduLength = (uint16_t)(record->request.asduLength % (ZIGBEE_ASDU_MAX + 1));
        record->request.dstAddrMode = (uint8_t)(ZIGBEE_ADDR_MODE_GROUP + record->request.dstAddrMode % 3);
        break;

    case 1:
        record->info.state = (ZigbeeState)((uint32_t)record->info.state % (ZIGBEE_STATE_SCANNING + 1));
        break;

    case 2:
        record->confirm.status = (uint8_t)(record->confirm.status % (ZIGBEE_CONFIRM_INVALID + 1));
        break;

    case 3:
        record->indication.asduLength = (uint16_t)(record->indication.asduLength % (ZIGBEE_ASDU_MAX + 1));
        break;

    case 5:
        record->left.rejoin = record->left.rejoin & 1;
        record->left.reported = record->left.reported & 1;
        break;

    case 6:
        record->address.reason = (uint8_t)(ZIGBEE_ADDRESS_LEARNED + record->address.reason % 3);
        break;

    case 7:
        record->polled.framePending = record->polled.framePending & 1;
        break;

    default:
        break;
    }
}

/* A valid message of kind from the input's bytes, then damaged as they say; its length. */
static uint32_t fuzzBuild(uint8_t kind, FuzzInput *in)
{
    struct am_message msg;
    FuzzRecord record;
    uint8_t *raw = (uint8_t *)&record;
    uint32_t len;
    uint32_t i;
    uint8_t changes;

    for (i = 0; i < sizeof(record); i++)
        raw[i] = Fuzz_Byte(in);

    fuzzNormalise(kind, &record);

    AM_MessageInit(&msg, sizeof(s_in), s_in);
    fuzzWrite(kind, &msg, &record);
    len = msg.pos;

    if (Fuzz_Byte(in) & 1)
        len = Fuzz_Byte(in) % (len + 1);

    changes = Fuzz_Byte(in) % 4;

    for (i = 0; i < changes && len != 0; i++)
        s_in[Fuzz_Byte(in) % len] = Fuzz_Byte(in);

    return len;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    struct am_message msg;
    FuzzRecord first;
    FuzzRecord second;
    FuzzInput in;
    uint8_t kind;
    uint32_t len;

    if (size == 0 || size > FUZZ_MSG_MAX + 1)
        return 0;

    kind = data[0];

    if (kind & 0x80)
    {
        Fuzz_Begin(&in, data + 1, size - 1);
        len = fuzzBuild(kind, &in);
    }
    else
    {
        len = (uint32_t)size - 1;
        Dc_memcpy(s_in, data + 1, len);
    }

    AM_MessageInit(&msg, len, s_in);
    Dc_memset(&first, 0, sizeof(first));

    if (fuzzRead(kind, &msg, &first) != DC_OK)
        return 0;

    FUZZ_REQUIRE(msg.pos == len);

    if (kind % FUZZ_KINDS == 0)
        FUZZ_REQUIRE(first.request.asduLength <= ZIGBEE_ASDU_MAX);

    if (kind % FUZZ_KINDS == 3)
        FUZZ_REQUIRE(first.indication.asduLength <= ZIGBEE_ASDU_MAX);

    AM_MessageInit(&msg, sizeof(s_out), s_out);
    fuzzWrite(kind, &msg, &first);
    FUZZ_REQUIRE(msg.status == AM_MSG_STATUS_OK);
    AM_MessageInit(&msg, msg.pos, s_out);
    Dc_memset(&second, 0, sizeof(second));
    FUZZ_REQUIRE(fuzzRead(kind, &msg, &second) == DC_OK);
    FUZZ_REQUIRE(Dc_memcmp(&first, &second, sizeof(first)) == 0);
    return 0;
}
