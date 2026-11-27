/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_digest.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "json_parse.h"
#include "rest_body.h"
#include "rest_groups.h"
#include "rest_resource_json.h"

#define REST_GROUPS_SCRATCH_MAX 4096    /* a group's JSON, its etag hashed from it */
#define REST_GROUPS_NAME_MAX 32         /* legacy's longest name of a group */
#define REST_GROUPS_LIST_TOKENS 160     /* a list of ids in a body */

static char s_scratch[REST_GROUPS_SCRATCH_MAX];
static RestBody s_body;

static int64_t restGroupsClamp(int64_t value, int64_t min, int64_t max)
{
    if (value < min)
        return min;

    if (value > max)
        return max;

    return value;
}

/* legacy's group types */
static const char *const s_types[] = { "LightGroup", "Luminaire", "Lightsource", "Room" };

void RestGroups_Route(const RestRoute *route, HttpMethod method, RestGroupsRoute *out)
{
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    Dc_memset(out, 0, sizeof(*out));

    if (route->partCount == 3)
    {
        out->kind = REST_GROUPS_LIST;
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;
    }
    else if (route->partCount >= 5 && route->partCount <= 7 && DcStr_EqualText(route->parts[4], "scenes"))
    {
        out->id = RestResource_Id(route->parts[3]);
        out->hasId = out->id != 0 || DcStr_EqualText(route->parts[3], "0");
        out->kind = REST_GROUPS_SCENES;
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;

        if (route->partCount >= 6)
        {
            uint16_t scene = RestResource_Id(route->parts[5]);

            out->hasScene = (scene != 0 && scene < 256) || DcStr_EqualText(route->parts[5], "0");
            out->scene = (uint8_t)scene;
            out->kind = REST_GROUPS_SCENE;
            out->isMethodKnown = isGet || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH ||
                                 method == HTTP_METHOD_DELETE;
        }

        if (route->partCount == 7 && DcStr_EqualText(route->parts[6], "store"))
        {
            out->kind = REST_GROUPS_SCENE_STORE;
            out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
        }
        else if (route->partCount == 7 && DcStr_EqualText(route->parts[6], "recall"))
        {
            out->kind = REST_GROUPS_SCENE_RECALL;
            out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;

            if (DcStr_EqualText(route->parts[5], "next"))
                out->step = 1;
            else if (DcStr_EqualText(route->parts[5], "prev"))
                out->step = -1;
        }
        else if (route->partCount == 7)
        {
            out->kind = REST_GROUPS_NONE;
        }
    }
    else if (route->partCount == 5 && DcStr_EqualText(route->parts[4], "action"))
    {
        out->kind = REST_GROUPS_ACTION;
        out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
        out->id = RestResource_Id(route->parts[3]);
        out->hasId = out->id != 0 || DcStr_EqualText(route->parts[3], "0");
    }
    else if (route->partCount == 4)
    {
        out->kind = REST_GROUPS_GROUP;
        out->isMethodKnown = isGet || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH ||
                             method == HTTP_METHOD_DELETE;

        /* legacy's All group is /groups/0 */
        out->id = RestResource_Id(route->parts[3]);
        out->hasId = out->id != 0 || DcStr_EqualText(route->parts[3], "0");
    }
}

const ModelGroup *RestGroups_Find(const Model *model, uint16_t id)
{
    uint16_t address = id;
    uint32_t i;

    if (id == 0)
        address = model->groups.allAddress;

    for (i = 0; address != 0 && i < model->groups.count; i++)
    {
        if (model->groups.groups[i].address == address && !model->groups.groups[i].isDeleted)
            return &model->groups.groups[i];
    }

    return 0;
}

/* 1 when the light entry lists the group of address */
static int restGroupsHasLight(const ModelRestId *light, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < light->groupCount; i++)
    {
        if (light->groups[i] == address)
            return 1;
    }

    return 0;
}

/* a light's item of name, its value's; 0 when it has none */
static const ModelItem *restGroupsLightItem(const Model *model, uint16_t id, const char *name)
{
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t resource;
    uint32_t i;

    device = RestResource_Find(model, 1, id, &resource);

    if (!device)
        return 0;

    sub = &model->resources[device->firstResource + resource];

    for (i = 0; i < sub->itemCount; i++)
    {
        if (DcStr_EqualText(DcAtoms_Text(model->atoms, model->items[sub->firstItem + i].def->name), name))
            return Model_Value(model, &model->items[sub->firstItem + i]);
    }

    return 0;
}

/* a text list of ids, as a group's row keeps it ("1,2"), as a JSON list of strings */
static void restGroupsIdList(DcStr text, JsonWrite *out)
{
    uint32_t start = 0;
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; i <= text.length; i++)
    {
        if (i < text.length && text.text[i] != ',')
            continue;

        if (i > start)
            JsonWrite_String(out, DcStr_Make(text.text + start, i - start));

        start = i + 1;
    }

    JsonWrite_ArrayEnd(out);
}

void RestGroups_State(const Model *model, uint16_t address, int *anyOn, int *allOn)
{
    const ModelItem *on;
    const ModelItem *reachable;
    uint32_t onCount = 0;
    uint32_t reachableCount = 0;
    uint32_t i;

    for (i = 0; i < model->lights.count; i++)
    {
        if (!restGroupsHasLight(&model->lights.entries[i], address))
            continue;

        on = restGroupsLightItem(model, model->lights.entries[i].id, "state/on");
        reachable = restGroupsLightItem(model, model->lights.entries[i].id, "state/reachable");

        if (on && on->isSet && reachable && reachable->isSet && reachable->number != 0)
        {
            reachableCount++;
            onCount += on->number != 0;
        }
    }

    *anyOn = onCount > 0;
    *allOn = reachableCount > 0 && onCount == reachableCount;
}

