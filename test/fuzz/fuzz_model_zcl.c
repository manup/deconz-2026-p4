/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A Read Attributes Response over any octets, its header and its records.

   Held: an accepted header's payload starts inside the frame; accepted records are no
   more than room for, each value within MODEL_ZCL_VALUE_MAX, of the length its type
   gives, and together they are exactly the payload, record by record; a refusal
   writes no count; a string record's text is terminated within the room given. The
   same octets read as a report's or a response's attributes, one by one: each record
   moves on and ends inside the frame, its value of the length its type gives. Read as
   a Read Reporting Configuration Response, its records are no more than asked for and
   lie inside the payload record by record. The octets read as a character string give
   text that is well-formed UTF-8 without a NUL, within MODEL_ZCL_TEXT_MAX, or are
   refused exactly when they are longer than legacy reads. A Xiaomi special report's
   element, when one is found, is the tag asked, its value inside the payload. */

#include <string.h>
#include "fuzz.h"
#include "model_zcl.h"
#include "dc_str.h"

#define FUZZ_ZCL_MAX 128

static void fuzzReporting(const uint8_t *payload, uint32_t length)
{
    ModelZclReporting records[MODEL_ZCL_REPORTING_MAX];
    uint32_t consumed = 0;
    uint32_t count;
    uint32_t i;

    count = ModelZcl_ParseReportingConfig(payload, length, records, MODEL_ZCL_REPORTING_MAX);
    FUZZ_REQUIRE(count <= MODEL_ZCL_REPORTING_MAX);

    for (i = 0; i < count; i++)
    {
        consumed += 4;

        if (records[i].status == MODEL_ZCL_SUCCESS)
            consumed += 5 + ModelZcl_ChangeLength(records[i].type);
        else
            FUZZ_REQUIRE(records[i].type == 0 && records[i].change == 0);

        FUZZ_REQUIRE(ModelZcl_ChangeLength(records[i].type) <= 8);
    }

    FUZZ_REQUIRE(consumed <= length);
}

static void fuzzAttributes(const uint8_t *payload, uint32_t length, int isReadResponse)
{
    ModelZclAttribute attribute;
    uint32_t offset = 0;
    uint32_t before;
    DcStatus status;

    for (;;)
    {
        before = offset;
        status = ModelZcl_NextAttribute(payload, length, isReadResponse, &offset, &attribute);

        if (status != DC_OK)
        {
            FUZZ_REQUIRE((status == DC_ERR_NOT_FOUND && offset == length) || status == DC_ERR_INVALID);
            FUZZ_REQUIRE(offset == before);
            return;
        }

        FUZZ_REQUIRE(offset > before && offset <= length);

        if (attribute.status == MODEL_ZCL_SUCCESS)
            FUZZ_REQUIRE(attribute.value == payload + offset - attribute.length &&
                         attribute.length == ModelZcl_ValueLength(attribute.type, attribute.value, attribute.length));
    }
}

/* the first octet the tag, the rest a special report's payload */
static void fuzzXiaomiTag(const uint8_t *octets, uint32_t length)
{
    ModelZclAttribute attribute;

    if (length == 0 || ModelZcl_XiaomiTag(octets + 1, length - 1, octets[0], &attribute) != DC_OK)
        return;

    FUZZ_REQUIRE(attribute.attributeId == octets[0] && attribute.length >= 1 && attribute.value > octets + 1 &&
                 attribute.value + attribute.length <= octets + length);
}

static void fuzzStringText(const uint8_t *octets, uint32_t length)
{
    char text[MODEL_ZCL_TEXT_MAX];
    uint32_t written = 0xffffffffu;
    uint32_t at = 0;
    DcStatus status = ModelZcl_StringText(octets, length, text, sizeof(text), &written);
    int isWhole;

    if (length > MODEL_ZCL_STRING_READ_MAX)
    {
        FUZZ_REQUIRE(status == DC_ERR_INVALID);
        return;
    }

    FUZZ_REQUIRE(status == DC_OK && written < sizeof(text) && text[written] == '\0' && strlen(text) == written);

    while (at < written)
    {
        at += DcStr_Utf8Sequence(DcStr_Make(text, written), at, &isWhole);
        FUZZ_REQUIRE(isWhole);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ModelZclRecord records[MODEL_ZCL_RECORD_MAX];
    ModelZclHeader header;
    uint8_t asdu[FUZZ_ZCL_MAX];
    char text[8];
    uint32_t length = (uint32_t)size;
    uint32_t count = 0xffffffffu;
    uint32_t consumed = 0;
    uint32_t i;

    if (length > FUZZ_ZCL_MAX)
        length = FUZZ_ZCL_MAX;

    memcpy(asdu, data, length);

    if (ModelZcl_ParseHeader(asdu, length, &header) == DC_OK)
        FUZZ_REQUIRE(header.payloadOffset <= length);

    fuzzAttributes(asdu, length, 0);
    fuzzAttributes(asdu, length, 1);
    fuzzReporting(asdu, length);
    fuzzStringText(data, (uint32_t)size);
    fuzzXiaomiTag(asdu, length);

    if (ModelZcl_ParseReadResponse(asdu, length, records, MODEL_ZCL_RECORD_MAX, &count) != DC_OK)
    {
        FUZZ_REQUIRE(count == 0xffffffffu);
        return 0;
    }

    FUZZ_REQUIRE(count <= MODEL_ZCL_RECORD_MAX);

    for (i = 0; i < count; i++)
    {
        consumed += 3;

        if (records[i].status == MODEL_ZCL_SUCCESS)
        {
            FUZZ_REQUIRE(records[i].length >= 1 && records[i].length <= MODEL_ZCL_VALUE_MAX);
            FUZZ_REQUIRE(records[i].length ==
                         ModelZcl_ValueLength(records[i].type, records[i].value, records[i].length));
            consumed += 1 + records[i].length;
        }

        if (ModelZcl_StringOf(&records[i], text, sizeof(text)))
            FUZZ_REQUIRE(memchr(text, '\0', sizeof(text)) != 0);
    }

    FUZZ_REQUIRE(consumed == length);
    return 0;
}
