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
#include "u_bstream_ex.h"
#include "zcl_spec.h"

#define ZCL_CODEC_VALUE_MAX 64          /* Basic's strings are at most 32 octets */
#define ZCL_CODEC_RECORD_MAX 8
#define ZCL_CODEC_REPORTING_MAX 6       /* records in one reporting frame, deCONZ v2's MaxRecords */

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
typedef enum ZclCodecHandling
{
    ZCL_CODEC_NOT_PROCESSED = 0,
    ZCL_CODEC_PROCESSED = 1,            /* executed: an item parsed it */
    ZCL_CODEC_RESPONDED = 2,         /* another command was sent with its sequence number */
    ZCL_CODEC_MALFORMED = 3         /* a command known, its fields wrong */
} ZclCodecHandling;

DcStatus ZclCodec_ParseHeader(const uint8_t *asdu, uint32_t length, ZclCodecHeader *header);

/* The Default Response due to a unicast frame received (2.5.12.2): 1 and *status, or 0
   for none. None to a Default Response, nor to a frame answered otherwise. SUCCESS to one
   handling, or to a general command a client receives (Report Attributes, and the responses
   to Read and Write Attributes, Configure Reporting and Read Reporting Configuration),
   only when its default response is not disabled; else an error, even when it is:
   MALFORMED_COMMAND, UNSUPPORTED_CLUSTER for a frame to the server side of a cluster
   isServed says the endpoint has not, UNSUP_COMMAND for any other. The coordinator is
   the client of every cluster, so a frame from a server is never of a cluster it has
   not. isAnyEndpoint, a frame to the broadcast endpoint, draws no error (2.3.2.1). */
int ZclCodec_DefaultStatus(const ZclCodecHeader *header, ZclCodecHandling handling, int isServed, int isAnyEndpoint,
                           uint8_t *status);

/* The Default Response to a frame received, header its header (2.5.12.1): a general
   command, the direction turned, its own default response disabled, manufacturer
   specific with the frame's code when the frame was, the frame's sequence number, its
   command and status; its length, 0 when cap is too small. */
/* The ZCL status's name as the Cluster Library spells it; "" for one not named here. */
const char *ZclCodec_StatusName(uint8_t status);

uint32_t ZclCodec_DefaultResponse(const ZclCodecHeader *header, uint8_t status, uint8_t *out, uint32_t cap);

/* A Read Attributes Response's read attribute status record (2.5.2.1): the attribute,
   SUCCESS, its type and value; or UNSUPPORTED_ATTRIBUTE alone when type is 0. */
void ZclCodec_PutReadStatusRecord(U_BStream *bs, uint16_t attribute, uint8_t type, const uint8_t *value, uint32_t length);

/* An unsigned integer of 1 to 8 octets, low octet first as the Cluster Library writes it. */
uint64_t ZclCodec_Unsigned(const uint8_t *octets, uint32_t length);

/* The record at *offset of a report's payload or, isReadResponse, a response's, and
   *offset past it: DC_ERR_NOT_FOUND at the end; DC_ERR_INVALID for one cut short or of a
   type whose length is not known, which ends the frame. */
DcStatus ZclCodec_NextAttribute(const uint8_t *payload, uint32_t length, int isReadResponse, uint32_t *offset,
                                ZclCodecAttribute *out);

/* A whole Read Attributes frame, client to server; its length, 0 when cap is too small. */
uint32_t ZclCodec_ReadAttributes(uint8_t sequence, const uint16_t *ids, uint32_t count, uint8_t *out, uint32_t cap);

/* A Read Attributes as deCONZ v2 sends one for an item's read: default response disabled,
   manufacturer specific when mf is not 0; its length, 0 when cap is too small. */
uint32_t ZclCodec_ReadAttributesMfr(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count, uint8_t *out,
                           uint32_t cap);

/* A Write Attributes of one attribute as deCONZ v2 sends one for an item's write: default
   response disabled, manufacturer specific when mf is not 0; the value's octets as
   ZclCodec_EncodeInteger or _EncodeString give them; its length, 0 when cap is too small. */