/* The group's object, its etag included when etag is given. */
static void restGroupsWrite(const Model *model, const ModelGroup *group, uint16_t id, const char *etag, JsonWrite *out)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    const ModelGroupAction *action = &group->action;
    const ModelRestId *light;
    U_SStream ss;
    DcStr type = DC_TEXT_GET(group->type);
    DcStr colormode = DC_STR("hs");
    int64_t bri = 127;
    int64_t sat = 127;
    uint32_t i;
    int anyOn;
    int allOn;

    if (type.length == 0)
        type = DC_STR("LightGroup");

    if (action->isSet)
    {
        bri = action->bri;
        sat = action->sat;
    }

    if (action->isSet && action->colormode[0] != '\0')
        colormode = DcStr_Bounded(action->colormode, sizeof(action->colormode));

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("action"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("alert"));
    JsonWrite_String(out, DC_STR("none"));
    JsonWrite_Key(out, DC_STR("bri"));
    JsonWrite_Int(out, bri);
    JsonWrite_Key(out, DC_STR("colormode"));
    JsonWrite_String(out, colormode);
    JsonWrite_Key(out, DC_STR("ct"));
    JsonWrite_Int(out, action->ct);
    JsonWrite_Key(out, DC_STR("effect"));
    JsonWrite_String(out, DC_STR("none"));
    JsonWrite_Key(out, DC_STR("hue"));
    JsonWrite_Int(out, action->hue);
    JsonWrite_Key(out, DC_STR("on"));
    JsonWrite_Bool(out, action->on);
    JsonWrite_Key(out, DC_STR("sat"));
    JsonWrite_Int(out, sat);
    JsonWrite_Key(out, DC_STR("scene"));

    if (action->hasScene)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, action->scene);
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    }
    else
    {
        JsonWrite_String(out, DC_STR(""));
    }
    JsonWrite_Key(out, DC_STR("xy"));
    JsonWrite_ArrayBegin(out);
    JsonWrite_Double(out, (double)action->x / 65535.0);
    JsonWrite_Double(out, (double)action->y / 65535.0);
    JsonWrite_ArrayEnd(out);
    JsonWrite_ObjectEnd(out);

    if (DcStr_EqualText(type, "Room"))
    {
        JsonWrite_Key(out, DC_STR("class"));
        JsonWrite_String(out, DC_TEXT_GET(group->className));
    }

    JsonWrite_Key(out, DC_STR("devicemembership"));
    restGroupsIdList(DC_TEXT_GET(group->deviceMembership), out);

    if (etag)
    {
        JsonWrite_Key(out, DC_STR("etag"));
        JsonWrite_String(out, DcStr_Bounded(etag, REST_RESOURCE_ETAG_LENGTH));
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));

    /* its lights: each that lists it, as legacy's groupToMap walks its nodes */
    JsonWrite_Key(out, DC_STR("lights"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < model->lights.count; i++)
    {
        light = &model->lights.entries[i];

        if (!restGroupsHasLight(light, group->address))
            continue;

        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, light->id);
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));

    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_TEXT_GET(group->name));
    /* its scenes, legacy's id, name, transitiontime and lightcount, by their id */
    JsonWrite_Key(out, DC_STR("scenes"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < 256; i++)
    {
        const ModelScene *scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

        if (!scene || scene->isDeleted)
            continue;

        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, i);
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("id"));
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_Key(out, DC_STR("lightcount"));
        JsonWrite_Int(out, scene->lightCount);
        JsonWrite_Key(out, DC_STR("name"));
        JsonWrite_String(out, DC_TEXT_GET(scene->name));
        JsonWrite_Key(out, DC_STR("transitiontime"));
        JsonWrite_Int(out, scene->tt);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_ObjectBegin(out);
    RestGroups_State(model, group->address, &anyOn, &allOn);
    JsonWrite_Key(out, DC_STR("all_on"));
    JsonWrite_Bool(out, allOn);
    JsonWrite_Key(out, DC_STR("any_on"));
    JsonWrite_Bool(out, anyOn);
    JsonWrite_ObjectEnd(out);
    JsonWrite_Key(out, DC_STR("type"));
    JsonWrite_String(out, type);

    if (DC_TEXT_GET(group->uniqueId).length > 0)
    {
        JsonWrite_Key(out, DC_STR("uniqueid"));
        JsonWrite_String(out, DC_TEXT_GET(group->uniqueId));
    }

    JsonWrite_ObjectEnd(out);
}

int RestGroups_Group(const Model *model, uint16_t id, JsonWrite *out)
{
    char etag[REST_RESOURCE_ETAG_LENGTH + 1];
    const ModelGroup *group = RestGroups_Find(model, id);
    JsonWrite scratch;
    U_SStream ss;
    DcStr text;

    if (!group)
        return 0;

    /* the etag of all it shows but it, as a light's */
    JsonWrite_Init(&scratch, s_scratch, sizeof(s_scratch));
    restGroupsWrite(model, group, group->address, 0, &scratch);

    if (JsonWrite_Finish(&scratch, &text) != DC_OK)
        text = DcStr_Make("", 0);

    U_sstream_init(&ss, etag, sizeof(etag));
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(DC_FNV1A_64_OFFSET, text.text, text.length), 16, 0);
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(0x84222325cbf29ce4u, text.text, text.length), 16, 0);
    restGroupsWrite(model, group, group->address, etag, out);
    return 1;
}

void RestGroups_List(const Model *model, JsonWrite *out)
{
    char texts[MODEL_GROUP_MAX][REST_RESOURCE_ID_TEXT_MAX];
    uint16_t ids[MODEL_GROUP_MAX];
    uint32_t order[MODEL_GROUP_MAX];
    const ModelGroup *group;
    U_SStream ss;
    uint32_t count = 0;
    uint32_t swap;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < model->groups.count; i++)
    {
        group = &model->groups.groups[i];

        if (group->isDeleted || group->address == model->groups.allAddress)
            continue;

        ids[count] = group->address;
        U_sstream_init(&ss, texts[count], REST_RESOURCE_ID_TEXT_MAX);
        U_sstream_put_ulonglong(&ss, group->address);
        order[count] = count;
        count++;
    }

    /* by the id's text, as a QMap orders legacy's keys */
    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && JsonWrite_KeyCompare(DcStr_Bounded(texts[order[j - 1]], REST_RESOURCE_ID_TEXT_MAX),
                                                  DcStr_Bounded(texts[order[j]], REST_RESOURCE_ID_TEXT_MAX)) > 0; j--)
        {
            swap = order[j];
            order[j] = order[j - 1];
            order[j - 1] = swap;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, DcStr_Bounded(texts[order[i]], REST_RESOURCE_ID_TEXT_MAX));
        (void)RestGroups_Group(model, ids[order[i]], out);
    }

    JsonWrite_ObjectEnd(out);
}

