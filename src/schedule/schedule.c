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
#include "json_canon.h"
#include "json_parse.h"
#include "u_sstream_ex.h"
#include "schedule.h"

#define SCHEDULE_TOKENS 160                 /* a schedule's JSON, its command's body among it */
#define SCHEDULE_TIME_TEXT_MAX 40           /* "R05/PT00:30:00A00:10:00" and its like */
#define SCHEDULE_DAY_S 86400

/* What a schedule's time says, read before it is set. */
typedef struct ScheduleTime
{
    uint8_t kind;
    uint8_t isLocal;
    uint8_t week;
    uint8_t recurring;
    uint32_t daySeconds;
    uint32_t timeoutS;
    uint32_t randomMaxS;
    int64_t onceS;
} ScheduleTime;

void Schedules_Init(Schedules *schedules, const ScheduleSink *sink)
{
    Dc_memset(schedules, 0, sizeof(*schedules));
    schedules->sink = *sink;
}

const Schedule *Schedules_Find(const Schedules *schedules, uint16_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < SCHEDULE_MAX; i++)
    {
        if (schedules->entries[i].id == id && !schedules->entries[i].isDeleted)
            return &schedules->entries[i];
    }

    return 0;
}

static Schedule *scheduleFind(Schedules *schedules, uint16_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < SCHEDULE_MAX; i++)
    {
        if (schedules->entries[i].id == id && !schedules->entries[i].isDeleted)
            return &schedules->entries[i];
    }

    return 0;
}

DcStr Schedules_Text(const Schedules *schedules, const Schedule *schedule)
{
    return DcStr_Make(schedules->pool + schedule->textAt, schedule->textLength);
}

static void scheduleFault(ScheduleFault *fault, uint32_t type, const char *address, const char *a, const char *b,
                          const char *c)
{
    U_SStream ss;

    fault->status = 400;
    fault->type = type;
    U_sstream_init(&ss, fault->address, sizeof(fault->address));
    U_sstream_put_str(&ss, address);
    U_sstream_init(&ss, fault->description, sizeof(fault->description));
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    U_sstream_put_str(&ss, c);
}

/* The pool's live text moved together, every schedule's in place, the room after it free. */
static void schedulePoolCompact(Schedules *schedules)
{
    Schedule *next;
    uint32_t at = 0;
    uint32_t i;

    for (;;)
    {
        next = 0;

        /* the lowest text not yet moved */
        for (i = 0; i < SCHEDULE_MAX; i++)
        {
            if (schedules->entries[i].id != 0 && schedules->entries[i].textAt >= at &&
                (!next || schedules->entries[i].textAt < next->textAt))
                next = &schedules->entries[i];
        }

        if (!next)
            break;

        Dc_memmove(schedules->pool + at, schedules->pool + next->textAt, next->textLength);
        next->textAt = at;
        at += next->textLength;

        /* an empty text moved alone */
        if (next->textLength == 0)
            at++;
    }

    schedules->poolUsed = at;
}

/* text kept as the schedule's JSON; 0 when the pool has no room for it */
static int scheduleKeepText(Schedules *schedules, Schedule *schedule, DcStr text)
{
    if (schedules->poolUsed + text.length > SCHEDULE_POOL_BYTES)
    {
        schedule->textLength = 0;
        schedulePoolCompact(schedules);
    }

    if (schedules->poolUsed + text.length > SCHEDULE_POOL_BYTES)
    {
        schedules->stats.full++;
        return 0;
    }

    Dc_memcpy(schedules->pool + schedules->poolUsed, text.text, text.length);
    schedule->textAt = schedules->poolUsed;
    schedule->textLength = text.length;
    schedules->poolUsed += text.length;
    return 1;
}

/* "hh:mm:ss", all of text: its seconds; -1 for anything else */
static int32_t scheduleClock(const char *text, uint32_t length)
{
    uint32_t i;

    if (length != 8 || text[2] != ':' || text[5] != ':')
        return -1;

    for (i = 0; i < 8; i++)
    {
        if (i != 2 && i != 5 && (text[i] < '0' || text[i] > '9'))
            return -1;
    }

    return ((text[0] - '0') * 10 + (text[1] - '0')) * 3600 + ((text[3] - '0') * 10 + (text[4] - '0')) * 60 +
           (text[6] - '0') * 10 + (text[7] - '0');
}

static uint32_t scheduleDigits(const char *text, uint32_t length, uint32_t *value)
{
    uint32_t i;

    *value = 0;

    for (i = 0; i < length && text[i] >= '0' && text[i] <= '9'; i++)
        *value = *value * 10 + (uint32_t)(text[i] - '0');

    return i;
}

