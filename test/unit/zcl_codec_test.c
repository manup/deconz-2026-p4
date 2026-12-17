/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zcl/zcl_codec: the frame's header, a Read Attributes command and the records
   of its response, by Table 2-18's lengths; Configure Reporting and Read Reporting
   Configuration, written here as the octets 2.5.7 to 2.5.10 give; the Default Response
   a frame received is due, each of 2.5.12.2's criteria, and its octets. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "zcl_codec.h"
#include "dc_mem.h"

static void testHeader(void)
{
    static const uint8_t plain[] = { 0x18, 0x10, 0x01 };
    static const uint8_t vendor[] = { 0x1c, 0x89, 0x11, 0x10, 0x01 };
    ZclCodecHeader header;

    CHECK(ZclCodec_ParseHeader(plain, sizeof(plain), &header) == DC_OK && header.sequence == 0x10 &&
          header.command == 0x01 && header.payloadOffset == 3, "a header is its frame control, sequence and command");
    CHECK(ZclCodec_ParseHeader(vendor, sizeof(vendor), &header) == DC_OK && header.manufacturerCode == 0x1189 &&
          header.sequence == 0x10 && header.payloadOffset == 5, "with a manufacturer code when its bit is set");
    CHECK(ZclCodec_ParseHeader(vendor, 4, &header) == DC_ERR_INVALID, "a manufacturer bit without the code is refused");
    CHECK(ZclCodec_ParseHeader(plain, 2, &header) == DC_ERR_INVALID, "and a frame shorter than a header");
}

static void testReadAttributes(void)
{
    static const uint16_t ids[] = { 0x0004, 0x0005 };
    static const uint8_t expected[] = { 0x00, 0x21, 0x00, 0x04, 0x00, 0x05, 0x00 };
    uint8_t out[16];

    CHECK(ZclCodec_ReadAttributes(0x21, ids, 2, out, sizeof(out)) == sizeof(expected) &&
          Dc_memcmp(out, expected, sizeof(expected)) == 0, "a Read Attributes names each identifier, low octet first");
    CHECK(ZclCodec_ReadAttributes(0x21, ids, 2, out, 6) == 0, "and is not written into too little room");
}

static void testReadStatusRecord(void)
{
    static const uint8_t value[] = { 0x02 };
    static const uint8_t expected[] = { 0x00, 0x00, ZCL_STATUS_SUCCESS, ZCL_TYPE_UINT8, 0x02,
                                        0x00, 0xf0, ZCL_STATUS_UNSUPPORTED_ATTRIBUTE };
    uint8_t out[16];
    U_BStream bs;

    U_bstream_init(&bs, out, sizeof(out));
    ZclCodec_PutReadStatusRecord(&bs, ZCL_ATTR_BASIC_ZCL_VERSION, ZCL_TYPE_UINT8, value, 1);
    ZclCodec_PutReadStatusRecord(&bs, 0xf000, 0, 0, 0);
    CHECK(bs.status == U_BSTREAM_OK && bs.pos == sizeof(expected) && Dc_memcmp(out, expected, sizeof(expected)) == 0,
          "a record of its attribute, SUCCESS, type and value; an attribute not served, its status alone");
}

static void testUnsigned(void)
{
    static const uint8_t octets[] = { 0x2e, 0x11, 0x00, 0x01, 0xef, 0xcd, 0xab, 0x89 };

    CHECK(ZclCodec_Unsigned(octets, 2) == 0x112e && ZclCodec_Unsigned(octets, 4) == 0x0100112e &&
              ZclCodec_Unsigned(octets, 8) == 0x89abcdef0100112eull && ZclCodec_Unsigned(octets, 0) == 0,
          "an unsigned integer, low octet first, of every length");
}