void RestGroups_OfLight(const Model *model, uint16_t lightId, JsonWrite *out)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    const ModelRestId *light = ModelRestIds_ById(&model->lights, lightId);
    U_SStream ss;
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; light && i < light->groupCount; i++)
    {
        U_sstream_init(&ss, text, sizeof(text));

        if (light->groups[i] == model->groups.allAddress)
            U_sstream_put_ulonglong(&ss, 0);
        else
            U_sstream_put_ulonglong(&ss, light->groups[i]);

        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    }

    JsonWrite_ArrayEnd(out);
}

static const RestBodyKey *restGroupsKey(const RestBody *body, const char *name)
{
    uint32_t i;

    for (i = 0; i < body->count; i++)
    {
        if (Dc_streq(body->keys[i].name, name))
            return &body->keys[i];
    }

    return 0;
}

/* a key's text without the white space around it, as legacy's trimmed() */
static DcStr restGroupsTrimmed(const RestBodyKey *key)
{
    uint32_t length = Dc_strnlen(key->text, sizeof(key->text));
    uint32_t start = 0;

    while (start < length && (key->text[start] == ' ' || key->text[start] == '\t' || key->text[start] == '\n' ||
                              key->text[start] == '\r'))
        start++;

    while (length > start && (key->text[length - 1] == ' ' || key->text[length - 1] == '\t' ||
                              key->text[length - 1] == '\n' || key->text[length - 1] == '\r'))
        length--;

    return DcStr_Make(key->text + start, length - start);
}

/* One error alone, at address, its description of a, b, c and d. */
static void restGroupsFault(RestAnswer *answer, uint16_t status, uint32_t type, DcStr address, const char *a,
                            const char *b, const char *c, const char *d)
{
    char text[160];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    U_sstream_put_str(&ss, c);
    U_sstream_put_str(&ss, d);
    RestApi_Error(answer, status, type, address, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* "/groups/<id><rest>" into out */
static DcStr restGroupsAddress(uint16_t id, const char *rest, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/groups/");
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, rest);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

static void restGroupsSuccess(JsonWrite *out, DcStr address, DcStr raw)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("success"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, address);
    JsonWrite_Raw(out, raw);
    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
}

void RestGroups_Create(const Model *model, const char *body, uint32_t length, const RestGroupsWriter *writer,
                       RestAnswer *answer)
{
    const RestBodyKey *name;
    const RestBodyKey *type;
    const RestBodyKey *className;
    const RestBodyKey *uniqueId;
    char text[REST_RESOURCE_ID_TEXT_MAX];
    DcStr typeText = DC_STR("LightGroup");
    DcStr classText = DC_STR("Other");
    DcStr uniqueText = DC_STR("");
    U_SStream ss;
    uint16_t made;
    uint32_t i;
    int isType = 0;

    (void)model;

    if (RestBody_Parse(body, length, &s_body) != DC_OK)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/groups"), DC_STR("body contains invalid JSON"));
        return;
    }

    type = restGroupsKey(&s_body, "type");

    if (type)
    {
        for (i = 0; i < sizeof(s_types) / sizeof(s_types[0]); i++)
            isType = isType || (type->value == REST_BODY_STRING && Dc_streq(type->text, s_types[i]));

        if (!isType)
        {
            restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ", type->text,
                            ", for parameter, type", "");
            return;
        }

        typeText = DcStr_Bounded(type->text, sizeof(type->text));
    }

    className = restGroupsKey(&s_body, "class");

    if (className && DcStr_EqualText(typeText, "Room"))
    {
        if (className->value != REST_BODY_STRING || className->text[0] == '\0' ||
            Dc_strnlen(className->text, sizeof(className->text)) > MODEL_GROUP_TYPE_MAX)
        {
            restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ", className->text,
                            ", for parameter, class", "");
            return;
        }

        classText = DcStr_Bounded(className->text, sizeof(className->text));
    }

    uniqueId = restGroupsKey(&s_body, "uniqueid");

    if (uniqueId)
    {
        i = Dc_strnlen(uniqueId->text, sizeof(uniqueId->text));

        if (uniqueId->value != REST_BODY_STRING || (i != 11 && i != 14))
        {
            restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ", uniqueId->text,
                            ", for parameter, uniqueid", "");
            return;
        }

        uniqueText = DcStr_Bounded(uniqueId->text, sizeof(uniqueId->text));
    }

    name = restGroupsKey(&s_body, "name");

    if (!name)
    {
        RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/groups"), DC_STR("missing parameters in body"));
        return;
    }

    if (name->value != REST_BODY_STRING || restGroupsTrimmed(name).length == 0 ||
        restGroupsTrimmed(name).length > REST_GROUPS_NAME_MAX)
    {
        restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ", name->text,
                        ", for parameter, name", "");
        return;
    }

    made = writer->make(writer->context, restGroupsTrimmed(name), typeText, classText,
                        uniqueText);

    if (made == 0)
    {
        RestApi_Error(answer, 400, REST_ERR_GROUP_TABLE_FULL, DC_STR("/groups"),
                      DC_STR("group could not be created. Group table is full."));
        return;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, made);
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("success"));
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("id"));
    JsonWrite_String(&answer->json, DcStr_Make(text, U_sstream_pos(&ss)));
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

/* a JSON list of strings, as text "a,b"; 0 when it is no such list, or does not fit */
static int restGroupsListText(DcStr raw, char *out, uint32_t cap)
{
    JsonParseToken tokens[REST_GROUPS_LIST_TOKENS];
    char item[REST_RESOURCE_ID_TEXT_MAX + 32];
    JsonParse parse;
    uint32_t used = 0;
    uint32_t length;
    uint32_t i;

    out[0] = '\0';

    if (JsonParse_Document(&parse, raw.text, raw.length, tokens, REST_GROUPS_LIST_TOKENS) != DC_OK ||
        !JsonParse_IsArray(&parse, 0))
        return 0;

    for (i = 0; i < JsonParse_Count(&parse, 0); i++)
    {
        if (!JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item)))
            return 0;

        length = Dc_strnlen(item, sizeof(item));

        if (used + length + 2 > cap)
            return 0;

        if (used > 0)
            out[used++] = ',';

        Dc_memcpy(out + used, item, length);
        used += length;
        out[used] = '\0';
    }

    return 1;
}

