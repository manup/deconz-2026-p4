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
#include "json_parse.h"
#include "rest_socket.h"

#define REST_SOCKET_TOKENS_MAX 16u

int RestSocket_Command(DcStr text, uint8_t *on, uint8_t *off)
{
    static const struct
    {
        const char *name;
        uint8_t kind;
    } names[] = {{"aps", REST_SOCKET_APS}, {"graphics", REST_SOCKET_GRAPHICS}};
    JsonParseToken tokens[REST_SOCKET_TOKENS_MAX];
    JsonParseRef ref;
    JsonParse json;
    int isOn;
    int isKnown = 0;
    uint32_t i;

    *on = 0;
    *off = 0;

    if (JsonParse_Document(&json, text.text, text.length, tokens, REST_SOCKET_TOKENS_MAX) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
        return 0;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        ref = JsonParse_Member(&json, 0, names[i].name);

        if (ref == JSON_PARSE_NONE)
            continue;

        /* true or false, nothing else */
        if (!JsonParse_Bool(&json, ref, &isOn))
            return 0;

        isKnown = 1;

        if (isOn)
            *on |= names[i].kind;
        else
            *off |= names[i].kind;
    }

    return isKnown;
}

void RestSockets_Init(RestSockets *sockets)
{
    Dc_memset(sockets, 0, sizeof(*sockets));
}

uint8_t RestSockets_Apply(RestSockets *sockets, uint32_t tag, uint8_t on, uint8_t off)
{
    uint32_t at = (tag >> 16) % REST_SOCKETS_MAX;

    if (sockets->tags[at] != tag)
        sockets->kinds[at] = 0;

    sockets->tags[at] = tag;
    sockets->kinds[at] = (uint8_t)((sockets->kinds[at] | on) & (uint8_t)~off);
    return sockets->kinds[at];
}