/* A time as legacy's jsonToSchedule reads it; 0 for one it does not take. */
static int scheduleParseTime(const char *text, uint32_t length, int isLocal, ScheduleTime *out)
{
    const char *random = 0;
    uint32_t clockLength = length;
    uint32_t digits;
    uint32_t value;
    int32_t seconds;
    int64_t onceMs;
    int hasZone;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    out->isLocal = (uint8_t)(isLocal != 0);

    /* A hh:mm:ss, its random delay */
    for (i = 0; i < length; i++)
    {
        if (text[i] == 'A')
        {
            random = text + i + 1;
            clockLength = i;
            break;
        }
    }

    if (random)
    {
        seconds = scheduleClock(random, length - clockLength - 1);

        if (seconds < 0)
            return 0;

        out->randomMaxS = (uint32_t)seconds;
    }

    /* R<nn>/PThh:mm:ss */
    if (clockLength > 0 && text[0] == 'R')
    {
        digits = scheduleDigits(text + 1, clockLength - 1, &value);

        if (digits > 2 || 1 + digits + 3 > clockLength || text[1 + digits] != '/' || text[2 + digits] != 'P' ||
            text[3 + digits] != 'T')
            return 0;

        seconds = scheduleClock(text + 4 + digits, clockLength - 4 - digits);

        if (seconds <= 0 && out->randomMaxS == 0)
            return 0;

        out->kind = SCHEDULE_TIMER;
        out->timeoutS = (uint32_t)seconds;
        out->recurring = (uint8_t)value;
        return seconds >= 0;
    }

    /* PThh:mm:ss */
    if (clockLength > 2 && text[0] == 'P' && text[1] == 'T')
    {
        seconds = scheduleClock(text + 2, clockLength - 2);

        if (seconds <= 0 && out->randomMaxS == 0)
            return 0;

        out->kind = SCHEDULE_TIMER;
        out->timeoutS = (uint32_t)seconds;
        out->recurring = 1;
        return seconds >= 0;
    }

    /* W<bbb>/Thh:mm:ss */
    if (clockLength > 0 && text[0] == 'W')
    {
        digits = scheduleDigits(text + 1, clockLength - 1, &value);

        if (digits < 1 || digits > 3 || value > 127 || 1 + digits + 2 > clockLength || text[1 + digits] != '/' ||
            text[2 + digits] != 'T')
            return 0;

        seconds = scheduleClock(text + 3 + digits, clockLength - 3 - digits);

        if (seconds < 0)
            return 0;

        out->kind = SCHEDULE_WEEKLY;
        out->week = (uint8_t)value;
        out->daySeconds = (uint32_t)seconds;

        if (out->randomMaxS > SCHEDULE_RANDOM_WEEKLY_MAX_S)
            out->randomMaxS = SCHEDULE_RANDOM_WEEKLY_MAX_S;

        return 1;
    }

    /* YYYY-MM-DDThh:mm:ss */
    if (DcTime_Parse(text, clockLength, &onceMs, &hasZone) != DC_OK)
        return 0;

    out->kind = SCHEDULE_ONCE;
    out->onceS = onceMs / 1000;
    return 1;
}

static int32_t scheduleOffset(const Schedules *schedules, int64_t utcS)
{
    return DcTime_OffsetAt(schedules->sink.offset, schedules->sink.offsetContext, utcS);
}

/* local seconds since 1970 as UTC, the zone's offset at that time */
static int64_t scheduleFromLocal(const Schedules *schedules, int64_t localS)
{
    int64_t utcS = localS - scheduleOffset(schedules, localS);

    return localS - scheduleOffset(schedules, utcS);
}

/* legacy's draw: 1 to max seconds, none of no max */
static uint32_t scheduleRandom(const Schedules *schedules, uint32_t maxS)
{
    if (maxS == 0 || !schedules->sink.random)
        return 0;

    return schedules->sink.random(schedules->sink.context) % maxS + 1;
}

/* A weekly schedule's next time after afterS: the first of its days whose time is later. */
static int64_t scheduleNextWeekly(const Schedules *schedules, const Schedule *schedule, int64_t afterS, uint32_t delayS)
{
    int64_t offset = 0;
    int64_t dayStart;
    int64_t atS;
    int64_t days;
    uint32_t weekday;
    uint32_t d;

    if (schedule->isLocal)
        offset = scheduleOffset(schedules, afterS);

    dayStart = (afterS + offset) / SCHEDULE_DAY_S * SCHEDULE_DAY_S;

    for (d = 0; d <= 7; d++)
    {
        days = (dayStart + (int64_t)d * SCHEDULE_DAY_S) / SCHEDULE_DAY_S;
        /* 1970-01-01 a Thursday; Monday 1 to Sunday 7, legacy's bit 1 << (7 - day) */
        weekday = (uint32_t)((days + 3) % 7) + 1;
        atS = dayStart + (int64_t)d * SCHEDULE_DAY_S + schedule->daySeconds + delayS;

        if (schedule->isLocal)
            atS = scheduleFromLocal(schedules, atS);

        if ((schedule->week & (1u << (7 - weekday))) != 0 && atS > afterS)
            return atS;
    }

    return 0;
}

