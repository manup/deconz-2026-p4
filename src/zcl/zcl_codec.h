/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZCL_CODEC_H
#define ZCL_CODEC_H

/* The Cluster Library R8's frame (Figure 2-2), the Read Attributes command an
   interview sends (2.5.1) and the response it reads (2.5.2), with Table 2-18's data
   types to find where a value ends; and the reporting a binding asks for: Configure
   Reporting (2.5.7) and Read Reporting Configuration (2.5.9), with their responses; and
   the Default Response a frame received is due (2.5.12): whether, and its status. Pure
   codecs; a response is outside input. */

#include <stdint.h>
#include "dc_status.h"

#define ZCL_CODEC_FC_CLUSTER 0x01
#define ZCL_CODEC_FC_MANUFACTURER 0x04
#define ZCL_CODEC_FC_SERVER_TO_CLIENT 0x08
#define ZCL_CODEC_FC_NO_DEFAULT_RESPONSE 0x10
#define ZCL_CODEC_READ_ATTRIBUTES 0x00
#define ZCL_CODEC_READ_ATTRIBUTES_RESPONSE 0x01
#define ZCL_CODEC_WRITE_ATTRIBUTES 0x02
#define ZCL_CODEC_WRITE_ATTRIBUTES_RESPONSE 0x04
#define ZCL_CODEC_CONFIGURE_REPORTING 0x06
#define ZCL_CODEC_CONFIGURE_REPORTING_RESPONSE 0x07
#define ZCL_CODEC_READ_REPORTING_CONFIG 0x08
#define ZCL_CODEC_READ_REPORTING_CONFIG_RESPONSE 0x09
#define ZCL_CODEC_REPORT_ATTRIBUTES 0x0a
#define ZCL_CODEC_DEFAULT_RESPONSE 0x0b
#define ZCL_CODEC_SUCCESS 0x00
#define ZCL_CODEC_MALFORMED_COMMAND 0x80
#define ZCL_CODEC_UNSUP_COMMAND 0x81    /* R8's name; UNSUP_GENERAL_COMMAND and the manufacturer's two are deprecated for it */
#define ZCL_CODEC_UNSUPPORTED_ATTRIBUTE 0x86
#define ZCL_CODEC_UNSUPPORTED_CLUSTER 0xc3
#define ZCL_CODEC_TYPE_OCTET_STRING 0x41
#define ZCL_CODEC_TYPE_STRING 0x42

#define ZCL_CODEC_VALUE_MAX 64          /* the longest value kept; Basic's strings are at most 32 */
#define ZCL_CODEC_RECORD_MAX 8
#define ZCL_CODEC_REPORTING_MAX 6       /* records in one reporting frame, legacy's MaxRecords */

typedef struct ZclCodecHeader
{
    uint8_t frameControl;
    uint16_t manufacturerCode;      /* when the frame control says so */
    uint8_t sequence;
    uint8_t command;
    uint32_t payloadOffset;
} ZclCodecHeader;

/* One record of a Read Attributes Response; type and value only when status is SUCCESS. */
typedef struct ZclCodecRecord
{
    uint16_t attributeId;
    uint8_t status;
    uint8_t type;
    uint8_t length;                 /* the value's octets, a string's length octet included */
    uint8_t value[ZCL_CODEC_VALUE_MAX];
} ZclCodecRecord;

/* One attribute of a Report Attributes (2.5.11) or Read Attributes Response, in its frame. */
typedef struct ZclCodecAttribute
{
    uint16_t attributeId;
    uint8_t status;                 /* SUCCESS in a report, which has none */
    uint8_t type;                   /* type and value only when status is SUCCESS */
    const uint8_t *value;
    uint32_t length;
} ZclCodecAttribute;

/* One attribute's reporting, as Configure Reporting asks for it and Read Reporting
   Configuration's response tells it; the server's direction (0) only. */
typedef struct ZclCodecReporting
{
    uint16_t attributeId;
    uint8_t status;                 /* a response's; the rest only when it is SUCCESS */
    uint8_t direction;
    uint8_t type;
    uint16_t minInterval;
    uint16_t maxInterval;
    uint64_t change;                /* for a type that has one (ZclCodec_ChangeLength) */
} ZclCodecReporting;

/* What became of a frame received, for its Default Response. */
typedef enum ZclCodecTaken
{
    ZCL_CODEC_NOT_TAKEN = 0,        /* nothing took it */
    ZCL_CODEC_TAKEN = 1,            /* executed: an item parsed it */
    ZCL_CODEC_ANSWERED = 2,         /* another command was sent with its sequence number */
    ZCL_CODEC_MALFORMED = 3         /* a command known, its fields wrong */
} ZclCodecTaken;