/* What a PUT's lights did, as legacy's setGroupAttributes tells it. */
typedef enum RestGroupsLightsResult
{
    REST_GROUPS_LIGHTS_DONE = 0,            /* its success told */
    REST_GROUPS_LIGHTS_UNKNOWN = 1,         /* a light not known: its error, no success, none removed */
    REST_GROUPS_LIGHTS_BAD = 2              /* no list of texts: 400, no success, none removed */
} RestGroupsLightsResult;

/* lights: the group's lights after the call; each listed added (one at its groups' limit an
   error 302, the success told all the same), each other removed once every one is known. */
static RestGroupsLightsResult restGroupsLights(const Model *model, const ModelGroup *group, uint16_t id, DcStr raw,
                                               const RestGroupsWriter *writer, JsonWrite *out)
{
    const ModelRestId *light;
    JsonParseToken tokens[REST_GROUPS_LIST_TOKENS];
    char item[REST_RESOURCE_ID_TEXT_MAX + 32];
    char address[48];
    char text[160];
    uint16_t listed[MODEL_REST_ID_MAX];
    uint32_t count = 0;
    JsonParse parse;
    U_SStream ss;
    uint16_t lightId;
    uint32_t i;
    uint32_t j;
    int isListed;
    int isAll = 1;

    if (JsonParse_Document(&parse, raw.text, raw.length, tokens, REST_GROUPS_LIST_TOKENS) != DC_OK ||
        !JsonParse_IsArray(&parse, 0))
        return REST_GROUPS_LIGHTS_BAD;

    for (i = 0; i < JsonParse_Count(&parse, 0); i++)
    {
        if (!JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item)))
            return REST_GROUPS_LIGHTS_BAD;
    }

    for (i = 0; i < JsonParse_Count(&parse, 0) && count < MODEL_REST_ID_MAX; i++)
    {
        (void)JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item));
        lightId = RestResource_Id(DcStr_Bounded(item, sizeof(item)));
        light = 0;

        if (lightId != 0)
            light = ModelRestIds_ById(&model->lights, lightId);

        if (!light)
        {
            U_sstream_init(&ss, text, sizeof(text));
            U_sstream_put_str(&ss, " device, ");
            U_sstream_put_str(&ss, item);
            U_sstream_put_str(&ss, ", could not be added to group. Device does not exist.");
            RestApi_ErrorEntry(out, REST_ERR_INVALID_VALUE, restGroupsAddress(id, "/lights", address, sizeof(address)),
                               DcStr_Make(text, U_sstream_pos(&ss)));
            isAll = 0;
            continue;
        }

        listed[count++] = lightId;

        if (!writer->addLight(writer->context, lightId, group->address))
        {
            char lightAddress[64];

            U_sstream_init(&ss, lightAddress, sizeof(lightAddress));
            U_sstream_put_str(&ss, "/lights/");
            U_sstream_put_str(&ss, item);
            U_sstream_init(&ss, text, sizeof(text));
            U_sstream_put_str(&ss, " Could not add ");
            U_sstream_put_str(&ss, DC_TEXT_GET(light->name).text);
            U_sstream_put_str(&ss, " to group. Group capacity of the device is reached.");
            RestApi_ErrorEntry(out, REST_ERR_DEVICE_GROUP_TABLE_FULL,
                               restGroupsAddress(id, lightAddress, address, sizeof(address)),
                               DcStr_Make(text, U_sstream_pos(&ss)));
        }
    }

    if (!isAll)
        return REST_GROUPS_LIGHTS_UNKNOWN;

    /* the lights it had and the list does not name */
    for (i = 0; i < model->lights.count; i++)
    {
        isListed = 0;

        for (j = 0; j < count; j++)
            isListed = isListed || listed[j] == model->lights.entries[i].id;

        for (j = 0; !isListed && j < model->lights.entries[i].groupCount; j++)
        {
            if (model->lights.entries[i].groups[j] == group->address)
            {
                (void)writer->removeLight(writer->context, model->lights.entries[i].id, group->address);
                break;
            }
        }
    }

    return REST_GROUPS_LIGHTS_DONE;
}