uint32_t ZclCodec_WriteAttribute(uint8_t sequence, uint16_t mf, uint16_t id, uint8_t type, const uint8_t *value,
                                 uint32_t length, uint8_t *out, uint32_t cap);

/* A command's frame: frameControl as given, the manufacturer's code after it when its bit
   is set, the sequence number, the command and the payload; its length, 0 when cap is too
   small. */
uint32_t ZclCodec_Command(uint8_t frameControl, uint16_t mf, uint8_t sequence, uint8_t command,
                          const uint8_t *payload, uint32_t length, uint8_t *out, uint32_t cap);

/* The payloads of the Groups and Scenes commands p4 sends (3.6.2.3, 3.7.2.4), their
   length, 0 when cap is too small: a group added with no name; a group removed; the
   membership of every group asked; a scene added with its transition time and neither a
   name nor extension fields; a scene named by its group and id, as Remove Scene, Store
   Scene and Recall Scene take it. */
uint32_t ZclCodec_AddGroup(uint16_t group, uint8_t *out, uint32_t cap);
uint32_t ZclCodec_RemoveGroup(uint16_t group, uint8_t *out, uint32_t cap);
uint32_t ZclCodec_GetGroupMembership(uint8_t *out, uint32_t cap);
uint32_t ZclCodec_AddScene(uint16_t group, uint8_t scene, uint16_t transitionTime, uint8_t *out, uint32_t cap);
uint32_t ZclCodec_SceneOfGroup(uint16_t group, uint8_t scene, uint8_t *out, uint32_t cap);

/* The responses p4 reads of them (3.6.2.4, 3.7.2.5), DC_ERR_INVALID when one is cut short:
   an Add Group or Remove Group Response's status and group; a Remove Scene Response's
   status, group and scene. And the groups a Get Group Membership Response lists that are
   whole, at most max of them: their count. */
DcStatus ZclCodec_ParseGroupResponse(const uint8_t *payload, uint32_t length, uint8_t *status, uint16_t *group);
DcStatus ZclCodec_ParseRemoveSceneResponse(const uint8_t *payload, uint32_t length, uint8_t *status, uint16_t *group,
                                           uint8_t *scene);
uint32_t ZclCodec_ParseGroupMembership(const uint8_t *payload, uint32_t length, uint16_t *groups, uint32_t max);

/* n as a value of type: the boolean, data, bitmap, unsigned and signed integer and
   enumeration types; its octets, 0 for another type or an n the type cannot hold, where
   deCONZ v2's library would cut it to the type's width. */
uint32_t ZclCodec_EncodeInteger(uint8_t type, int64_t n, uint8_t *out, uint32_t cap);

/* text as a character string (ZCL_TYPE_CHARACTER_STRING): its length octet and its octets;
   0 when longer than 254 octets or cap is too small. */
uint32_t ZclCodec_EncodeString(const char *text, uint32_t length, uint8_t *out, uint32_t cap);

/* The status a Write Attributes Response's payload gives attribute id: its one status
   octet when all were written, else its record's; DC_ERR_NOT_FOUND when it names none
   of id, DC_ERR_INVALID when cut short. */
DcStatus ZclCodec_ParseWriteAttributesRsp(const uint8_t *payload, uint32_t length, uint16_t id, uint8_t *status);

/* The octets of a type's reportable change: deCONZ v2's analog types, the integers, the
   floats, time of day, date and UTC time; 0 for any other, which has none. */
uint32_t ZclCodec_ChangeLength(uint8_t type);

/* Whole frames, client to server, with no default response asked for and the
   manufacturer's code when mf is not 0: a record each, at most ZCL_CODEC_REPORTING_MAX;
   their length, 0 when cap is too small. */
uint32_t ZclCodec_ReadReportingConfig(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count,
                                      uint8_t *out, uint32_t cap);