static void testWrite(void)
{
    static const uint8_t startup[] = { 0x10, 0x07, 0x02, 0x03, 0x40, 0x30, 0x00 };
    static const uint8_t mfWrite[] = { 0x14, 0x5e, 0x11, 0x07, 0x02, 0x08, 0x00, 0x21, 0x34, 0x12 };
    static const uint8_t allWritten[] = { 0x00 };
    static const uint8_t records[] = { 0x86, 0x01, 0x00, 0x87, 0x03, 0x40 };
    uint8_t value[8];
    uint8_t out[16];
    uint8_t status = 0xff;
    uint32_t length;

    length = ZclCodec_EncodeInteger(0x30, 0, value, sizeof(value));
    CHECK(length == 1 && ZclCodec_WriteAttribute(0x07, 0, 0x4003, 0x30, value, length, out, sizeof(out)) ==
          sizeof(startup) && Dc_memcmp(out, startup, sizeof(startup)) == 0,
          "StartUpOnOff written as deCONZ v2 writes it: no default response, the record's identifier, type, value");
    length = ZclCodec_EncodeInteger(0x21, 0x1234, value, sizeof(value));
    CHECK(length == 2 && ZclCodec_WriteAttribute(0x07, 0x115e, 0x0008, 0x21, value, length, out, sizeof(out)) ==
          sizeof(mfWrite) && Dc_memcmp(out, mfWrite, sizeof(mfWrite)) == 0,
          "a manufacturer's: its code after the frame control");
    CHECK(ZclCodec_WriteAttribute(0x07, 0, 0x4003, 0x30, value, 1, out, 6) == 0, "not into too little room");
    {
        static const uint8_t toggle[] = { 0x11, 0x09, 0x02 };
        static const uint8_t mfCommand[] = { 0x15, 0x34, 0x12, 0x09, 0xc0, 0x01, 0x02 };

        CHECK(ZclCodec_Command(0x11, 0, 0x09, 0x02, 0, 0, out, sizeof(out)) == sizeof(toggle) &&
              Dc_memcmp(out, toggle, sizeof(toggle)) == 0, "a Toggle as deCONZ v2 sends a command: no payload");
        CHECK(ZclCodec_Command(0x15, 0x1234, 0x09, 0xc0, (const uint8_t *)"\x01\x02", 2, out, sizeof(out)) ==
              sizeof(mfCommand) && Dc_memcmp(out, mfCommand, sizeof(mfCommand)) == 0,
              "a manufacturer's command, its code and its payload");
    }

    CHECK(ZclCodec_EncodeInteger(0x10, 1, value, sizeof(value)) == 1 && value[0] == 1, "a boolean");
    CHECK(ZclCodec_EncodeInteger(0x10, 2, value, sizeof(value)) == 0, "2 is none");
    CHECK(ZclCodec_EncodeInteger(0x20, 255, value, sizeof(value)) == 1 &&
          ZclCodec_EncodeInteger(0x20, 256, value, sizeof(value)) == 0 &&
          ZclCodec_EncodeInteger(0x20, -1, value, sizeof(value)) == 0, "a uint8 holds 0 to 255, nothing is cut");
    CHECK(ZclCodec_EncodeInteger(0x29, -2, value, sizeof(value)) == 2 && value[0] == 0xfe && value[1] == 0xff &&
          ZclCodec_EncodeInteger(0x29, 32768, value, sizeof(value)) == 0, "an int16, low octet first");
    CHECK(ZclCodec_EncodeInteger(0x25, 0x010203040506, value, sizeof(value)) == 6 && value[5] == 0x01,
          "a uint48");
    CHECK(ZclCodec_EncodeInteger(0x31, 0x1234, value, sizeof(value)) == 2, "an enum16");
    CHECK(ZclCodec_EncodeInteger(0x39, 1, value, sizeof(value)) == 0, "a float is not an integer");
    CHECK(ZclCodec_EncodeString("abc", 3, value, sizeof(value)) == 4 && value[0] == 3 && value[3] == 'c',
          "a character string, its length first");
    CHECK(ZclCodec_EncodeString("abcdefgh", 8, value, sizeof(value)) == 0, "not into too little room");

    CHECK(ZclCodec_ParseWriteAttributesRsp(allWritten, 1, 0x4003, &status) == DC_OK && status == 0x00,
          "all written: one SUCCESS for every attribute");
    CHECK(ZclCodec_ParseWriteAttributesRsp(records, sizeof(records), 0x4003, &status) == DC_OK && status == 0x87,
          "else each failure a record");
    CHECK(ZclCodec_ParseWriteAttributesRsp(records, sizeof(records), 0x0002, &status) == DC_ERR_NOT_FOUND,
          "one it names not");
    CHECK(ZclCodec_ParseWriteAttributesRsp(records, 5, 0x0002, &status) == DC_ERR_INVALID &&
          ZclCodec_ParseWriteAttributesRsp(records, 0, 0x0001, &status) == DC_ERR_INVALID, "one cut short");
}