int RestGroups_Set(const Model *model, uint16_t id, const char *body, uint32_t length,
                   const RestGroupsWriter *writer, RestAnswer *answer)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    const RestBodyKey *key;
    RestGroupsLightsResult lights;
    char address[48];
    char list[MODEL_GROUP_LIST_TEXT_MAX];

    if (!group)
        return 0;

    if (RestBody_Parse(body, length, &s_body) != DC_OK)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, restGroupsAddress(id, "", address, sizeof(address)),
                      DC_STR("body contains invalid JSON"));
        return 1;
    }

    /* every value checked first, the first fault alone */
    key = restGroupsKey(&s_body, "class");

    if (key && (!DcStr_EqualText(DC_TEXT_GET(group->type), "Room") || key->value != REST_BODY_STRING ||
                key->text[0] == '\0'))
    {
        restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ", key->text,
                        ", for parameter, class", "");
        return 1;
    }

    key = restGroupsKey(&s_body, "name");

    if (key && (key->value != REST_BODY_STRING || restGroupsTrimmed(key).length > REST_GROUPS_NAME_MAX))
    {
        char parameter[64];

        (void)restGroupsAddress(id, "/name", parameter, sizeof(parameter));
        restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, restGroupsAddress(id, "", address, sizeof(address)),
                        "invalid value, ", key->text, ", for parameter, ", parameter);
        return 1;
    }

    key = restGroupsKey(&s_body, "hidden");

    if (key && key->value != REST_BODY_BOOL)
    {
        char parameter[64];

        (void)restGroupsAddress(id, "/hidden", parameter, sizeof(parameter));
        restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, restGroupsAddress(id, "", address, sizeof(address)),
                        "invalid value for parameter, ", parameter, "", "");
        return 1;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);

    key = restGroupsKey(&s_body, "class");

    if (key && writer->setText(writer->context, group->address, MODEL_GROUP_FIELD_CLASS,
                               DcStr_Bounded(key->text, sizeof(key->text))))
        restGroupsSuccess(&answer->json, restGroupsAddress(id, "/class", address, sizeof(address)), key->raw);

    key = restGroupsKey(&s_body, "name");

    /* legacy's success tells the name trimmed, as it is set */
    if (key && writer->setText(writer->context, group->address, MODEL_GROUP_FIELD_NAME, restGroupsTrimmed(key)))
    {
        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DC_STR("success"));
        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, restGroupsAddress(id, "/name", address, sizeof(address)));
        JsonWrite_String(&answer->json, restGroupsTrimmed(key));
        JsonWrite_ObjectEnd(&answer->json);
        JsonWrite_ObjectEnd(&answer->json);
    }

    key = restGroupsKey(&s_body, "hidden");

    if (key && writer->setHidden(writer->context, group->address, key->number != 0))
        restGroupsSuccess(&answer->json, restGroupsAddress(id, "/hidden", address, sizeof(address)), key->raw);

    key = restGroupsKey(&s_body, "lights");

    if (key)
    {
        lights = restGroupsLights(model, group, id, key->raw, writer, &answer->json);

        if (lights == REST_GROUPS_LIGHTS_BAD)
            answer->status = 400;

        if (lights == REST_GROUPS_LIGHTS_DONE)
            restGroupsSuccess(&answer->json, restGroupsAddress(id, "/lights", address, sizeof(address)), key->raw);
    }

    key = restGroupsKey(&s_body, "multideviceids");

    if (key && restGroupsListText(key->raw, list, sizeof(list)) &&
        writer->setText(writer->context, group->address, MODEL_GROUP_FIELD_MULTI_DEVICE_IDS,
                        DcStr_Bounded(list, sizeof(list))))
        restGroupsSuccess(&answer->json, restGroupsAddress(id, "/multideviceids", address, sizeof(address)), key->raw);

    key = restGroupsKey(&s_body, "lightsequence");

    if (key && restGroupsListText(key->raw, list, sizeof(list)) &&
        writer->setText(writer->context, group->address, MODEL_GROUP_FIELD_LIGHT_SEQUENCE,
                        DcStr_Bounded(list, sizeof(list))))
        restGroupsSuccess(&answer->json, restGroupsAddress(id, "/lightsequence", address, sizeof(address)), key->raw);

    JsonWrite_ArrayEnd(&answer->json);
    return 1;
}

int RestGroups_Delete(const Model *model, uint16_t id, const RestGroupsWriter *writer, RestAnswer *answer)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    char text[REST_RESOURCE_ID_TEXT_MAX];
    U_SStream ss;

    if (!group || id == 0 || group->address == model->groups.allAddress)
        return 0;

    if (writer->remove(writer->context, group->address) != DC_OK)
    {
        RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DC_STR("/groups"), DC_STR("Internal error, 951"));
        return 1;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("success"));
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("id"));
    JsonWrite_String(&answer->json, DcStr_Make(text, U_sstream_pos(&ss)));
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
    return 1;
}

#define REST_GROUPS_ACTION_MAX 4            /* on, bri, ct, off */

/* What one PUT …/action takes and answers; the core thread's alone. */
typedef struct RestGroupsActionCall
{
    DeviceCommandIn commands[REST_GROUPS_ACTION_MAX];
    DeviceTarget params[REST_GROUPS_ACTION_MAX * 2];
    uint32_t commandCount;
    uint32_t paramCount;
} RestGroupsActionCall;

static RestGroupsActionCall s_action;

static void restGroupsCommand(RestGroupsActionCall *call, const char *name, const char *param, int64_t value,
                              int hasTt, int64_t tt)
{
    DeviceCommandIn *command = &call->commands[call->commandCount++];

    command->name = name;
    command->params = &call->params[call->paramCount];
    command->paramCount = 0;

    if (param)
    {
        call->params[call->paramCount].name = param;
        call->params[call->paramCount++].value = Js_Number((double)value);
        command->paramCount++;
    }

    if (param && hasTt)
    {
        call->params[call->paramCount].name = "transitiontime";
        call->params[call->paramCount++].value = Js_Number((double)tt);
        command->paramCount++;
    }
}

/* a key's success at /groups/<id>/action/<key> */
static void restGroupsActionSuccess(JsonWrite *out, uint16_t id, const char *key, int isBool, int64_t value)
{
    char address[64];
    char rest[32];
    U_SStream ss;

    U_sstream_init(&ss, rest, sizeof(rest));
    U_sstream_put_str(&ss, "/action/");
    U_sstream_put_str(&ss, key);
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("success"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, restGroupsAddress(id, rest, address, sizeof(address)));

    if (isBool)
        JsonWrite_Bool(out, value != 0);
    else
        JsonWrite_Int(out, value);

    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
}

