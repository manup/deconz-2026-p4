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
#include "json_canon.h"
#include "json_parse.h"
#include "u_sstream_ex.h"
#include "rest_id.h"
#include "rest_schedules.h"

#define REST_SCHEDULES_TOKENS 160

static void restSchedulesString(JsonParse *json, const char *key, const char *fallback, JsonWrite *out)
{
    JsonParseRef ref = JsonParse_Member(json, 0, key);

    JsonWrite_Key(out, DcStr_Bounded(key, 32));

    if (ref != JSON_PARSE_NONE && JsonParse_IsString(json, ref))
        JsonWrite_Raw(out, JsonParse_Extent(json, ref));
    else
        JsonWrite_String(out, DcStr_Bounded(fallback, 64));
}

static void restSchedulesWrite(const Schedules *schedules, const Schedule *schedule, JsonWrite *out)
{
    static char copy[SCHEDULE_TEXT_MAX];
    JsonParseToken tokens[REST_SCHEDULES_TOKENS];
    char time[DC_TIME_TEXT_LENGTH + 24];
    DcStr text = Schedules_Text(schedules, schedule);
    JsonParseRef ref;
    JsonParse json;
    int flag = 1;

    Dc_memcpy(copy, text.text, text.length);

    if (JsonParse_Document(&json, copy, text.length, tokens, REST_SCHEDULES_TOKENS) != DC_OK)
    {
        JsonWrite_ObjectBegin(out);
        JsonWrite_ObjectEnd(out);
        return;
    }

    JsonWrite_ObjectBegin(out);
    restSchedulesString(&json, "activation", "start", out);
    ref = JsonParse_Member(&json, 0, "autodelete");

    if (ref != JSON_PARSE_NONE)
        (void)JsonParse_Bool(&json, ref, &flag);

    JsonWrite_Key(out, DC_STR("autodelete"));
    JsonWrite_Bool(out, flag);
    JsonWrite_Key(out, DC_STR("command"));
    (void)JsonCanon_Write(&json, JsonParse_Member(&json, 0, "command"), 0, 0, out);

    if (JsonParse_Member(&json, 0, "created") != JSON_PARSE_NONE)
        restSchedulesString(&json, "created", "", out);

    restSchedulesString(&json, "description", "", out);
    restSchedulesString(&json, "etag", "", out);
    Schedules_TimeText(schedules, schedule, 1, time, sizeof(time));

    if (time[0] != '\0')
    {
        JsonWrite_Key(out, DC_STR("localtime"));
        JsonWrite_String(out, DcStr_Bounded(time, sizeof(time)));
    }

    restSchedulesString(&json, "name", "", out);

    /* a timer's start, legacy's starttime */
    if (schedule->kind == SCHEDULE_TIMER)
    {
        DcTime_UtcText((uint64_t)schedule->startS * 1000u, time);
        JsonWrite_Key(out, DC_STR("starttime"));
        JsonWrite_String(out, DcStr_Bounded(time, sizeof(time)));
    }

    JsonWrite_Key(out, DC_STR("status"));

    if (schedule->isEnabled)
        JsonWrite_String(out, DC_STR("enabled"));
    else
        JsonWrite_String(out, DC_STR("disabled"));

    Schedules_TimeText(schedules, schedule, 0, time, sizeof(time));
    JsonWrite_Key(out, DC_STR("time"));
    JsonWrite_String(out, DcStr_Bounded(time, sizeof(time)));
    JsonWrite_ObjectEnd(out);
}

int RestSchedules_Schedule(const Schedules *schedules, uint16_t id, JsonWrite *out)
{
    const Schedule *schedule = Schedules_Find(schedules, id);

    if (!schedule)
        return 0;

    restSchedulesWrite(schedules, schedule, out);
    return 1;
}

void RestSchedules_List(const Schedules *schedules, JsonWrite *out)
{
    static uint16_t ids[SCHEDULE_MAX];
    char text[REST_ID_TEXT_MAX];
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < SCHEDULE_MAX; i++)
    {
        if (Schedules_Find(schedules, schedules->entries[i].id))
            ids[count++] = schedules->entries[i].id;
    }

    RestId_Sort(ids, count);
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, RestId_Text(ids[i], text));
        restSchedulesWrite(schedules, Schedules_Find(schedules, ids[i]), out);
    }

    JsonWrite_ObjectEnd(out);
}

