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
#include "u_sstream_ex.h"
#include "api_write_inner.h"

#define API_WRITE_LIGHT_NAME_MAX 32           /* deCONZ v2's longest name of a light */
#define API_WRITE_LIGHT_NAME_TOKENS 8         /* a string alone, in the least CJ takes */
#define API_WRITE_LIGHT_NAME_SHOWN 47         /* a name's octets an error shows, as of a key's text */

/* key's string unescaped into out, whole: 0 for no string, or one longer than cap holds */
static int apiWriteLightNameText(const JsonKey *key, char *out, uint32_t cap)
{
    JsonParseToken tokens[API_WRITE_LIGHT_NAME_TOKENS];
    JsonParse json;

    if (key->value != JSON_KEY_STRING ||
        JsonParse_Document(&json, key->raw.text, key->raw.length, tokens, API_WRITE_LIGHT_NAME_TOKENS) != DC_OK)
        return 0;

    return JsonParse_String(&json, 0, out, cap);
}

/* deCONZ v2's invalid value of a name at the light's address, name shown, 200 as it answers it */
static void apiWriteLightNameInvalid(ApiWrite *write, uint16_t id, DcStr light, DcStr name)
{
    char shown[API_WRITE_LIGHT_NAME_SHOWN + 1];
    char parameter[API_WRITE_ADDRESS_MAX];
    uint32_t length = name.length;

    /* cut where a character begins */
    if (length > API_WRITE_LIGHT_NAME_SHOWN)
    {
        length = API_WRITE_LIGHT_NAME_SHOWN;

        while (length > 0 && ((uint8_t)name.text[length] & 0xc0) == 0x80)
            length--;
    }

    Dc_memcpy(shown, name.text, length);
    shown[length] = '\0';
    (void)ApiWriteInner_ObjectAddress(write, "/lights/", id, "/name", 0, parameter, sizeof(parameter));
    ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE, light, "invalid value, ", shown, ", for parameter, ",
                        parameter);
}

int ApiWriteLightName_Set(ApiWrite *write, uint16_t id, HttpMethod method, DcStr body)
{
    const ApiWriteSink *sink = write->in->sink;
    char lightText[API_WRITE_ADDRESS_MAX];
    char nameText[API_WRITE_TEXT_MAX];
    char successText[API_WRITE_ADDRESS_MAX];
    char idText[API_WRITE_ID_TEXT_MAX];
    DcStr light = ApiWriteInner_ObjectAddress(write, "/lights/", id, "", 0, lightText, sizeof(lightText));
    const JsonKey *key;
    ModelValue value;
    DcStr name;
    U_SStream ss;

    write->object.device = Model_ByRestId(write->in->state.model, MODEL_REST_KIND_LIGHTS, id, &write->object.resource);

    if (!write->object.device)
    {
        ApiWriteInner_Fault(write, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, light, "resource, ", lightText,
                            ", not available", "");
        return 1;
    }

    if (JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_JSON, light, "body contains invalid JSON", "", "", "");
        return 1;
    }

    key = JsonKeys_Find(&write->keys, "name");

    /* deCONZ v2's other keys, a Tuya covering's and powerup, are not served: its answer to a body
       none of whose keys it takes */
    if (!key)
    {
        ApiWriteInner_Fault(write, 404, API_WRITE_ERR_METHOD_NOT_AVAILABLE, light, "method, ",
                            Http_MethodName(method), ", not available for resource, ", lightText);
        return 1;
    }

    if (!apiWriteLightNameText(key, nameText, sizeof(nameText)))
    {
        apiWriteLightNameInvalid(write, id, light, JsonKey_Text(key));
        return 1;
    }

    name = DcStr_Trimmed(DcStr_Bounded(nameText, sizeof(nameText)));

    if (name.length > API_WRITE_LIGHT_NAME_MAX)
    {
        apiWriteLightNameInvalid(write, id, light, name);
        return 1;
    }

    /* none: the light's id, as deCONZ v2 names it then */
    if (name.length == 0)
    {
        U_sstream_init(&ss, idText, sizeof(idText));
        U_sstream_put_ulonglong(&ss, id);
        name = DcStr_Make(idText, U_sstream_pos(&ss));
    }

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = name;

    if (sink->setItem(write->object.device->ieee, write->object.resource, "attr/name", &value) == MODEL_ITEM_REFUSED)
    {
        apiWriteLightNameInvalid(write, id, light, name);
        return 1;
    }

    /* the name as the body wrote it, untrimmed, as deCONZ v2 echoes it */
    ApiWriteInner_SuccessText(write,
                              ApiWriteInner_ObjectAddress(write, "/lights/", id, "/name", 0, successText,
                                                          sizeof(successText)),
                              DcStr_Bounded(nameText, sizeof(nameText)));
    return 1;
}