int RestGroups_Act(const Model *model, uint16_t id, const char *body, uint32_t length, const RestGroupsWriter *writer,
                   RestAnswer *answer)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    RestGroupsActionCall *call = &s_action;
    ModelGroupAction action;
    const RestBodyKey *key;
    char address[64];
    char parameter[64];
    char rest[32];
    U_SStream ss;
    int64_t bri = 0;
    int64_t ct = 0;
    int64_t tt = 0;
    uint32_t i;
    int hasOn = 0;
    int isOn = 0;
    int hasBri = 0;
    int hasCt = 0;
    int hasTt = 0;
    int anyOn;
    int allOn;

    /* legacy's All group switched only when it is kept (--all-group) */
    if (!group || (id == 0 && !model->groups.isAllKept))
        return 0;

    Dc_memset(call, 0, sizeof(*call));
    (void)restGroupsAddress(id, "/action", address, sizeof(address));

    if (RestBody_Parse(body, length, &s_body) != DC_OK)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DcStr_Bounded(address, sizeof(address)),
                      DC_STR("body contains invalid JSON"));
        return 1;
    }

    /* every key checked first, the first fault alone, as /lights */
    for (i = 0; i < s_body.count; i++)
    {
        key = &s_body.keys[i];
        U_sstream_init(&ss, rest, sizeof(rest));
        U_sstream_put_str(&ss, "/action/");
        U_sstream_put_str(&ss, key->name);
        (void)restGroupsAddress(id, rest, parameter, sizeof(parameter));

        if (Dc_streq(key->name, "on") || Dc_streq(key->name, "toggle"))
        {
            if (key->value != REST_BODY_BOOL)
            {
                restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(parameter, sizeof(parameter)),
                                "invalid value, ", key->text, ", for parameter, ", key->name);
                return 1;
            }

            /* toggle: on when none of its lights is, as legacy's any_on decides */
            if (Dc_streq(key->name, "toggle") && key->number == 0)
                continue;

            hasOn = 1;
            isOn = key->number != 0;

            if (Dc_streq(key->name, "toggle"))
            {
                RestGroups_State(model, group->address, &anyOn, &allOn);
                isOn = !anyOn;
            }
        }
        else if (Dc_streq(key->name, "bri") || Dc_streq(key->name, "ct") || Dc_streq(key->name, "transitiontime"))
        {
            /* legacy's bounds: bri below 256, a colour temperature and a transition time 65535 */
            double max = 65535.0;

            if (Dc_streq(key->name, "bri"))
                max = 255.0;

            if (key->value != REST_BODY_NUMBER || !key->isInteger || key->number < 0 || key->number > max)
            {
                restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(parameter, sizeof(parameter)),
                                "invalid value, ", key->text, ", for parameter, ", key->name);
                return 1;
            }

            if (Dc_streq(key->name, "bri"))
            {
                hasBri = 1;
                bri = restGroupsClamp((int64_t)key->number, 1, 254);
            }
            else if (Dc_streq(key->name, "ct"))
            {
                hasCt = 1;
                ct = (int64_t)key->number;
            }
            else
            {
                hasTt = 1;
                tt = restGroupsClamp((int64_t)key->number, 0, 0xfffe);
            }
        }
        else
        {
            restGroupsFault(answer, 400, REST_ERR_PARAMETER_NOT_AVAILABLE, DcStr_Bounded(parameter, sizeof(parameter)),
                            "parameter, ", key->name, ", not available", "");
            return 1;
        }
    }

    if (!hasOn && !hasBri && !hasCt)
    {
        RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, DcStr_Bounded(address, sizeof(address)),
                      DC_STR("missing parameter to set group action"));
        return 1;
    }

    /* the commands in /lights' order: on, bri, ct, off */
    if (hasOn && isOn && !hasBri)
        restGroupsCommand(call, "on", 0, 0, 0, 0);

    if (hasBri && !(hasOn && !isOn))
        restGroupsCommand(call, "bri", "bri", bri, hasTt, tt);

    if (hasCt)
        restGroupsCommand(call, "ct", "ct", ct, hasTt, tt);

    if (hasOn && !isOn)
        restGroupsCommand(call, "off", 0, 0, 0, 0);

    action = group->action;
    action.isSet = 1;

    if (hasOn)
        action.on = (uint8_t)isOn;

    if (hasBri && !(hasOn && !isOn))
    {
        action.on = 1;
        action.bri = (uint8_t)bri;
    }

    if (hasCt)
    {
        action.ct = (uint16_t)ct;
        Dc_memcpy(action.colormode, "ct", 3);
    }

    if (writer->act(writer->context, group->address, call->commands, call->commandCount, (uint32_t)tt * 100u + 4u * 100u,
                    &action) != DEVICE_REFUSED_NONE)
    {
        RestApi_Error(answer, 503, REST_ERR_INTERNAL, DcStr_Bounded(address, sizeof(address)),
                      DC_STR("Internal error, 951"));
        return 1;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);

    if (hasOn)
        restGroupsActionSuccess(&answer->json, id, "on", 1, isOn);

    if (hasBri && !(hasOn && !isOn))
        restGroupsActionSuccess(&answer->json, id, "bri", 0, bri);

    if (hasCt)
        restGroupsActionSuccess(&answer->json, id, "ct", 0, ct);

    if (hasTt)
        restGroupsActionSuccess(&answer->json, id, "transitiontime", 0, tt);

    JsonWrite_ArrayEnd(&answer->json);
    return 1;
}

int RestGroups_Event(const Model *model, uint16_t address, JsonWrite *out)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    U_SStream ss;
    uint16_t id = address;
    int anyOn;
    int allOn;

    /* legacy's All group is /groups/0, its id its address as groupToMap's */
    if (address == model->groups.allAddress)
        id = 0;

    if (!RestGroups_Find(model, id))
        return 0;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, address);

    RestGroups_State(model, address, &anyOn, &allOn);
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("changed"));
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DC_STR("groups"));
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("all_on"));
    JsonWrite_Bool(out, allOn);
    JsonWrite_Key(out, DC_STR("any_on"));
    JsonWrite_Bool(out, anyOn);
    JsonWrite_ObjectEnd(out);
    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_ObjectEnd(out);
    return 1;
}

/* "/groups/<id>/scenes/<sid><rest>" into out */
static DcStr restGroupsSceneAddress(uint16_t id, uint8_t scene, const char *rest, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/groups/");
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, "/scenes/");
    U_sstream_put_ulonglong(&ss, scene);
    U_sstream_put_str(&ss, rest);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

static void restGroupsSceneId(JsonWrite *out, uint8_t scene)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, scene);
    JsonWrite_ArrayBegin(out);
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("success"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
    JsonWrite_ArrayEnd(out);
}

/* 1 when a's decimal text comes before b's, as a QVariantMap orders its keys */
static int restGroupsTextBefore(uint32_t a, uint32_t b)
{
    char ta[4] = { 0, 0, 0, 0 };
    char tb[4] = { 0, 0, 0, 0 };
    U_SStream ss;

    U_sstream_init(&ss, ta, sizeof(ta));
    U_sstream_put_ulonglong(&ss, a);
    U_sstream_init(&ss, tb, sizeof(tb));
    U_sstream_put_ulonglong(&ss, b);
    return Dc_memcmp(ta, tb, sizeof(ta)) < 0;
}