/* The schedule's time set from what it says, its next firing from nowS. */
static void scheduleSetTime(Schedules *schedules, Schedule *schedule, const ScheduleTime *time, int64_t nowS)
{
    uint32_t delayS = scheduleRandom(schedules, time->randomMaxS);

    schedule->kind = time->kind;
    schedule->isLocal = time->isLocal;
    schedule->week = time->week;
    schedule->recurring = time->recurring;
    schedule->remaining = time->recurring;
    schedule->daySeconds = time->daySeconds;
    schedule->randomMaxS = time->randomMaxS;
    schedule->onceS = time->onceS;
    schedule->timeoutS = time->timeoutS + delayS;
    schedule->startS = 0;
    schedule->firedS = 0;
    schedule->dueS = 0;

    if (time->kind == SCHEDULE_TIMER)
    {
        schedule->startS = nowS;
        schedule->dueS = nowS + schedule->timeoutS;
    }
    else if (time->kind == SCHEDULE_WEEKLY)
    {
        schedule->dueS = scheduleNextWeekly(schedules, schedule, nowS, delayS);
    }
    else if (time->isLocal)
    {
        schedule->dueS = scheduleFromLocal(schedules, time->onceS) + delayS;
    }
    else
    {
        schedule->dueS = time->onceS + delayS;
    }
}

/* legacy's etag: a fresh one each change, 32 hex digits */
static void scheduleEtag(uint16_t id, int64_t nowS, uint32_t salt, char *out)
{
    uint8_t seed[16];
    uint64_t a;
    uint64_t b;
    U_SStream ss;

    Dc_memcpy(seed, &nowS, sizeof(nowS));
    Dc_memcpy(seed + 8, &salt, sizeof(salt));
    seed[12] = (uint8_t)id;
    seed[13] = (uint8_t)(id >> 8);
    seed[14] = 0;
    seed[15] = 0;
    a = DcFnv1a_64(DC_FNV1A_64_OFFSET, (const char *)seed, sizeof(seed));
    b = DcFnv1a_64(a, (const char *)seed, sizeof(seed));
    U_sstream_init(&ss, out, 34);
    U_sstream_put_hex_u64(&ss, a, 16, 0);
    U_sstream_put_hex_u64(&ss, b, 16, 0);
}

/* The schedule's JSON written again from json with members set, kept as its text. */
static int scheduleRewrite(Schedules *schedules, Schedule *schedule, JsonParse *json, const JsonCanonMember *members,
                           uint32_t count)
{
    static char text[SCHEDULE_TEXT_MAX];
    JsonWrite out;
    DcStr written;

    JsonWrite_Init(&out, text, sizeof(text));

    if (JsonCanon_Write(json, 0, members, count, &out) != DC_OK || JsonWrite_Finish(&out, &written) != DC_OK)
        return 0;

    return scheduleKeepText(schedules, schedule, written);
}

/* The schedule's own JSON with members set, as legacy writes its jsonMap again. */
static int scheduleUpdate(Schedules *schedules, Schedule *schedule, const JsonCanonMember *members, uint32_t count)
{
    static char copy[SCHEDULE_TEXT_MAX];
    JsonParseToken tokens[SCHEDULE_TOKENS];
    JsonParse json;
    uint32_t length = schedule->textLength;

    Dc_memcpy(copy, schedules->pool + schedule->textAt, length);

    if (JsonParse_Document(&json, copy, length, tokens, SCHEDULE_TOKENS) != DC_OK)
        return 0;

    return scheduleRewrite(schedules, schedule, &json, members, count);
}

static int scheduleIsCommand(JsonParse *json, JsonParseRef command)
{
    return JsonParse_IsObject(json, command) && JsonParse_Member(json, command, "address") != JSON_PARSE_NONE &&
           JsonParse_Member(json, command, "method") != JSON_PARSE_NONE &&
           JsonParse_Member(json, command, "body") != JSON_PARSE_NONE &&
           JsonParse_Extent(json, JsonParse_Member(json, command, "body")).length <= SCHEDULE_BODY_MAX;
}

