/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_ZCL_H
#define MODEL_ZCL_H

/* The Cluster Library R8's frame (Figure 2-2), the Read Attributes command an
   interview sends (2.5.1) and the response it reads (2.5.2), with Table 2-18's data
   types to find where a value ends; and the reporting a binding asks for: Configure
   Reporting (2.5.7) and Read Reporting Configuration (2.5.9), with their responses.
   Pure codecs; a response is outside input. */

#include <stdint.h>
#include "dc_status.h"

#define MODEL_ZCL_FC_CLUSTER 0x01
#define MODEL_ZCL_FC_MANUFACTURER 0x04
#define MODEL_ZCL_FC_SERVER_TO_CLIENT 0x08
#define MODEL_ZCL_FC_NO_DEFAULT_RESPONSE 0x10
#define MODEL_ZCL_READ_ATTRIBUTES 0x00
#define MODEL_ZCL_READ_ATTRIBUTES_RESPONSE 0x01
#define MODEL_ZCL_WRITE_ATTRIBUTES 0x02
#define MODEL_ZCL_WRITE_ATTRIBUTES_RESPONSE 0x04
#define MODEL_ZCL_CONFIGURE_REPORTING 0x06
#define MODEL_ZCL_CONFIGURE_REPORTING_RESPONSE 0x07
#define MODEL_ZCL_READ_REPORTING_CONFIG 0x08
#define MODEL_ZCL_READ_REPORTING_CONFIG_RESPONSE 0x09
#define MODEL_ZCL_REPORT_ATTRIBUTES 0x0a
#define MODEL_ZCL_DEFAULT_RESPONSE 0x0b
#define MODEL_ZCL_SUCCESS 0x00
#define MODEL_ZCL_UNSUPPORTED_ATTRIBUTE 0x86
#define MODEL_ZCL_TYPE_STRING 0x42

#define MODEL_ZCL_VALUE_MAX 64          /* the longest value kept; Basic's strings are at most 32 */
#define MODEL_ZCL_RECORD_MAX 8
#define MODEL_ZCL_REPORTING_MAX 6       /* records in one reporting frame, legacy's MaxRecords */

typedef struct ModelZclHeader
{
    uint8_t frameControl;
    uint16_t manufacturerCode;      /* when the frame control says so */
    uint8_t sequence;
    uint8_t command;
    uint32_t payloadOffset;
} ModelZclHeader;

/* One record of a Read Attributes Response; type and value only when status is SUCCESS. */
typedef struct ModelZclRecord
{
    uint16_t attributeId;
    uint8_t status;
    uint8_t type;
    uint8_t length;                 /* the value's octets, a string's length octet included */
    uint8_t value[MODEL_ZCL_VALUE_MAX];
} ModelZclRecord;

/* One attribute of a Report Attributes (2.5.11) or Read Attributes Response, in its frame. */
typedef struct ModelZclAttribute
{
    uint16_t attributeId;
    uint8_t status;                 /* SUCCESS in a report, which has none */
    uint8_t type;                   /* type and value only when status is SUCCESS */
    const uint8_t *value;
    uint32_t length;
} ModelZclAttribute;

/* One attribute's reporting, as Configure Reporting asks for it and Read Reporting
   Configuration's response tells it; the server's direction (0) only. */
typedef struct ModelZclReporting
{
    uint16_t attributeId;
    uint8_t status;                 /* a response's; the rest only when it is SUCCESS */
    uint8_t direction;
    uint8_t type;
    uint16_t minInterval;
    uint16_t maxInterval;
    uint64_t change;                /* for a type that has one (ModelZcl_ChangeLength) */
} ModelZclReporting;

DcStatus ModelZcl_ParseHeader(const uint8_t *asdu, uint32_t length, ModelZclHeader *header);

/* The record at *offset of a report's payload or, isReadResponse, a response's, and
   *offset past it: DC_ERR_NOT_FOUND at the end; DC_ERR_INVALID for one cut short or of a
   type whose length is not known, which ends the frame. */
DcStatus ModelZcl_NextAttribute(const uint8_t *payload, uint32_t length, int isReadResponse, uint32_t *offset,
                                ModelZclAttribute *out);

/* A whole Read Attributes frame, client to server; its length, 0 when cap is too small. */
uint32_t ModelZcl_ReadAttributes(uint8_t sequence, const uint16_t *ids, uint32_t count, uint8_t *out, uint32_t cap);

/* A Read Attributes as legacy's ZCL_ReadAttributes sends one for an item's read (zcl.cpp):
   default response disabled, manufacturer specific when mf is not 0; its length, 0 when
   cap is too small. */
uint32_t ModelZcl_ReadItem(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count, uint8_t *out,
                           uint32_t cap);

/* A Write Attributes of one attribute as legacy's ZCL_WriteAttribute sends one for an
   item's write (zcl.cpp): default response disabled, manufacturer specific when mf is
   not 0; the value's octets as ModelZcl_EncodeInteger or _EncodeString give them; its
   length, 0 when cap is too small. */
uint32_t ModelZcl_WriteAttribute(uint8_t sequence, uint16_t mf, uint16_t id, uint8_t type, const uint8_t *value,
                                 uint32_t length, uint8_t *out, uint32_t cap);