static void testReadResponse(void)
{
    static const uint8_t plug[] = {
        0x04, 0x00, 0x00, 0x42, 0x08, 'L', 'E', 'D', 'V', 'A', 'N', 'C', 'E',
        0x05, 0x00, 0x00, 0x42, 0x0c, 'P', 'L', 'U', 'G', ' ', 'E', 'U', ' ', 'E', 'M', ' ', 'T',
        0x34, 0x12, 0x86,
        0x00, 0x00, 0x00, 0x20, 0x03,
        0x0b, 0x05, 0x00, 0x29, 0x28, 0x00
    };
    static const uint8_t cut[] = { 0x04, 0x00, 0x00, 0x42, 0x08, 'L', 'E', 'D' };
    static const uint8_t unknownType[] = { 0x04, 0x00, 0x00, 0x48, 0x01, 0x02 };
    ZclCodecRecord records[ZCL_CODEC_RECORD_MAX];
    char text[33];
    uint32_t count = 0;

    CHECK(ZclCodec_ParseReadResponse(plug, sizeof(plug), records, ZCL_CODEC_RECORD_MAX, &count) == DC_OK && count == 5,
          "the plug's answer holds five records");
    CHECK(ZclCodec_StringOf(&records[0], text, sizeof(text)) && Dc_streq(text, "LEDVANCE"), "its manufacturer");
    CHECK(ZclCodec_StringOf(&records[1], text, sizeof(text)) && Dc_streq(text, "PLUG EU EM T"), "its model");
    CHECK(records[2].attributeId == 0x1234 && records[2].status == 0x86, "an attribute it lacks, with no value");
    CHECK(records[3].type == 0x20 && records[3].length == 1 && records[3].value[0] == 0x03, "a uint8");
    CHECK(records[4].type == 0x29 && records[4].length == 2 && records[4].value[0] == 0x28, "and an int16");
    CHECK(!ZclCodec_StringOf(&records[0], text, 4) && text[0] == '\0', "a string that does not fit is refused, never cut");
    CHECK(!ZclCodec_StringOf(&records[3], text, sizeof(text)), "a number is no string");

    CHECK(ZclCodec_ParseReadResponse(cut, sizeof(cut), records, ZCL_CODEC_RECORD_MAX, &count) == DC_ERR_INVALID,
          "a string longer than the octets is refused");
    CHECK(ZclCodec_ParseReadResponse(unknownType, sizeof(unknownType), records, ZCL_CODEC_RECORD_MAX, &count) ==
          DC_ERR_INVALID, "and a type whose length is not known (an array)");
    CHECK(ZclCodec_ParseReadResponse(plug, sizeof(plug), records, 4, &count) == DC_ERR_NO_SPACE,
          "more records than room is refused");
}

static void testValueLengths(void)
{
    static const uint8_t invalidString[] = { 0xff };
    static const uint8_t longString[] = { 0x03, 0x00, 'a', 'b', 'c' };
    static const uint8_t eight[8] = { 0 };

    CHECK(ZclCodec_ValueLength(0x25, eight, 8) == 6, "a uint48 is six octets");
    CHECK(ZclCodec_ValueLength(0x31, eight, 8) == 2, "an enum16 two");
    CHECK(ZclCodec_ValueLength(0xf0, eight, 8) == 8, "an IEEE address eight");
    CHECK(ZclCodec_ValueLength(0x42, invalidString, 1) == 1, "a string of no value is its length octet only");
    CHECK(ZclCodec_ValueLength(0x44, longString, 5) == 5, "a long string has a two-octet length");
    CHECK(ZclCodec_ValueLength(0x25, eight, 5) == 0, "a value cut short has no length");
}