DcStatus ZclCodec_ParseHeader(const uint8_t *asdu, uint32_t length, ZclCodecHeader *header);

/* The Default Response due to a unicast frame received (2.5.12.2): 1 and *status, or 0
   for none. None to a Default Response, nor to a frame answered otherwise. SUCCESS to one
   taken, or to a general command a client receives (Report Attributes, and the responses
   to Read and Write Attributes, Configure Reporting and Read Reporting Configuration),
   only when its default response is not disabled; else an error, even when it is:
   MALFORMED_COMMAND, UNSUPPORTED_CLUSTER for a frame to the server side of a cluster
   isServed says the endpoint has not, UNSUP_COMMAND for any other. The coordinator is
   the client of every cluster, so a frame from a server is never of a cluster it has
   not. isAnyEndpoint, a frame to the broadcast endpoint, draws no error (2.3.2.1). */
int ZclCodec_DefaultStatus(const ZclCodecHeader *header, ZclCodecTaken taken, int isServed, int isAnyEndpoint,
                           uint8_t *status);

/* The Default Response to a frame received, header its header (2.5.12.1): a general
   command, the direction turned, its own default response disabled, manufacturer
   specific with the frame's code when the frame was, the frame's sequence number, its
   command and status; its length, 0 when cap is too small. */
uint32_t ZclCodec_DefaultResponse(const ZclCodecHeader *header, uint8_t status, uint8_t *out, uint32_t cap);

/* The record at *offset of a report's payload or, isReadResponse, a response's, and
   *offset past it: DC_ERR_NOT_FOUND at the end; DC_ERR_INVALID for one cut short or of a
   type whose length is not known, which ends the frame. */
DcStatus ZclCodec_NextAttribute(const uint8_t *payload, uint32_t length, int isReadResponse, uint32_t *offset,
                                ZclCodecAttribute *out);

/* A whole Read Attributes frame, client to server; its length, 0 when cap is too small. */
uint32_t ZclCodec_ReadAttributes(uint8_t sequence, const uint16_t *ids, uint32_t count, uint8_t *out, uint32_t cap);

/* A Read Attributes as legacy's ZCL_ReadAttributes sends one for an item's read (zcl.cpp):
   default response disabled, manufacturer specific when mf is not 0; its length, 0 when
   cap is too small. */
uint32_t ZclCodec_ReadItem(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count, uint8_t *out,
                           uint32_t cap);

/* A Write Attributes of one attribute as legacy's ZCL_WriteAttribute sends one for an
   item's write (zcl.cpp): default response disabled, manufacturer specific when mf is
   not 0; the value's octets as ZclCodec_EncodeInteger or _EncodeString give them; its
   length, 0 when cap is too small. */
uint32_t ZclCodec_WriteAttribute(uint8_t sequence, uint16_t mf, uint16_t id, uint8_t type, const uint8_t *value,
                                 uint32_t length, uint8_t *out, uint32_t cap);

/* A command's frame as legacy's ZCL_SendCommand writes one (zcl.cpp): frameControl as
   given, the manufacturer's code after it when its bit is set, the sequence number, the
   command and the payload; its length, 0 when cap is too small. */
uint32_t ZclCodec_Command(uint8_t frameControl, uint16_t mf, uint8_t sequence, uint8_t command,
                          const uint8_t *payload, uint32_t length, uint8_t *out, uint32_t cap);

/* n as a value of type: the boolean, data, bitmap, unsigned and signed integer and
   enumeration types; its octets, 0 for another type or an n the type cannot hold, where
   legacy's library would cut it to the type's width. */
uint32_t ZclCodec_EncodeInteger(uint8_t type, int64_t n, uint8_t *out, uint32_t cap);

/* text as a character string (ZCL_CODEC_TYPE_STRING): its length octet and its octets;
   0 when longer than 254 octets or cap is too small. */
uint32_t ZclCodec_EncodeString(const char *text, uint32_t length, uint8_t *out, uint32_t cap);

/* The status a Write Attributes Response's payload gives attribute id: its one status
   octet when all were written, else its record's; DC_ERR_NOT_FOUND when it names none
   of id, DC_ERR_INVALID when cut short. */
DcStatus ZclCodec_WriteStatus(const uint8_t *payload, uint32_t length, uint16_t id, uint8_t *status);

/* The octets of a type's reportable change: legacy deCONZ's analog types (zcl.cpp), the
   integers, the floats, time of day, date and UTC time; 0 for any other, which has none. */
uint32_t ZclCodec_ChangeLength(uint8_t type);

/* Whole frames, client to server, with no default response asked for and the
   manufacturer's code when mf is not 0, as legacy sends them: a record each, at most
   ZCL_CODEC_REPORTING_MAX; their length, 0 when cap is too small. */
