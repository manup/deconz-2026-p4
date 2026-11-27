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

/* 1 when a's decimal text comes before b's */
static int restSchedulesBefore(uint16_t a, uint16_t b)
{
    char ta[6] = { 0, 0, 0, 0, 0, 0 };
    char tb[6] = { 0, 0, 0, 0, 0, 0 };
    U_SStream ss;

    U_sstream_init(&ss, ta, sizeof(ta));
    U_sstream_put_ulonglong(&ss, a);
    U_sstream_init(&ss, tb, sizeof(tb));
    U_sstream_put_ulonglong(&ss, b);
    return Dc_memcmp(ta, tb, sizeof(ta)) < 0;
}

void RestSchedules_List(const Schedules *schedules, JsonWrite *out)
{
    static uint16_t ids[SCHEDULE_MAX];
    char text[8];
    uint32_t count = 0;
    U_SStream ss;
    uint16_t swap;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < SCHEDULE_MAX; i++)
    {
        if (Schedules_Find(schedules, schedules->entries[i].id))
            ids[count++] = schedules->entries[i].id;
    }

    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && restSchedulesBefore(ids[j], ids[j - 1]); j--)
        {
            swap = ids[j];
            ids[j] = ids[j - 1];
            ids[j - 1] = swap;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, ids[i]);
        JsonWrite_Key(out, DcStr_Make(text, U_sstream_pos(&ss)));
        restSchedulesWrite(schedules, Schedules_Find(schedules, ids[i]), out);
    }

    JsonWrite_ObjectEnd(out);
}