static void testReporting(void)
{
    static const uint16_t ids[] = { 0x0505, 0x0508 };
    static const uint8_t readPlain[] = { 0x10, 0x51, 0x08, 0x00, 0x05, 0x05, 0x00, 0x08, 0x05 };
    static const uint8_t readVendor[] = { 0x14, 0x5f, 0x11, 0x52, 0x08, 0x00, 0x05, 0x05 };
    /* On/Off's boolean, which has no change, and metering's 48-bit summation, which has six octets */
    static const uint8_t configure[] = { 0x10, 0x53, 0x06,
                                         0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x2c, 0x01,
                                         0x00, 0x00, 0x00, 0x25, 0x01, 0x00, 0x2c, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00,
                                         0x00 };
    /* SUCCESS with a 16-bit change, then a failed record of status and identifier only */
    static const uint8_t response[] = { 0x00, 0x00, 0x05, 0x05, 0x21, 0x01, 0x00, 0x2c, 0x01, 0x0a, 0x00,
                                        0x8b, 0x00, 0x08, 0x05 };
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX + 1];
    uint8_t out[64];

    CHECK(ZclCodec_ChangeLength(0x10) == 0 && ZclCodec_ChangeLength(0x18) == 0 && ZclCodec_ChangeLength(0x30) == 0 &&
          ZclCodec_ChangeLength(0x42) == 0, "a boolean, bitmap, enumeration and string have no reportable change");
    CHECK(ZclCodec_ChangeLength(0x20) == 1 && ZclCodec_ChangeLength(0x25) == 6 && ZclCodec_ChangeLength(0x29) == 2 &&
          ZclCodec_ChangeLength(0x2f) == 8 && ZclCodec_ChangeLength(0x38) == 2 && ZclCodec_ChangeLength(0x39) == 4 &&
          ZclCodec_ChangeLength(0x3a) == 8 && ZclCodec_ChangeLength(0xe2) == 4,
          "the integers, floats and times have one of their own length, as deCONZ v2's analog types");

    CHECK(ZclCodec_ReadReportingConfig(0x51, 0, ids, 2, out, sizeof(out)) == sizeof(readPlain) &&
              Dc_memcmp(out, readPlain, sizeof(readPlain)) == 0,
          "a Read Reporting Configuration asks no default response, a direction and identifier a record");
    CHECK(ZclCodec_ReadReportingConfig(0x52, 0x115f, ids, 1, out, sizeof(out)) == sizeof(readVendor) &&
              Dc_memcmp(out, readVendor, sizeof(readVendor)) == 0,
          "with a manufacturer's code, its frame says so");
    CHECK(ZclCodec_ReadReportingConfig(0x51, 0, ids, 2, out, 8) == 0, "neither is written into too little room");

    Dc_memset(records, 0, sizeof(records));
    records[0].attributeId = 0x0000;
    records[0].type = 0x10;
    records[0].minInterval = 1;
    records[0].maxInterval = 300;
    records[0].change = 0xff;
    records[1].attributeId = 0x0000;
    records[1].type = 0x25;
    records[1].minInterval = 1;
    records[1].maxInterval = 300;
    records[1].change = 1;
    CHECK(ZclCodec_ConfigureReporting(0x53, 0, records, 2, out, sizeof(out)) == sizeof(configure) &&
              Dc_memcmp(out, configure, sizeof(configure)) == 0,
          "a Configure Reporting record: direction, identifier, type, intervals, and a change only where the type has one");
    CHECK(ZclCodec_ConfigureReporting(0x53, 0, records, 2, out, sizeof(configure) - 1) == 0, "nor this");
    CHECK(ZclCodec_ConfigureReporting(0x53, 0, records, ZCL_CODEC_REPORTING_MAX + 1, out, sizeof(out)) == 0,
          "and no frame takes more records than deCONZ v2's six");

    CHECK(ZclCodec_ParseReadReportingConfigRsp(response, sizeof(response), records, ZCL_CODEC_REPORTING_MAX) == 2,
          "a Read Reporting Configuration Response's records are read");
    CHECK(records[0].status == 0 && records[0].attributeId == 0x0505 && records[0].type == 0x21 &&
          records[0].minInterval == 1 && records[0].maxInterval == 300 && records[0].change == 10,
          "a configured one with its type, intervals and change");
    CHECK(records[1].status == 0x8b && records[1].attributeId == 0x0508 && records[1].type == 0,
          "a failed one with its status and identifier alone");
    CHECK(ZclCodec_ParseReadReportingConfigRsp(response, 10, records, ZCL_CODEC_REPORTING_MAX) == 0,
          "one cut short in its change is not counted, and ends the list");
    CHECK(ZclCodec_ParseReadReportingConfigRsp(response, sizeof(response), records, 1) == 1, "nor are more than asked kept");
}