/* a string member of at most max characters into out; 0 when it is none */
static int scheduleText(JsonParse *json, JsonParseRef object, const char *key, uint32_t max, char *out, uint32_t cap)
{
    JsonParseRef ref = JsonParse_Member(json, object, key);

    out[0] = '\0';

    return ref != JSON_PARSE_NONE && JsonParse_IsString(json, ref) && JsonParse_String(json, ref, out, cap) &&
           Dc_strnlen(out, cap) <= max;
}

static int scheduleIsNamed(const Schedules *schedules, const char *name)
{
    char other[SCHEDULE_NAME_MAX + 8];
    JsonParseToken tokens[SCHEDULE_TOKENS];
    JsonParse json;
    uint32_t i;

    for (i = 0; i < SCHEDULE_MAX; i++)
    {
        if (schedules->entries[i].id == 0 || schedules->entries[i].isDeleted ||
            JsonParse_Document(&json, schedules->pool + schedules->entries[i].textAt, schedules->entries[i].textLength,
                               tokens, SCHEDULE_TOKENS) != DC_OK)
            continue;

        if (scheduleText(&json, 0, "name", sizeof(other) - 1, other, sizeof(other)) && Dc_streq(other, name))
            return 1;
    }

    return 0;
}

/* its time and its flags from a body as jsonToSchedule reads one; 0 and *fault for a body it
   refuses */
static int scheduleRead(Schedules *schedules, JsonParse *json, ScheduleTime *time, int *isEnabled, int *isAutodelete,
                        ScheduleFault *fault)
{
    char text[SCHEDULE_TIME_TEXT_MAX];
    JsonParseRef ref;
    int isLocal = 0;
    int flag;

    (void)schedules;

    if (JsonParse_Member(json, 0, "command") == JSON_PARSE_NONE ||
        (JsonParse_Member(json, 0, "time") == JSON_PARSE_NONE && JsonParse_Member(json, 0, "localtime") == JSON_PARSE_NONE))
    {
        scheduleFault(fault, 5, "/schedules", "missing parameters in body", "", "");
        return 0;
    }

    if (!scheduleIsCommand(json, JsonParse_Member(json, 0, "command")))
    {
        scheduleFault(fault, 7, "/schedules", "invalid value for parameter command", "", "");
        return 0;
    }

    *isEnabled = 1;

    if (scheduleText(json, 0, "status", 8, text, sizeof(text)) && Dc_streq(text, "disabled"))
        *isEnabled = 0;

    *isAutodelete = 1;
    ref = JsonParse_Member(json, 0, "autodelete");

    if (ref != JSON_PARSE_NONE && JsonParse_Bool(json, ref, &flag))
        *isAutodelete = flag != 0;

    /* localtime in place of time when both are given */
    if (!scheduleText(json, 0, "time", sizeof(text) - 1, text, sizeof(text)))
        text[0] = '\0';

    if (scheduleText(json, 0, "localtime", sizeof(text) - 1, text, sizeof(text)))
        isLocal = 1;
    else if (!scheduleText(json, 0, "time", sizeof(text) - 1, text, sizeof(text)))
        text[0] = '\0';

    if (text[0] == '\0')
    {
        scheduleFault(fault, 5, "/schedules", "missing parameter time or localtime", "", "");
        return 0;
    }

    if (!scheduleParseTime(text, Dc_strnlen(text, sizeof(text)), isLocal, time))
    {
        scheduleFault(fault, 7, "/schedules", "invalid value, ", text, ", for parameter time");
        return 0;
    }

    return 1;
}

/* the lowest id from 1 that none holds, as legacy's createSchedule draws one */
static uint16_t scheduleFreeId(const Schedules *schedules)
{
    uint32_t id;
    uint32_t i;
    int isTaken;

    for (id = 1; id <= 0xffff; id++)
    {
        isTaken = 0;

        for (i = 0; i < SCHEDULE_MAX && !isTaken; i++)
            isTaken = schedules->entries[i].id == id;

        if (!isTaken)
            return (uint16_t)id;
    }

    return 0;
}