/* A command's frame as legacy's ZCL_SendCommand writes one (zcl.cpp): frameControl as
   given, the manufacturer's code after it when its bit is set, the sequence number, the
   command and the payload; its length, 0 when cap is too small. */
uint32_t ModelZcl_Command(uint8_t frameControl, uint16_t mf, uint8_t sequence, uint8_t command,
                          const uint8_t *payload, uint32_t length, uint8_t *out, uint32_t cap);

/* n as a value of type: the boolean, data, bitmap, unsigned and signed integer and
   enumeration types; its octets, 0 for another type or an n the type cannot hold, where
   legacy's library would cut it to the type's width. */
uint32_t ModelZcl_EncodeInteger(uint8_t type, int64_t n, uint8_t *out, uint32_t cap);

/* text as a character string (MODEL_ZCL_TYPE_STRING): its length octet and its octets;
   0 when longer than 254 octets or cap is too small. */
uint32_t ModelZcl_EncodeString(const char *text, uint32_t length, uint8_t *out, uint32_t cap);

/* The status a Write Attributes Response's payload gives attribute id: its one status
   octet when all were written, else its record's; DC_ERR_NOT_FOUND when it names none
   of id, DC_ERR_INVALID when cut short. */
DcStatus ModelZcl_WriteStatus(const uint8_t *payload, uint32_t length, uint16_t id, uint8_t *status);

/* The octets of a type's reportable change: legacy deCONZ's analog types (zcl.cpp), the
   integers, the floats, time of day, date and UTC time; 0 for any other, which has none. */
uint32_t ModelZcl_ChangeLength(uint8_t type);

/* Whole frames, client to server, with no default response asked for and the
   manufacturer's code when mf is not 0, as legacy sends them: a record each, at most
   MODEL_ZCL_REPORTING_MAX; their length, 0 when cap is too small. */
uint32_t ModelZcl_ReadReportingConfig(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count,
                                      uint8_t *out, uint32_t cap);
uint32_t ModelZcl_ConfigureReporting(uint8_t sequence, uint16_t mf, const ModelZclReporting *records,
                                     uint32_t count, uint8_t *out, uint32_t cap);

/* The records of a Read Reporting Configuration Response's payload, as legacy's
   ZCL_ParseReadReportConfigurationRsp reads them: up to max, the first cut short ending
   the list; how many. */
uint32_t ModelZcl_ParseReportingConfig(const uint8_t *payload, uint32_t length, ModelZclReporting *out,
                                       uint32_t max);

/* The records of a Read Attributes Response payload. DC_ERR_INVALID when a record is
   cut short or its type's length is not known; DC_ERR_NO_SPACE for more than max
   records or a value longer than MODEL_ZCL_VALUE_MAX. Nothing is kept unless DC_OK. */
DcStatus ModelZcl_ParseReadResponse(const uint8_t *payload, uint32_t length, ModelZclRecord *out, uint32_t max,
                                    uint32_t *count);

/* The octets of a value of type at value, of which avail are there; 0 when the type's
   length is not known or the value does not fit avail. */
uint32_t ModelZcl_ValueLength(uint8_t type, const uint8_t *value, uint32_t avail);

/* The element tag of a Xiaomi special report's payload, as legacy's parseXiaomiZclTag
   (device_access_fn.cpp) finds it: the first special attribute of the frame, 0xff01 a
   character string or 0x00f7 an octet string of tagged elements, or 0xff02 a structure
   of elements tagged by their index from 0 (all 0 in one of no elements); an attribute
   before it skipped only when it is a character string. The walk goes to the frame's
   end, past the special attribute's own length, and ends at a value of a type legacy's
   readFromStream does not read, or cut short. Its type and value into out, a string's
   length octet included, the tag as its attributeId; DC_ERR_NOT_FOUND for none. */
DcStatus ModelZcl_XiaomiTag(const uint8_t *payload, uint32_t length, uint8_t tag, ModelZclAttribute *out);

#define MODEL_ZCL_STRING_READ_MAX 120   /* legacy reads no character string longer */
#define MODEL_ZCL_TEXT_MAX (3 * MODEL_ZCL_STRING_READ_MAX + 1)  /* a string's text at its longest, terminated */

/* A character string's octets, its length octet taken off, as the text a DDF script's
   Attr.val holds in legacy deCONZ (zcl.cpp's readFromStream and toString, then
   DJS_GetAttribute's qPrintable): trailing NULs dropped; text legacy's own UTF-8 walk
   (U_utf8_codepoint) takes whole is UTF-8 as Qt's fromUtf8 makes it, U+FFFD for each
   ill-formed part, up to its first NUL; else, when every octet is a printable Latin-1
   one, Latin-1 made UTF-8, a no-break space a space and a soft hyphen a minus; else
   "0x" and the octets in hex. Into out, terminated: DC_ERR_INVALID for more than
   MODEL_ZCL_STRING_READ_MAX octets, which legacy does not read, DC_ERR_NO_SPACE when
   the text does not fit cap (MODEL_ZCL_TEXT_MAX always does). */
DcStatus ModelZcl_StringText(const uint8_t *octets, uint32_t length, char *out, uint32_t cap, uint32_t *written);

/* A string record's text (ModelZcl_StringText) into out; 0 when it is no string or does
   not fit cap. */
int ModelZcl_StringOf(const ModelZclRecord *record, char *out, uint32_t cap);

#endif /* MODEL_ZCL_H */