static uint32_t testHex(const char *hex, uint8_t *out, uint32_t max)
{
    uint32_t count = 0;
    unsigned value;

    while (count < max && strchr("0123456789abcdef", hex[0]) && hex[0] && strchr("0123456789abcdef", hex[1]) &&
           hex[1] && sscanf(hex, "%2x", &value) == 1)
    {
        out[count] = (uint8_t)value;
        count++;
        hex += 2;
    }

    return count;
}

static ZclCodecHeader testReceived(uint8_t frameControl, uint16_t mf, uint8_t sequence, uint8_t command)
{
    ZclCodecHeader header;

    Dc_memset(&header, 0, sizeof(header));
    header.frameControl = frameControl;
    header.manufacturerCode = mf;
    header.sequence = sequence;
    header.command = command;
    return header;
}

static int testDue(ZclCodecHeader header, ZclCodecHandling handling, int isServed, int isAnyEndpoint, int expected)
{
    uint8_t status = 0xee;

    if (!ZclCodec_DefaultStatus(&header, handling, isServed, isAnyEndpoint, &status))
        return expected < 0;

    return expected == status;
}

/* 2.5.12.2: SUCCESS to a frame taken while its default response is enabled, an error even
   when it is disabled; none to a Default Response, a frame answered otherwise, or an error
   to the broadcast endpoint. */
static void testDefaultStatus(void)
{
    const uint8_t report = 0x18;            /* general, server to client, default response disabled */
    const uint8_t reportAsking = 0x08;      /* the same, a default response asked for */
    const uint8_t command = 0x09;           /* the cluster's, server to client, asked for */
    const uint8_t commandQuiet = 0x19;
    const uint8_t toServer = 0x00;          /* general, client to server, asked for */
    const uint8_t clusterToServer = 0x11;   /* the cluster's, client to server, disabled */

    CHECK(testDue(testReceived(reportAsking, 0, 1, ZCL_CMD_REPORT_ATTRIBUTES), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x00),
          "a report asking for one: SUCCESS, as every client takes reports");
    CHECK(testDue(testReceived(report, 0, 1, ZCL_CMD_REPORT_ATTRIBUTES), ZCL_CODEC_NOT_PROCESSED, 0, 0, -1),
          "a report with it disabled: none");
    CHECK(testDue(testReceived(reportAsking, 0, 1, ZCL_CMD_READ_ATTRIBUTES_RESPONSE), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x00) &&
              testDue(testReceived(reportAsking, 0, 1, ZCL_CMD_WRITE_ATTRIBUTES_RESPONSE), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x00) &&
              testDue(testReceived(reportAsking, 0, 1, ZCL_CMD_CONFIGURE_REPORTING_RESPONSE), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x00) &&
              testDue(testReceived(reportAsking, 0, 1, ZCL_CMD_READ_REPORTING_CONFIGURATION_RESPONSE), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x00),
          "the responses a client receives, asking for one: SUCCESS, responses included as 2.5.12.2 says");
    CHECK(testDue(testReceived(reportAsking, 0, 1, ZCL_CMD_DEFAULT_RESPONSE), ZCL_CODEC_NOT_PROCESSED, 0, 0, -1),
          "never to a Default Response");
    CHECK(testDue(testReceived(command, 0, 1, 0x00), ZCL_CODEC_PROCESSED, 0, 0, 0x00),
          "a cluster command an item took, asking: SUCCESS");
    CHECK(testDue(testReceived(commandQuiet, 0, 1, 0x00), ZCL_CODEC_PROCESSED, 0, 0, -1), "the same disabled: none");
    CHECK(testDue(testReceived(command, 0, 1, 0x00), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x81) &&
              testDue(testReceived(commandQuiet, 0, 1, 0x00), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x81),
          "one nothing took: UNSUP_COMMAND, whether disabled or not, as an error is always answered");
    CHECK(testDue(testReceived(command, 0, 1, 0x00), ZCL_CODEC_RESPONDED, 0, 0, -1),
          "one answered by another command of its sequence number: none");
    CHECK(testDue(testReceived(clusterToServer, 0, 1, 0x01), ZCL_CODEC_MALFORMED, 1, 0, 0x80),
          "one of fields wrong: MALFORMED_COMMAND");
    CHECK(testDue(testReceived(toServer, 0, 1, ZCL_CMD_READ_ATTRIBUTES), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0xc3),
          "a Read Attributes to a cluster the endpoint does not serve (Time, say): UNSUPPORTED_CLUSTER");
    CHECK(testDue(testReceived(toServer, 0, 1, ZCL_CMD_READ_ATTRIBUTES), ZCL_CODEC_NOT_PROCESSED, 1, 0, 0x81),
          "to one it serves but not that command (Basic's read): UNSUP_COMMAND");
    CHECK(testDue(testReceived(command, 0, 1, 0x00), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x81),
          "a server's frame never draws UNSUPPORTED_CLUSTER: the coordinator is the client of every cluster");
    CHECK(testDue(testReceived(command | 0x04, 0x115f, 1, 0x00), ZCL_CODEC_NOT_PROCESSED, 0, 0, 0x81),
          "a manufacturer's command nothing took: UNSUP_COMMAND, R8's for the deprecated manufacturer statuses");
    CHECK(testDue(testReceived(command, 0, 1, 0x00), ZCL_CODEC_NOT_PROCESSED, 0, 1, -1) &&
              testDue(testReceived(reportAsking, 0, 1, ZCL_CMD_REPORT_ATTRIBUTES), ZCL_CODEC_NOT_PROCESSED, 0, 1, 0x00),
          "to the broadcast endpoint: no error, a SUCCESS still");
}