uint16_t Schedules_Make(Schedules *schedules, const char *body, uint32_t length, int64_t nowS, ScheduleFault *fault)
{
    JsonParseToken tokens[SCHEDULE_TOKENS];
    JsonCanonMember members[5];
    JsonParseRef first;
    char name[SCHEDULE_NAME_MAX + 16];
    char nameJson[SCHEDULE_NAME_MAX * 2 + 24];
    char created[DC_TIME_TEXT_LENGTH + 3];
    char etag[36];
    char description[SCHEDULE_DESCRIPTION_MAX * 2 + 4];
    ScheduleTime time;
    Schedule *schedule = 0;
    JsonParse json;
    JsonWrite out;
    DcStr written;
    U_SStream ss;
    uint32_t count = 0;
    uint32_t i;
    int isEnabled;
    int isAutodelete;
    uint16_t id;

    Dc_memset(fault, 0, sizeof(*fault));

    if (length == 0 || JsonParse_Document(&json, body, length, tokens, SCHEDULE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0) || JsonParse_NextMember(&json, 0, JSON_PARSE_NONE, &first) == JSON_PARSE_NONE)
    {
        scheduleFault(fault, 2, "/schedules", "body contains invalid JSON", "", "");
        return 0;
    }

    if (!scheduleRead(schedules, &json, &time, &isEnabled, &isAutodelete, fault))
        return 0;

    for (i = 0; i < SCHEDULE_MAX && !schedule; i++)
    {
        if (schedules->entries[i].id == 0)
            schedule = &schedules->entries[i];
    }

    id = scheduleFreeId(schedules);

    if (!schedule || id == 0)
    {
        schedules->stats.full++;
        scheduleFault(fault, 502, "/schedules", "list full", "", "");
        return 0;
    }

    /* its name: one given, a duplicate's suffix legacy's, " <schedules + 1>", kept; else
       "Schedule <id>" */
    if (scheduleText(&json, 0, "name", SCHEDULE_NAME_MAX, description, sizeof(description)))
    {
        U_sstream_init(&ss, name, sizeof(name));
        U_sstream_put_str(&ss, description);

        if (scheduleIsNamed(schedules, description))
        {
            for (i = 0; i < SCHEDULE_MAX; i++)
                count += schedules->entries[i].id != 0 && !schedules->entries[i].isDeleted;

            U_sstream_put_str(&ss, " ");
            U_sstream_put_ulonglong(&ss, count + 1);
            count = 0;
        }
    }
    else
    {
        U_sstream_init(&ss, name, sizeof(name));
        U_sstream_put_str(&ss, "Schedule ");
        U_sstream_put_ulonglong(&ss, id);
    }

    JsonWrite_Init(&out, nameJson, sizeof(nameJson));
    JsonWrite_String(&out, DcStr_Bounded(name, sizeof(name)));
    (void)JsonWrite_Finish(&out, &written);
    members[count].name = "name";
    members[count++].raw = written;

    /* a description of the wrong type or length left out, as legacy ignores it */
    if (!scheduleText(&json, 0, "description", SCHEDULE_DESCRIPTION_MAX, description, sizeof(description)) &&
        JsonParse_Member(&json, 0, "description") != JSON_PARSE_NONE)
    {
        members[count].name = "description";
        members[count++].raw = DC_STR("");
    }

    created[0] = '"';
    DcTime_UtcText((uint64_t)nowS * 1000u, created + 1);
    created[DC_TIME_TEXT_LENGTH + 1] = '"';
    created[DC_TIME_TEXT_LENGTH + 2] = '\0';
    members[count].name = "created";
    members[count++].raw = DcStr_Make(created, DC_TIME_TEXT_LENGTH + 2);
    etag[0] = '"';
    scheduleEtag(id, nowS, schedules->poolUsed, etag + 1);
    etag[33] = '"';
    etag[34] = '\0';
    members[count].name = "etag";
    members[count++].raw = DcStr_Make(etag, 34);

    Dc_memset(schedule, 0, sizeof(*schedule));
    schedule->id = id;

    if (!scheduleRewrite(schedules, schedule, &json, members, count))
    {
        Dc_memset(schedule, 0, sizeof(*schedule));
        scheduleFault(fault, 502, "/schedules", "list full", "", "");
        return 0;
    }

    schedule->isEnabled = (uint8_t)isEnabled;
    schedule->isAutodelete = (uint8_t)isAutodelete;
    scheduleSetTime(schedules, schedule, &time, nowS);

    if (!isEnabled)
        schedule->dueS = 0;

    schedule->isSaveDue = 1;
    return id;
}