int RestGroups_Scenes(const Model *model, uint16_t id, JsonWrite *out)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    const ModelScene *scene;
    char text[REST_RESOURCE_ID_TEXT_MAX];
    uint8_t ids[256];
    uint32_t count = 0;
    U_SStream ss;
    uint32_t i;
    uint32_t j;
    uint8_t sid;

    if (!group)
        return 0;

    for (i = 0; i < 256; i++)
    {
        scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

        if (scene && !scene->isDeleted)
            ids[count++] = (uint8_t)i;
    }

    /* legacy's QVariantMap: its keys in the order of their text */
    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && restGroupsTextBefore(ids[j], ids[j - 1]); j--)
        {
            sid = ids[j];
            ids[j] = ids[j - 1];
            ids[j - 1] = sid;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        scene = ModelScenes_FindConst(&model->scenes, group->address, ids[i]);
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, ids[i]);
        JsonWrite_Key(out, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("lights"));
        JsonWrite_ArrayBegin(out);

        for (j = 0; j < scene->lightCount; j++)
        {
            U_sstream_init(&ss, text, sizeof(text));
            U_sstream_put_ulonglong(&ss, scene->lights[j].lightId);
            JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
        }

        JsonWrite_ArrayEnd(out);
        JsonWrite_Key(out, DC_STR("name"));
        JsonWrite_String(out, DC_TEXT_GET(scene->name));
        JsonWrite_Key(out, DC_STR("transitiontime"));
        JsonWrite_Int(out, scene->tt);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ObjectEnd(out);
    return 1;
}

int RestGroups_Scene(const Model *model, uint16_t id, uint8_t sceneId, JsonWrite *out)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    const ModelScene *scene = 0;
    const ModelSceneLight *light;
    char text[REST_RESOURCE_ID_TEXT_MAX];
    U_SStream ss;
    double x;
    double y;
    uint32_t i;

    if (group)
        scene = ModelScenes_FindConst(&model->scenes, group->address, sceneId);

    if (!scene || scene->isDeleted)
        return 0;

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("lights"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < scene->lightCount; i++)
    {
        light = &scene->lights[i];
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, light->lightId);
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("bri"));
        JsonWrite_Int(out, light->bri);

        /* its colour of a light that has one, as legacy's hasColor asks */
        if (restGroupsLightItem(model, light->lightId, "state/colormode"))
        {
            JsonWrite_Key(out, DC_STR("colormode"));
            JsonWrite_String(out, DcStr_Bounded(light->colormode, sizeof(light->colormode)));

            if (Dc_streq(light->colormode, "ct"))
            {
                JsonWrite_Key(out, DC_STR("ct"));
                JsonWrite_Int(out, light->ct);
            }
            else if (Dc_streq(light->colormode, "hs"))
            {
                JsonWrite_Key(out, DC_STR("hue"));
                JsonWrite_Int(out, light->ehue);
            }
        }

        JsonWrite_Key(out, DC_STR("id"));
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_Key(out, DC_STR("on"));
        JsonWrite_Bool(out, light->on);

        if (restGroupsLightItem(model, light->lightId, "state/colormode") && Dc_streq(light->colormode, "hs"))
        {
            JsonWrite_Key(out, DC_STR("sat"));
            JsonWrite_Int(out, light->sat);
        }

        JsonWrite_Key(out, DC_STR("transitiontime"));
        JsonWrite_Int(out, light->tt);

        /* legacy's x and y, of 65535, at most 0.9961 */
        if (restGroupsLightItem(model, light->lightId, "state/colormode") && Dc_streq(light->colormode, "xy"))
        {
            x = (double)light->x / 65535.0;
            y = (double)light->y / 65535.0;

            if (x > 0.9961)
                x = 0.9961;

            if (y > 0.9961)
                y = 0.9961;

            JsonWrite_Key(out, DC_STR("x"));
            JsonWrite_Double(out, x);
            JsonWrite_Key(out, DC_STR("y"));
            JsonWrite_Double(out, y);
        }

        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_TEXT_GET(scene->name));
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_Int(out, 0);
    JsonWrite_ObjectEnd(out);
    return 1;
}

/* legacy's "resource, /groups/<id>/scenes/<what>, already exists" at /groups/<id>/scenes */
static void restGroupsDuplicate(RestAnswer *answer, const char *address, const char *what)
{
    char path[128];
    U_SStream ss;

    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_str(&ss, address);
    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, what);
    restGroupsFault(answer, 400, REST_ERR_DUPLICATE, DcStr_Bounded(address, 64), "resource, ", path, ", already exists",
                    "");
}

int RestGroups_SceneCreate(const Model *model, uint16_t id, const char *body, uint32_t length,
                           const RestGroupsWriter *writer, RestAnswer *answer)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    const ModelScene *other;
    const RestBodyKey *key;
    char address[64];
    char parameter[64];
    DcStr name = DC_STR("");
    uint8_t sceneId = 0;
    uint8_t made;
    uint32_t i;

    if (!group)
        return 0;

    (void)restGroupsAddress(id, "/scenes", address, sizeof(address));

    if (RestBody_Parse(body, length, &s_body) != DC_OK || s_body.count == 0)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, restGroupsAddress(id, "", parameter, sizeof(parameter)),
                      DC_STR("body contains invalid JSON"));
        return 1;
    }

    (void)restGroupsAddress(id, "/scenes/name", parameter, sizeof(parameter));
    key = restGroupsKey(&s_body, "name");

    if (key)
    {
        name = restGroupsTrimmed(key);

        if (key->value != REST_BODY_STRING || name.length > MODEL_SCENE_NAME_MAX)
        {
            restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(parameter, sizeof(parameter)),
                            "invalid value, ", key->text, ", for parameter, ", parameter);
            return 1;
        }

        /* a name another scene of the group has */
        for (i = 0; i < 256; i++)
        {
            other = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

            if (other && !other->isDeleted && DcStr_Equal(DC_TEXT_GET(other->name), name))
            {
                restGroupsDuplicate(answer, address, key->text);
                return 1;
            }
        }
    }

    key = restGroupsKey(&s_body, "id");

    if (key)
    {
        (void)restGroupsAddress(id, "/scenes/id", parameter, sizeof(parameter));

        if (key->value != REST_BODY_NUMBER || !key->isInteger || key->number < 0 || key->number > 255)
        {
            restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(parameter, sizeof(parameter)),
                            "invalid value, ", key->text, ", for parameter, ", parameter);
            return 1;
        }

        sceneId = (uint8_t)key->number;
        other = ModelScenes_FindConst(&model->scenes, group->address, sceneId);

        if (other && !other->isDeleted)
        {
            restGroupsDuplicate(answer, address, key->text);
            return 1;
        }
    }

    made = writer->sceneMake(writer->context, group->address, sceneId, name);

    if (made == 0)
    {
        RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DcStr_Bounded(address, sizeof(address)),
                      DC_STR("gateway busy"));
        return 1;
    }

    answer->status = 200;
    restGroupsSceneId(&answer->json, made);
    return 1;
}