/* 2.5.12.1: the direction turned, its own default response disabled, the manufacturer's code kept. */
static void testDefaultResponse(void)
{
    static const uint8_t toServer[] = { 0x10, 0x42, 0x0b, 0x0a, 0x00 };
    static const uint8_t toClient[] = { 0x1c, 0x5f, 0x11, 0x07, 0x0b, 0x02, 0x81 };
    ZclCodecHeader header;
    uint8_t out[16];
    uint32_t length;

    header = testReceived(0x08, 0, 0x42, ZCL_CMD_REPORT_ATTRIBUTES);
    length = ZclCodec_DefaultResponse(&header, ZCL_STATUS_SUCCESS, out, sizeof(out));
    CHECK(length == sizeof(toServer) && memcmp(out, toServer, length) == 0,
          "to a server's report: client to server, disabled, its sequence, the command and SUCCESS");
    header = testReceived(0x05, 0x115f, 0x07, 0x02);
    length = ZclCodec_DefaultResponse(&header, ZCL_STATUS_UNSUP_COMMAND, out, sizeof(out));
    CHECK(length == sizeof(toClient) && memcmp(out, toClient, length) == 0,
          "to a client's manufacturer command: server to client, its code, UNSUP_COMMAND");
    CHECK(ZclCodec_DefaultResponse(&header, ZCL_STATUS_SUCCESS, out, 6) == 0, "too little room: none");
}

/* every case of test/fixtures/zcl as deCONZ v2 on Qt 6 answers it */
static void testStringTexts(const char *casesPath, const char *expectedPath, int isOctets)
{
    char line[1024];
    char expected[2 * ZCL_CODEC_OCTET_TEXT_MAX + 16];
    char text[ZCL_CODEC_OCTET_TEXT_MAX];
    char hex[2 * ZCL_CODEC_OCTET_TEXT_MAX + 1];
    uint8_t octets[256];
    FILE *cases = fopen(casesPath, "r");
    FILE *answers = fopen(expectedPath, "r");
    uint32_t total = 0;
    uint32_t agreed = 0;
    uint32_t written;
    uint32_t count;
    uint32_t i;
    DcStatus status;

    CHECK(cases && answers, "the ZCL string fixtures are there");

    if (!cases || !answers)
        return;

    while (fgets(line, sizeof(line), cases))
    {
        if (line[0] == '#' || line[0] == '\n')
            continue;

        if (!fgets(expected, sizeof(expected), answers))
            break;

        expected[strcspn(expected, "\n")] = '\0';
        count = testHex(line, octets, sizeof(octets));
        if (isOctets)
            status = ZclCodec_OctetText(octets, count, text, sizeof(text), &written);
        else
            status = ZclCodec_StringText(octets, count, text, sizeof(text), &written);

        hex[0] = '\0';

        for (i = 0; status == DC_OK && i < written; i++)
            snprintf(hex + 2 * i, 3, "%02x", (unsigned)(uint8_t)text[i]);

        total++;

        if ((status == DC_ERR_INVALID && strcmp(expected, "none") == 0) ||
            (status == DC_OK && strncmp(expected, "text\t", 5) == 0 && strcmp(expected + 5, hex) == 0 &&
             strlen(text) == written))
            agreed++;
        else
            printf("  differs: %s    p4 %s, deCONZ v2 %s\n", line, hex, expected);
    }

    fclose(cases);
    fclose(answers);
    if (isOctets)
        CHECK(total > 350 && agreed == total, "every octet string becomes the text deCONZ v2's Attr.val holds");
    else
        CHECK(total > 400 && agreed == total, "every character string becomes the text deCONZ v2's Attr.val holds");
}