int Schedules_Restore(Schedules *schedules, uint16_t id, const char *text, uint32_t length, int64_t nowS)
{
    JsonParseToken tokens[SCHEDULE_TOKENS];
    ScheduleFault fault;
    ScheduleTime time;
    Schedule *schedule = 0;
    JsonParse json;
    uint32_t i;
    int isEnabled;
    int isAutodelete;

    if (id == 0 || scheduleFind(schedules, id) || JsonParse_Document(&json, text, length, tokens, SCHEDULE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0) || !scheduleRead(schedules, &json, &time, &isEnabled, &isAutodelete, &fault))
        return 0;

    for (i = 0; i < SCHEDULE_MAX && !schedule; i++)
    {
        if (schedules->entries[i].id == 0)
            schedule = &schedules->entries[i];
    }

    if (!schedule)
    {
        schedules->stats.full++;
        return 0;
    }

    Dc_memset(schedule, 0, sizeof(*schedule));
    schedule->id = id;

    /* the row's text kept as it is */
    if (!scheduleKeepText(schedules, schedule, DcStr_Make(text, length)))
    {
        Dc_memset(schedule, 0, sizeof(*schedule));
        return 0;
    }

    schedule->isEnabled = (uint8_t)isEnabled;
    schedule->isAutodelete = (uint8_t)isAutodelete;
    scheduleSetTime(schedules, schedule, &time, nowS);

    if (!isEnabled)
        schedule->dueS = 0;

    return 1;
}

int Schedules_Delete(Schedules *schedules, uint16_t id)
{
    Schedule *schedule = scheduleFind(schedules, id);

    if (!schedule)
        return 0;

    schedule->isDeleted = 1;
    schedule->isSaveDue = 1;
    schedule->dueS = 0;
    return 1;
}

/* its success at /schedules/<id>/<key>, the value as the body wrote it */
static void scheduleSuccess(JsonWrite *out, uint16_t id, const char *key, DcStr raw)
{
    char address[64];
    U_SStream ss;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/schedules/");
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, key);
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("success"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DcStr_Make(address, U_sstream_pos(&ss)));
    JsonWrite_Raw(out, raw);
    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
}

static void scheduleError(JsonWrite *out, uint32_t type, const char *address, const char *description)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("error"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("address"));
    JsonWrite_String(out, DcStr_Bounded(address, 64));
    JsonWrite_Key(out, DC_STR("description"));
    JsonWrite_String(out, DcStr_Bounded(description, 200));
    JsonWrite_Key(out, DC_STR("type"));
    JsonWrite_Int(out, type);
    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
}

/* a schedule enabled again without a new time: its next firing from nowS, where legacy's fires
   at once (rules-plan.md §3) */
static void scheduleRestart(Schedules *schedules, Schedule *schedule, int64_t nowS)
{
    JsonParseToken tokens[SCHEDULE_TOKENS];
    ScheduleFault fault;
    ScheduleTime time;
    JsonParse json;
    int isEnabled;
    int isAutodelete;

    if (JsonParse_Document(&json, schedules->pool + schedule->textAt, schedule->textLength, tokens, SCHEDULE_TOKENS) ==
            DC_OK &&
        scheduleRead(schedules, &json, &time, &isEnabled, &isAutodelete, &fault))
        scheduleSetTime(schedules, schedule, &time, nowS);
}