uint32_t ZclCodec_ReadReportingConfig(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count,
                                      uint8_t *out, uint32_t cap);
uint32_t ZclCodec_ConfigureReporting(uint8_t sequence, uint16_t mf, const ZclCodecReporting *records,
                                     uint32_t count, uint8_t *out, uint32_t cap);

/* The records of a Read Reporting Configuration Response's payload, as legacy's
   ZCL_ParseReadReportConfigurationRsp reads them: up to max, the first cut short ending
   the list; how many. */
uint32_t ZclCodec_ParseReportingConfig(const uint8_t *payload, uint32_t length, ZclCodecReporting *out,
                                       uint32_t max);

/* The records of a Read Attributes Response payload. DC_ERR_INVALID when a record is
   cut short or its type's length is not known; DC_ERR_NO_SPACE for more than max
   records or a value longer than ZCL_CODEC_VALUE_MAX. Nothing is kept unless DC_OK. */
DcStatus ZclCodec_ParseReadResponse(const uint8_t *payload, uint32_t length, ZclCodecRecord *out, uint32_t max,
                                    uint32_t *count);

/* The octets of a value of type at value, of which avail are there; 0 when the type's
   length is not known or the value does not fit avail. */
uint32_t ZclCodec_ValueLength(uint8_t type, const uint8_t *value, uint32_t avail);

/* The element tag of a Xiaomi special report's payload, as legacy's parseXiaomiZclTag
   (device_access_fn.cpp) finds it: the first special attribute of the frame, 0xff01 a
   character string or 0x00f7 an octet string of tagged elements, or 0xff02 a structure
   of elements tagged by their index from 0 (all 0 in one of no elements); an attribute
   before it skipped only when it is a character string. The walk goes to the frame's
   end, past the special attribute's own length, and ends at a value of a type legacy's
   readFromStream does not read, or cut short. Its type and value into out, a string's
   length octet included, the tag as its attributeId; DC_ERR_NOT_FOUND for none. */
DcStatus ZclCodec_XiaomiTag(const uint8_t *payload, uint32_t length, uint8_t tag, ZclCodecAttribute *out);

#define ZCL_CODEC_STRING_READ_MAX 120   /* legacy reads no character string longer */
#define ZCL_CODEC_TEXT_MAX (3 * ZCL_CODEC_STRING_READ_MAX + 1)  /* a string's text at its longest, terminated */

/* A character string's octets, its length octet taken off, as the text a DDF script's
   Attr.val holds in legacy deCONZ (zcl.cpp's readFromStream and toString, then
   DJS_GetAttribute's qPrintable): trailing NULs dropped; text legacy's own UTF-8 walk
   (U_utf8_codepoint) takes whole is UTF-8 as Qt's fromUtf8 makes it, U+FFFD for each
   ill-formed part, up to its first NUL; else, when every octet is a printable Latin-1
   one, Latin-1 made UTF-8, a no-break space a space and a soft hyphen a minus; else
   "0x" and the octets in hex. Into out, terminated: DC_ERR_INVALID for more than
   ZCL_CODEC_STRING_READ_MAX octets, which legacy does not read, DC_ERR_NO_SPACE when
   the text does not fit cap (ZCL_CODEC_TEXT_MAX always does). */
DcStatus ZclCodec_StringText(const uint8_t *octets, uint32_t length, char *out, uint32_t cap, uint32_t *written);

#define ZCL_CODEC_OCTET_READ_MAX 255    /* what its length octet holds */
#define ZCL_CODEC_OCTET_TEXT_MAX (3 * ZCL_CODEC_OCTET_READ_MAX + 1)  /* an octet string's text at its longest, terminated */

/* An octet string's octets (type 0x41), its length octet taken off, as the text a DDF
   script's Attr.val holds in legacy deCONZ (zcl.cpp's toString, then DJS_GetAttributeValue's
   qPrintable): when legacy's U_sstream_is_valid_utf8 takes it, which walks it to its first
   NUL and asks of a lead only that its following octets are there and not 0, UTF-8 as Qt's
   fromUtf8 makes it up to that NUL; else "0x" and every octet in hex, trailing NULs
   included; none, "". Into out, terminated: DC_ERR_INVALID for more than
   ZCL_CODEC_OCTET_READ_MAX octets, DC_ERR_NO_SPACE when the text does not fit cap
   (ZCL_CODEC_OCTET_TEXT_MAX always does). */
DcStatus ZclCodec_OctetText(const uint8_t *octets, uint32_t length, char *out, uint32_t cap, uint32_t *written);

/* A string record's text (ZclCodec_StringText) into out; 0 when it is no string or does
   not fit cap. */
int ZclCodec_StringOf(const ZclCodecRecord *record, char *out, uint32_t cap);

#endif /* ZCL_CODEC_H */