static void testGroupsAndScenes(void)
{
    static const uint8_t added[] = { 0x34, 0x12, 0x00 };
    static const uint8_t scene[] = { 0x34, 0x12, 0x07, 0x0a, 0x00, 0x00 };
    static const uint8_t groupRsp[] = { 0x8b, 0x34, 0x12 };
    static const uint8_t sceneRsp[] = { 0x00, 0x34, 0x12, 0x07 };
    static const uint8_t membership[] = { 0x05, 0x03, 0x01, 0x00, 0x02, 0x00, 0x03 };
    uint8_t out[8];
    uint16_t groups[4];
    uint16_t group = 0;
    uint8_t status = 0;
    uint8_t id = 0;

    CHECK(ZclCodec_AddGroup(0x1234, out, sizeof(out)) == sizeof(added) && Dc_memcmp(out, added, sizeof(added)) == 0,
          "an Add Group names the group, low octet first, and no name");
    CHECK(ZclCodec_RemoveGroup(0x1234, out, sizeof(out)) == 2 && ZclCodec_GetGroupMembership(out, sizeof(out)) == 1 &&
          out[0] == 0, "a Remove Group names the group; a Get Group Membership lists none, so asks for every one");
    CHECK(ZclCodec_AddScene(0x1234, 7, 10, out, sizeof(out)) == sizeof(scene) && Dc_memcmp(out, scene, sizeof(scene)) == 0,
          "an Add Scene names the group, the scene and its transition time, and no name");
    CHECK(ZclCodec_SceneOfGroup(0x1234, 7, out, sizeof(out)) == 3 && ZclCodec_SceneOfGroup(0x1234, 7, out, 2) == 0,
          "a scene of a group is three octets, not written into too little room");
    CHECK(ZclCodec_ParseGroupResponse(groupRsp, sizeof(groupRsp), &status, &group) == DC_OK && status == 0x8b &&
          group == 0x1234 && ZclCodec_ParseGroupResponse(groupRsp, 2, &status, &group) == DC_ERR_INVALID,
          "a group's response gives its status and group, a cut one refused");
    CHECK(ZclCodec_ParseRemoveSceneResponse(sceneRsp, sizeof(sceneRsp), &status, &group, &id) == DC_OK &&
          status == 0 && group == 0x1234 && id == 7 &&
          ZclCodec_ParseRemoveSceneResponse(sceneRsp, 3, &status, &group, &id) == DC_ERR_INVALID,
          "a Remove Scene Response gives its status, group and scene, a cut one refused");
    CHECK(ZclCodec_ParseGroupMembership(membership, sizeof(membership), groups, 4) == 2 && groups[0] == 1 &&
          groups[1] == 2, "a membership's whole groups are read, the one cut short not");
    CHECK(ZclCodec_ParseGroupMembership(membership, sizeof(membership), groups, 1) == 1,
          "and no more than there is room for");
}

int main(int argc, char **argv)
{
    testHeader();
    testGroupsAndScenes();
    testReadAttributes();
    testUnsigned();
    testReadStatusRecord();
    testWrite();
    testReadResponse();
    testValueLengths();
    testReporting();
    testDefaultStatus();
    testDefaultResponse();

    if (argc > 2)
        testStringTexts(argv[1], argv[2], 0);

    if (argc > 4)
        testStringTexts(argv[3], argv[4], 1);

    return Harness_Finish("unit.zcl_codec");
}