uint16_t Schedules_Set(Schedules *schedules, uint16_t id, const char *body, uint32_t length, int64_t nowS,
                       JsonWrite *out)
{
    static const char *const strings[] = { "name", "description", "status", "activation" };
    static const uint32_t limits[] = { SCHEDULE_NAME_MAX, SCHEDULE_DESCRIPTION_MAX, 8, 5 };
    static const char *const timeKeys[] = { "time", "localtime" };
    JsonParseToken tokens[SCHEDULE_TOKENS];
    JsonCanonMember members[10];
    char address[48];
    char description[200];
    char text[SCHEDULE_DESCRIPTION_MAX * 2 + 4];
    char etag[36];
    Schedule *schedule = scheduleFind(schedules, id);
    ScheduleTime time;
    JsonParseRef ref;
    JsonParse json;
    U_SStream ss;
    uint32_t count = 0;
    uint32_t i;
    uint16_t status = 200;
    int isGood;
    int hasTime = 0;
    int isLocal = 0;
    int flag;

    if (!schedule)
        return 0;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/schedules/");
    U_sstream_put_ulonglong(&ss, id);
    JsonWrite_ArrayBegin(out);

    if (length == 0 || JsonParse_Document(&json, body, length, tokens, SCHEDULE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        scheduleError(out, 2, address, "body contains invalid JSON");
        JsonWrite_ArrayEnd(out);
        return 400;
    }

    /* name, description, status, activation: strings of their limits */
    for (i = 0; i < sizeof(strings) / sizeof(strings[0]); i++)
    {
        ref = JsonParse_Member(&json, 0, strings[i]);

        if (ref == JSON_PARSE_NONE)
            continue;

        isGood = scheduleText(&json, 0, strings[i], limits[i], text, sizeof(text));

        if (isGood && i == 2)
            isGood = Dc_streq(text, "enabled") || Dc_streq(text, "disabled");

        if (isGood && i == 3)
            isGood = Dc_streq(text, "start") || Dc_streq(text, "end");

        if (!isGood)
        {
            U_sstream_init(&ss, description, sizeof(description));
            U_sstream_put_str(&ss, "invalid value, ");
            U_sstream_put_str(&ss, text);
            U_sstream_put_str(&ss, ", for parameter ");
            U_sstream_put_str(&ss, strings[i]);
            scheduleError(out, 7, address, description);
            status = 400;
            continue;
        }

        members[count].name = strings[i];
        members[count++].raw = JsonParse_Extent(&json, ref);
        scheduleSuccess(out, id, strings[i], JsonParse_Extent(&json, ref));

        if (i == 2)
            schedule->isEnabled = Dc_streq(text, "enabled");
    }

    ref = JsonParse_Member(&json, 0, "command");

    if (ref != JSON_PARSE_NONE && !scheduleIsCommand(&json, ref))
    {
        scheduleError(out, 7, address, "invalid value for parameter command");
        status = 400;
    }
    else if (ref != JSON_PARSE_NONE)
    {
        members[count].name = "command";
        members[count++].raw = JsonParse_Extent(&json, ref);
        scheduleSuccess(out, id, "command", JsonParse_Extent(&json, ref));
    }

    ref = JsonParse_Member(&json, 0, "autodelete");

    if (ref != JSON_PARSE_NONE && !JsonParse_Bool(&json, ref, &flag))
    {
        scheduleError(out, 7, address, "invalid value for parameter autodelete");
        status = 400;
    }
    else if (ref != JSON_PARSE_NONE)
    {
        schedule->isAutodelete = (uint8_t)(flag != 0);
        members[count].name = "autodelete";
        members[count++].raw = JsonParse_Extent(&json, ref);
        scheduleSuccess(out, id, "autodelete", JsonParse_Extent(&json, ref));
    }

    /* its time anew, localtime in place of time */
    ref = JsonParse_Member(&json, 0, "localtime");
    isLocal = ref != JSON_PARSE_NONE;

    if (!isLocal)
        ref = JsonParse_Member(&json, 0, "time");

    if (ref != JSON_PARSE_NONE)
    {
        hasTime = 1;
        isGood = JsonParse_IsString(&json, ref) && JsonParse_String(&json, ref, text, sizeof(text)) &&
                 scheduleParseTime(text, Dc_strnlen(text, sizeof(text)), isLocal, &time);

        if (!isGood)
        {
            U_sstream_init(&ss, description, sizeof(description));
            U_sstream_put_str(&ss, "invalid value, ");
            U_sstream_put_str(&ss, text);
            U_sstream_put_str(&ss, ", for parameter ");
            U_sstream_put_str(&ss, timeKeys[isLocal]);
            scheduleError(out, 7, "/schedules", description);
            JsonWrite_ArrayEnd(out);
            return 400;
        }

        /* the other of the two taken out: the one given is the schedule's time */
        members[count].name = timeKeys[isLocal];
        members[count++].raw = JsonParse_Extent(&json, ref);
        members[count].name = timeKeys[!isLocal];
        members[count++].raw = DC_STR("");
        scheduleSuccess(out, id, timeKeys[isLocal], JsonParse_Extent(&json, ref));
    }

    JsonWrite_ArrayEnd(out);

    etag[0] = '"';
    scheduleEtag(id, nowS, schedules->poolUsed + 1, etag + 1);
    etag[33] = '"';
    etag[34] = '\0';
    members[count].name = "etag";
    members[count++].raw = DcStr_Make(etag, 34);

    if (!scheduleUpdate(schedules, schedule, members, count))
        return 503;

    /* a new time, or enabled again: its next firing from now, as legacy sets it */
    if (hasTime)
        scheduleSetTime(schedules, schedule, &time, nowS);
    else if (schedule->isEnabled && schedule->dueS == 0)
        scheduleRestart(schedules, schedule, nowS);

    if (!schedule->isEnabled)
        schedule->dueS = 0;

    schedule->isSaveDue = 1;
    return status;
}

/* the schedule disabled, or deleted when it deletes itself, as legacy's last firing leaves it */
static void scheduleEnd(Schedules *schedules, Schedule *schedule)
{
    JsonCanonMember status;

    schedule->dueS = 0;
    schedule->isSaveDue = 1;

    if (schedule->isAutodelete)
    {
        schedule->isDeleted = 1;
        return;
    }

    schedule->isEnabled = 0;
    status.name = "status";
    status.raw = DC_STR("\"disabled\"");
    (void)scheduleUpdate(schedules, schedule, &status, 1);
}

/* its command run, as legacy's scheduleTimerFired runs it: the body written again as legacy
   serialises it */
static void scheduleFire(Schedules *schedules, const Schedule *schedule)
{
    static char copy[SCHEDULE_TEXT_MAX];
    static char body[SCHEDULE_BODY_MAX * 2];
    char address[128];
    char method[16];
    JsonParseToken tokens[SCHEDULE_TOKENS];
    JsonParseRef command;
    JsonParse json;
    JsonWrite out;
    DcStr written;

    Dc_memcpy(copy, schedules->pool + schedule->textAt, schedule->textLength);
    JsonWrite_Init(&out, body, sizeof(body));

    if (JsonParse_Document(&json, copy, schedule->textLength, tokens, SCHEDULE_TOKENS) != DC_OK)
        return;

    command = JsonParse_Member(&json, 0, "command");

    if (!scheduleText(&json, command, "address", sizeof(address) - 1, address, sizeof(address)) ||
        !scheduleText(&json, command, "method", sizeof(method) - 1, method, sizeof(method)) ||
        JsonCanon_Write(&json, JsonParse_Member(&json, command, "body"), 0, 0, &out) != DC_OK ||
        JsonWrite_Finish(&out, &written) != DC_OK || !schedules->sink.act)
        return;

    schedules->stats.fired++;

    if (!schedules->sink.act(schedules->sink.context, DcStr_Bounded(address, sizeof(address)),
                             DcStr_Bounded(method, sizeof(method)), written))
        schedules->stats.refused++;
}

void Schedules_Turn(Schedules *schedules, int64_t nowS)
{
    Schedule *schedule;
    uint32_t i;
    int isLate;

    for (i = 0; i < SCHEDULE_MAX; i++)
    {
        schedule = &schedules->entries[i];

        if (schedule->id == 0 || schedule->isDeleted || !schedule->isEnabled || schedule->dueS == 0 ||
            nowS < schedule->dueS)
            continue;

        isLate = nowS - schedule->dueS >= SCHEDULE_LATE_S;

        if (isLate)
            schedules->stats.missed++;
        else
            scheduleFire(schedules, schedule);

        schedule->firedS = nowS;

        if (schedule->kind == SCHEDULE_WEEKLY)
        {
            schedule->dueS = scheduleNextWeekly(schedules, schedule, nowS,
                                                scheduleRandom(schedules, schedule->randomMaxS));
            continue;
        }

        /* a time once, a timer's last run, or one missed: done */
        if (schedule->kind == SCHEDULE_ONCE || isLate || schedule->remaining == 1)
        {
            scheduleEnd(schedules, schedule);
            continue;
        }

        if (schedule->remaining > 1)
            schedule->remaining--;

        /* the next run from this one's time, not from now as legacy's drifts; its random delay
           kept, as legacy's draws it again only for a weekly time */
        schedule->dueS += schedule->timeoutS;
    }
}

int Schedules_NextDeadline(const Schedules *schedules, int64_t *atS)
{
    uint32_t i;
    int has = 0;

    for (i = 0; i < SCHEDULE_MAX; i++)
    {
        const Schedule *schedule = &schedules->entries[i];

        if (schedule->id == 0 || schedule->isDeleted || !schedule->isEnabled || schedule->dueS == 0)
            continue;

        if (!has || schedule->dueS < *atS)
            *atS = schedule->dueS;

        has = 1;
    }

    return has;
}

void Schedules_TimeText(const Schedules *schedules, const Schedule *schedule, int isLocal, char *out, uint32_t cap)
{
    static const char *const keys[] = { "time", "localtime" };
    JsonParseToken tokens[SCHEDULE_TOKENS];
    JsonParse json;
    int64_t atS;

    out[0] = '\0';

    if (JsonParse_Document(&json, schedules->pool + schedule->textAt, schedule->textLength, tokens, SCHEDULE_TOKENS) !=
        DC_OK)
        return;

    if (scheduleText(&json, 0, keys[isLocal != 0], cap - 1, out, cap))
        return;

    out[0] = '\0';

    /* a time once given in the other: written in this one, as legacy's jsonToSchedule fills it */
    if (schedule->kind != SCHEDULE_ONCE || cap <= DC_TIME_TEXT_LENGTH)
        return;

    atS = schedule->onceS;

    if (schedule->isLocal && !isLocal)
        atS = scheduleFromLocal(schedules, schedule->onceS);
    else if (!schedule->isLocal && isLocal)
        atS = schedule->onceS + scheduleOffset(schedules, schedule->onceS);

    DcTime_UtcText((uint64_t)atS * 1000u, out);
}