void RestSchedules_MakeError(const ScheduleFault *fault, RestAnswer *answer)
{
    DcStr address = DC_STR("/schedules");

    if (fault->refusal == SCHEDULE_REFUSED_MISSING)
        RestApi_ErrorOf(answer, 400, REST_ERR_MISSING_PARAMETER, address, "missing parameters in body", "", "", "");
    else if (fault->refusal == SCHEDULE_REFUSED_COMMAND)
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, address, "invalid value for parameter command", "", "",
                        "");
    else if (fault->refusal == SCHEDULE_REFUSED_NO_TIME)
        RestApi_ErrorOf(answer, 400, REST_ERR_MISSING_PARAMETER, address, "missing parameter time or localtime", "", "",
                        "");
    else if (fault->refusal == SCHEDULE_REFUSED_TIME)
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, address, "invalid value, ", fault->text,
                        ", for parameter time", "");
    else if (fault->refusal == SCHEDULE_REFUSED_FULL)
        /* legacy's createSchedule answers a full list with the sensors' list full */
        RestApi_ErrorOf(answer, 400, REST_ERR_SENSOR_LIST_FULL, address, "list full", "", "", "");
    else
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_JSON, address, "body contains invalid JSON", "", "", "");
}

/* one key's error of a PUT, as legacy writes it */
static void restSchedulesKeyError(const ScheduleKeyResult *result, DcStr address, JsonWrite *out)
{
    char description[200];
    U_SStream ss;

    U_sstream_init(&ss, description, sizeof(description));

    if (result->fault.refusal == SCHEDULE_REFUSED_JSON)
    {
        U_sstream_put_str(&ss, "body contains invalid JSON");
        RestApi_ErrorEntry(out, REST_ERR_INVALID_JSON, address, DcStr_Make(description, U_sstream_pos(&ss)));
        return;
    }

    if (result->fault.refusal == SCHEDULE_REFUSED_TIME)
        address = DC_STR("/schedules");

    if (result->fault.refusal == SCHEDULE_REFUSED_COMMAND || Dc_streq(result->key, "autodelete"))
    {
        U_sstream_put_str(&ss, "invalid value for parameter ");
        U_sstream_put_str(&ss, result->key);
    }
    else
    {
        U_sstream_put_str(&ss, "invalid value, ");
        U_sstream_put_str(&ss, result->fault.text);
        U_sstream_put_str(&ss, ", for parameter ");
        U_sstream_put_str(&ss, result->key);
    }

    RestApi_ErrorEntry(out, REST_ERR_INVALID_VALUE, address, DcStr_Make(description, U_sstream_pos(&ss)));
}

void RestSchedules_SetAnswer(uint16_t id, const ScheduleSetResult *result, RestAnswer *answer)
{
    char address[48];
    char keyAddress[64];
    const ScheduleKeyResult *key;
    U_SStream ss;
    uint32_t length;
    uint32_t i;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/schedules/");
    U_sstream_put_ulonglong(&ss, id);
    length = U_sstream_pos(&ss);
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);

    for (i = 0; i < result->count; i++)
    {
        key = &result->keys[i];

        if (key->fault.refusal != SCHEDULE_REFUSED_NONE)
        {
            restSchedulesKeyError(key, DcStr_Make(address, length), &answer->json);
            answer->status = 400;
            continue;
        }

        U_sstream_init(&ss, keyAddress, sizeof(keyAddress));
        U_sstream_put_strn(&ss, address, length);
        U_sstream_put_str(&ss, "/");
        U_sstream_put_str(&ss, key->key);
        RestApi_SuccessRaw(&answer->json, DcStr_Make(keyAddress, U_sstream_pos(&ss)), key->raw);
    }

    JsonWrite_ArrayEnd(&answer->json);

    if (result->isFull)
        answer->status = 503;
}