uint32_t ZclCodec_ConfigureReporting(uint8_t sequence, uint16_t mf, const ZclCodecReporting *records,
                                     uint32_t count, uint8_t *out, uint32_t cap);

/* The records of a Read Reporting Configuration Response's payload, as deCONZ v2 reads
   them: up to max, the first cut short ending the list; how many. */
uint32_t ZclCodec_ParseReadReportingConfigRsp(const uint8_t *payload, uint32_t length, ZclCodecReporting *out,
                                       uint32_t max);

/* The records of a Read Attributes Response payload. DC_ERR_INVALID when a record is
   cut short or its type's length is not known; DC_ERR_NO_SPACE for more than max
   records or a value longer than ZCL_CODEC_VALUE_MAX. Nothing is kept unless DC_OK. */
DcStatus ZclCodec_ParseReadResponse(const uint8_t *payload, uint32_t length, ZclCodecRecord *out, uint32_t max,
                                    uint32_t *count);

/* The octets of a value of type at value, of which avail are there; 0 when the type's
   length is not known or the value does not fit avail. */
uint32_t ZclCodec_ValueLength(uint8_t type, const uint8_t *value, uint32_t avail);

/* The same as deCONZ v2's ZclAttribute::readFromStream takes a value: a character string of
   at most ZCL_CODEC_STRING_READ_MAX octets, an array to the frame's end or 253 octets on,
   its header alone when it counts none, 0xffff or more than 32; none of the types it does
   not read (semi and double precision, time of day, date, BACnet OID); 0 for those and
   for one cut short. */
uint32_t ZclCodec_StreamLength(uint8_t type, const uint8_t *value, uint32_t avail);

#define ZCL_CODEC_STRING_READ_MAX 120   /* deCONZ v2 reads no character string longer */
#define ZCL_CODEC_TEXT_MAX (3 * ZCL_CODEC_STRING_READ_MAX + 1)

/* A character string's octets, its length octet taken off, as the text a DDF script's
   Attr.val holds in deCONZ v2: trailing NULs dropped; text deCONZ v2's own UTF-8 walk
   (U_utf8_codepoint) takes whole is UTF-8 as Qt's fromUtf8 makes it, U+FFFD for each
   ill-formed part, up to its first NUL; else, when every octet is a printable Latin-1
   one, Latin-1 made UTF-8, a no-break space a space and a soft hyphen a minus; else
   "0x" and the octets in hex. Into out, terminated: DC_ERR_INVALID for more than
   ZCL_CODEC_STRING_READ_MAX octets, DC_ERR_NO_SPACE when the text does not fit cap
   (ZCL_CODEC_TEXT_MAX always does). */
DcStatus ZclCodec_StringText(const uint8_t *octets, uint32_t length, char *out, uint32_t cap, uint32_t *written);

#define ZCL_CODEC_OCTET_READ_MAX 255    /* what its length octet holds */
#define ZCL_CODEC_OCTET_TEXT_MAX (3 * ZCL_CODEC_OCTET_READ_MAX + 1)

/* An octet string's octets (type 0x41), its length octet taken off, as the text a DDF
   script's Attr.val holds in deCONZ v2: when deCONZ v2's U_sstream_is_valid_utf8 takes it,
   which walks it to its first NUL and asks of a lead only that its following octets are
   there and not 0, UTF-8 as Qt's fromUtf8 makes it up to that NUL; else "0x" and every
   octet in hex, trailing NULs included; none, "". Into out, terminated: DC_ERR_INVALID
   for more than ZCL_CODEC_OCTET_READ_MAX octets, DC_ERR_NO_SPACE when the text does not
   fit cap (ZCL_CODEC_OCTET_TEXT_MAX always does). */
DcStatus ZclCodec_OctetText(const uint8_t *octets, uint32_t length, char *out, uint32_t cap, uint32_t *written);

/* A string record's text (ZclCodec_StringText) into out; 0 when it is no string or does
   not fit cap. */
int ZclCodec_StringOf(const ZclCodecRecord *record, char *out, uint32_t cap);

#endif /* ZCL_CODEC_H */