/* the scene a recall's next or prev names: after the group's last recalled among its scenes,
   as legacy's recallScene steps; 0 when it has none */
static int restGroupsSceneStep(const Model *model, const ModelGroup *group, int step, uint8_t *out)
{
    uint8_t ids[256];
    uint32_t count = 0;
    uint32_t i;
    int index = -1;
    const ModelScene *scene;

    for (i = 0; i < 256; i++)
    {
        scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

        if (!scene || scene->isDeleted)
            continue;

        if (group->action.hasScene && group->action.scene == i)
            index = (int)count;

        ids[count++] = (uint8_t)i;
    }

    if (count == 0)
        return 0;

    if (index == -1 || count == 1)
        index = 0;
    else if (step < 0 && index > 0)
        index--;
    else if (step < 0)
        index = (int)count - 1;
    else if (index < (int)count - 1)
        index++;
    else
        index = 0;

    *out = ids[index];
    return 1;
}

int RestGroups_SceneSet(const Model *model, const RestGroupsRoute *path, HttpMethod method, const char *body,
                        uint32_t length, const RestGroupsWriter *writer, RestAnswer *answer)
{
    const ModelGroup *group = RestGroups_Find(model, path->id);
    const ModelScene *scene = 0;
    const RestBodyKey *key;
    char address[64];
    char parameter[80];
    uint8_t sceneId = path->scene;
    uint16_t tt = 0;
    int hasTt = 0;
    int isDone;

    if (!group)
        return 0;

    if (path->kind == REST_GROUPS_SCENE_RECALL && path->step != 0 &&
        !restGroupsSceneStep(model, group, path->step, &sceneId))
        return 0;

    if (path->hasScene || path->step != 0)
        scene = ModelScenes_FindConst(&model->scenes, group->address, sceneId);

    if (!scene || scene->isDeleted)
        return 0;

    (void)restGroupsSceneAddress(path->id, sceneId, "", address, sizeof(address));

    if (path->kind == REST_GROUPS_SCENE && method == HTTP_METHOD_DELETE)
    {
        (void)writer->sceneDelete(writer->context, group->address, sceneId);
        answer->status = 200;
        restGroupsSceneId(&answer->json, sceneId);
        return 1;
    }

    if (path->kind == REST_GROUPS_SCENE_RECALL)
    {
        if (!writer->sceneRecall(writer->context, group->address, sceneId))
        {
            RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DcStr_Bounded(address, sizeof(address)),
                          DC_STR("gateway busy"));
            return 1;
        }

        answer->status = 200;
        restGroupsSceneId(&answer->json, sceneId);
        return 1;
    }

    if (length > 0 && RestBody_Parse(body, length, &s_body) != DC_OK)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DcStr_Bounded(address, sizeof(address)),
                      DC_STR("body contains invalid JSON"));
        return 1;
    }

    if (length == 0)
        s_body.count = 0;

    if (path->kind == REST_GROUPS_SCENE_STORE)
    {
        key = restGroupsKey(&s_body, "transitiontime");

        if (key && (key->value != REST_BODY_NUMBER || !key->isInteger || key->number < 0 || key->number > 65535))
        {
            (void)restGroupsSceneAddress(path->id, sceneId, "/transitiontime", parameter, sizeof(parameter));
            restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(parameter, sizeof(parameter)),
                            "invalid value, ", key->text, ", for parameter transitiontime", "");
            return 1;
        }

        if (key)
        {
            hasTt = 1;
            tt = (uint16_t)key->number;
        }

        if (!writer->sceneStore(writer->context, group->address, sceneId, hasTt, tt))
        {
            RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DcStr_Bounded(address, sizeof(address)),
                          DC_STR("gateway busy"));
            return 1;
        }

        answer->status = 200;
        restGroupsSceneId(&answer->json, sceneId);
        return 1;
    }

    /* PUT …/scenes/<sid>: its name */
    key = restGroupsKey(&s_body, "name");
    (void)restGroupsSceneAddress(path->id, sceneId, "/name", parameter, sizeof(parameter));

    if (key && (key->value != REST_BODY_STRING || restGroupsTrimmed(key).length > MODEL_SCENE_NAME_MAX))
    {
        restGroupsFault(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(parameter, sizeof(parameter)),
                        "invalid value, ", key->text, ", for parameter, ", parameter);
        return 1;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    isDone = key && restGroupsTrimmed(key).length > 0 &&
             writer->sceneName(writer->context, group->address, sceneId, restGroupsTrimmed(key));

    if (isDone)
    {
        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DC_STR("success"));
        JsonWrite_ObjectBegin(&answer->json);
        JsonWrite_Key(&answer->json, DcStr_Bounded(parameter, sizeof(parameter)));
        JsonWrite_String(&answer->json, restGroupsTrimmed(key));
        JsonWrite_ObjectEnd(&answer->json);
        JsonWrite_ObjectEnd(&answer->json);
    }

    JsonWrite_ArrayEnd(&answer->json);
    return 1;
}
