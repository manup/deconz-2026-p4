/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/alarm/alarm: the alarm system as deCONZ v2 runs it: its defaults and rows taken back, a code
   set and checked, a mode's exit delay counted down to armed, a device of the mode's arm mask
   starting the entry delay, in alarm for the trigger duration and armed again; its devices by IEEE
   address; its rows due in turn. The hash is a stand-in. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "zcl_spec.h"
#include "alarm.h"

#define TEST_EXIT ZCL_IAS_ACE_PANEL_STATUS_EXIT_DELAY
#define TEST_ENTRY ZCL_IAS_ACE_PANEL_STATUS_ENTRY_DELAY
#define TEST_IN_ALARM ZCL_IAS_ACE_PANEL_STATUS_IN_ALARM
#define TEST_ARMING_STAY ZCL_IAS_ACE_PANEL_STATUS_ARMING_STAY
#define TEST_ARMING_AWAY (ZCL_IAS_ACE_PANEL_STATUS_ARMING_STAY + 2)

#define TEST_IEEE 0x00158D0001020304ull
#define TEST_START 5000u

static AlarmSystem s_alarm;
static uint8_t s_parts;
static uint32_t s_changes;
static int s_isHashing;
static uint32_t s_verified;                 /* the sink's checks of a code, each a scrypt in the core */

/* "H:" and the code: no secret here */
static uint32_t testHash(void *context, DcStr code, char *out, uint32_t cap)
{
    (void)context;

    if (!s_isHashing || code.length + 2 > cap)
        return 0;

    out[0] = 'H';
    out[1] = ':';
    Dc_memcpy(out + 2, code.text, code.length);
    return code.length + 2;
}

static int testVerify(void *context, DcStr hash, DcStr code)
{
    (void)context;
    s_verified++;
    return hash.length == code.length + 2 && memcmp(hash.text + 2, code.text, code.length) == 0;
}

static void testChanged(void *context, uint8_t parts)
{
    (void)context;
    s_parts |= parts;
    s_changes++;
}

static void testInit(void)
{
    AlarmSink sink;

    sink.hash = testHash;
    sink.verify = testVerify;
    sink.changed = testChanged;
    sink.context = 0;
    Alarm_Init(&s_alarm, &sink);
    s_parts = 0;
    s_changes = 0;
    s_isHashing = 1;
}

static DcStr testText(const char *text)
{
    return DcStr_Make(text, (uint32_t)strlen(text));
}

static int testRowIs(const AlarmRow *row, const char *suffix, const char *value)
{
    return row->kind == MODEL_DB_ALARM_ITEM && strcmp(row->suffix, suffix) == 0 && strcmp(row->value, value) == 0;
}

static void testDefaults(void)
{
    AlarmRow row;

    testInit();
    CHECK(s_alarm.delays[ALARM_DELAY_ARMED_AWAY_ENTRY] == 120 && s_alarm.delays[ALARM_DELAY_ARMED_STAY_TRIGGER] == 120 &&
              s_alarm.delays[ALARM_DELAY_DISARMED_ENTRY] == 0 && s_alarm.delays[ALARM_DELAY_DISARMED_EXIT] == 0,
          "deCONZ v2's defaults: 120 s armed, 0 disarmed");
    CHECK(!Alarm_NextRow(&s_alarm, &row), "nothing due before the start");

    Alarm_Start(&s_alarm, ALARM_START_NEW, TEST_START);
    CHECK(Alarm_Panel(&s_alarm) == ZCL_IAS_ACE_PANEL_STATUS_DISARMED && DcStr_EqualText(Alarm_PanelName(Alarm_Panel(&s_alarm)), "disarmed"),
          "a new system disarmed, not not_ready");
    CHECK(DcStr_EqualText(Alarm_Name(&s_alarm), "default"), "named default");
    CHECK(Alarm_NextRow(&s_alarm, &row) && row.kind == MODEL_DB_ALARM_SYSTEM, "its alarm_systems row first");
    Alarm_RowSaved(&s_alarm, &row);
    CHECK(Alarm_NextRow(&s_alarm, &row) && testRowIs(&row, "attr/name", "default"), "then its name");
    Alarm_RowSaved(&s_alarm, &row);
    CHECK(!Alarm_NextRow(&s_alarm, &row), "no delay row: deCONZ v2 writes none");
}

static void testRestore(void)
{
    uint32_t atMs;

    testInit();
    CHECK(Alarm_RestoreItem(&s_alarm, testText("attr/name"), testText("Home")), "a name taken back");
    CHECK(Alarm_RestoreItem(&s_alarm, testText("config/armmode"), testText("armed_night")), "a mode");
    CHECK(Alarm_RestoreItem(&s_alarm, testText("config/armed_night_entry_delay"), testText("7")), "a delay");
    CHECK(!Alarm_RestoreItem(&s_alarm, testText("config/armed_night_entry_delay"), testText("256")) &&
              !Alarm_RestoreItem(&s_alarm, testText("config/armmode"), testText("armed")) &&
              !Alarm_RestoreItem(&s_alarm, testText("config/alarmsystemid"), testText("1")),
          "a delay past 255, a mode not known and an item not kept refused");
    CHECK(Alarm_RestoreCode(&s_alarm, testText("H:1234")) && s_alarm.hasCode, "the code's hash taken back");

    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    CHECK(s_alarm.mode == ALARM_MODE_ARMED_NIGHT && Alarm_Panel(&s_alarm) == ALARM_MODE_ARMED_NIGHT &&
              !Alarm_NextDeadline(&s_alarm, &atMs),
          "armed at once, as deCONZ v2 starts an armed system");
    CHECK(s_alarm.delays[ALARM_DELAY_ARMED_NIGHT_ENTRY] == 7 && DcStr_EqualText(Alarm_Name(&s_alarm), "Home") &&
              Alarm_IsCode(&s_alarm, testText("1234")) && !Alarm_IsCode(&s_alarm, testText("4321")),
          "its rows' values and its code");
}

static void testSet(void)
{
    AlarmRow row;

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    CHECK(Alarm_SetName(&s_alarm, testText("Haus")) && s_parts == ALARM_PART_ATTR, "a name set: attr changed");
    CHECK(!Alarm_SetName(&s_alarm, testText("")) &&
              !Alarm_SetName(&s_alarm, testText("123456789012345678901234567890123")),
          "an empty name and one of 33 refused");
    CHECK(Alarm_SetName(&s_alarm, testText("\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4"
                                           "\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4"
                                           "\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4"
                                           "\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4\xc3\xa4")),
          "32 characters of two octets each: 32 code units");
    CHECK(!Alarm_SetName(&s_alarm, testText("\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92"
                                            "\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92"
                                            "\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92"
                                            "\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92\xf0\x9f\x94\x92"
                                            "\xf0\x9f\x94\x92")),
          "17 characters outside the BMP: 34 code units, refused");

    s_parts = 0;
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_STAY_EXIT, 5);
    CHECK(s_parts == ALARM_PART_CONFIG, "a delay set: config changed");
    s_parts = 0;
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_STAY_EXIT, 5);
    CHECK(s_parts == 0, "the same value again: no change, no event");

    CHECK(Alarm_NextRow(&s_alarm, &row) && row.kind == MODEL_DB_ALARM_ITEM && strcmp(row.suffix, "attr/name") == 0,
          "the name's row");
    Alarm_RowSaved(&s_alarm, &row);
    CHECK(Alarm_NextRow(&s_alarm, &row) && testRowIs(&row, "config/armed_stay_exit_delay", "5"),
          "the delay's row, its value a whole number");
    Alarm_RowSaved(&s_alarm, &row);

    s_isHashing = 0;
    CHECK(Alarm_SetCode(&s_alarm, testText("1234")) == ALARM_REFUSED_NO_HASH && !s_alarm.hasCode,
          "no hash made: refused, not configured");
    s_isHashing = 1;
    s_parts = 0;
    CHECK(Alarm_SetCode(&s_alarm, testText("1234")) == ALARM_REFUSED_NONE && s_alarm.hasCode &&
              s_parts == ALARM_PART_CONFIG,
          "a code set: configured, config changed");
    s_parts = 0;
    CHECK(Alarm_SetCode(&s_alarm, testText("5678")) == ALARM_REFUSED_NONE && s_parts == 0 &&
              Alarm_IsCode(&s_alarm, testText("5678")) && !Alarm_IsCode(&s_alarm, testText("1234")),
          "a new code: configured already, no event; the old one no more");
    CHECK(Alarm_NextRow(&s_alarm, &row) && row.kind == MODEL_DB_ALARM_CODE && strcmp(row.value, "H:5678") == 0,
          "the code's row, its hash");
}

static uint8_t testPanelAt(uint32_t nowMs)
{
    Alarm_Turn(&s_alarm, nowMs);
    return Alarm_Panel(&s_alarm);
}

static void testArm(void)
{
    uint32_t atMs = 0;

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    CHECK(Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_AWAY, testText("1234"), TEST_START) == ALARM_REFUSED_CODE,
          "no code kept: every arm refused");
    (void)Alarm_SetCode(&s_alarm, testText("1234"));
    CHECK(Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_AWAY, testText("0000"), TEST_START) == ALARM_REFUSED_CODE &&
              s_alarm.stats.refused == 2,
          "a code not the system's refused, counted");

    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_AWAY_EXIT, 5);
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_AWAY_ENTRY, 3);
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_AWAY_TRIGGER, 2);
    s_parts = 0;
    CHECK(Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_AWAY, testText("1234"), TEST_START) == ALARM_REFUSED_NONE &&
              s_parts == (ALARM_PART_CONFIG | ALARM_PART_STATE),
          "armed away: its mode and state changed");
    CHECK(Alarm_Panel(&s_alarm) == TEST_EXIT && Alarm_SecondsShown(&s_alarm) == 5 &&
              Alarm_NextDeadline(&s_alarm, &atMs) && atMs == TEST_START + 1000,
          "the exit delay of 5 s, its first second due");
    CHECK(testPanelAt(TEST_START + 999) == TEST_EXIT && Alarm_SecondsShown(&s_alarm) == 5, "not before its second");
    CHECK(testPanelAt(TEST_START + 1000) == TEST_EXIT && Alarm_SecondsShown(&s_alarm) == 3,
          "after 1 s 3 left, as deCONZ v2 counts");
    CHECK(testPanelAt(TEST_START + 4000) == TEST_EXIT && Alarm_SecondsShown(&s_alarm) == 0, "after 4 s 0 left");
    CHECK(testPanelAt(TEST_START + 5000) == TEST_ARMING_AWAY && Alarm_SecondsShown(&s_alarm) == 0, "after 5 s arming away");
    CHECK(testPanelAt(TEST_START + 6000) == ALARM_MODE_ARMED_AWAY && !Alarm_NextDeadline(&s_alarm, &atMs),
          "a second on armed away, its timer stopped");
    CHECK(Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_AWAY, testText("1234"), TEST_START + 6000) == ALARM_REFUSED_NONE &&
              Alarm_Panel(&s_alarm) == ALARM_MODE_ARMED_AWAY,
          "the mode it has again: answered, nothing changed");

    CHECK(Alarm_Arm(&s_alarm, ALARM_MODE_DISARMED, testText("1234"), TEST_START + 7000) == ALARM_REFUSED_NONE &&
              Alarm_Panel(&s_alarm) == TEST_EXIT,
          "disarmed: through exit_delay, as deCONZ v2");
    CHECK(testPanelAt(TEST_START + 8000) == ZCL_IAS_ACE_PANEL_STATUS_DISARMED, "a second on disarmed, its exit delay 0");
}

static void testTrigger(void)
{
    AlarmRow row;

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    (void)Alarm_SetCode(&s_alarm, testText("1234"));
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_STAY_EXIT, 0);
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_STAY_ENTRY, 2);
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_STAY_TRIGGER, 3);
    CHECK(Alarm_PutDevice(&s_alarm, testText("00:15:8d:00:01:02:03:04-01-0406"), TEST_IEEE, ALARM_FLAG_ARMED_AWAY) ==
              ALARM_REFUSED_NONE,
          "a device added, away alone");
    (void)Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_STAY, testText("1234"), TEST_START);
    CHECK(testPanelAt(TEST_START + 1000) == TEST_ARMING_STAY && testPanelAt(TEST_START + 2000) == ALARM_MODE_ARMED_STAY,
          "armed stay after its exit delay of 0 and a second arming");

    Alarm_Trigger(&s_alarm, TEST_IEEE, TEST_START + 2500);
    CHECK(Alarm_Panel(&s_alarm) == ALARM_MODE_ARMED_STAY, "its arm mask holds no stay: no trigger");
    Alarm_Trigger(&s_alarm, TEST_IEEE + 1, TEST_START + 2500);
    CHECK(Alarm_Panel(&s_alarm) == ALARM_MODE_ARMED_STAY, "a device not added: no trigger");

    CHECK(Alarm_PutDevice(&s_alarm, testText("00:15:8d:00:01:02:03:04-02-0500"), TEST_IEEE,
                          ALARM_FLAG_ARMED_AWAY | ALARM_FLAG_ARMED_STAY) == ALARM_REFUSED_NONE &&
              Alarm_Device(&s_alarm, TEST_IEEE)->flags == (ALARM_FLAG_ARMED_AWAY | ALARM_FLAG_ARMED_STAY) &&
              strcmp(Alarm_Device(&s_alarm, TEST_IEEE)->uniqueId, "00:15:8d:00:01:02:03:04-01-0406") == 0,
          "another sub-device of it: the entry's flags set, its first uniqueid kept");

    Alarm_Trigger(&s_alarm, TEST_IEEE, TEST_START + 2500);
    CHECK(Alarm_Panel(&s_alarm) == TEST_ENTRY && Alarm_SecondsShown(&s_alarm) == 2 && s_alarm.stats.triggered == 1,
          "its trigger armed stay: the entry delay of 2 s");
    Alarm_Trigger(&s_alarm, TEST_IEEE, TEST_START + 3000);
    CHECK(Alarm_SecondsShown(&s_alarm) == 2 && s_alarm.stats.triggered == 1, "a trigger again in it: nothing");
    CHECK(testPanelAt(TEST_START + 4500) == TEST_IN_ALARM, "in alarm after 2 s");
    CHECK(testPanelAt(TEST_START + 6500) == TEST_IN_ALARM, "still after 2 s more: stay's own trigger duration, 3 s");
    CHECK(testPanelAt(TEST_START + 7500) == ALARM_MODE_ARMED_STAY, "armed stay again after 3 s");

    CHECK(Alarm_RemoveDevice(&s_alarm, TEST_IEEE) && !Alarm_Device(&s_alarm, TEST_IEEE) &&
              !Alarm_RemoveDevice(&s_alarm, TEST_IEEE),
          "removed, once");

    while (Alarm_NextRow(&s_alarm, &row) && row.kind != MODEL_DB_ALARM_DEVICE_DELETED)
        Alarm_RowSaved(&s_alarm, &row);

    CHECK(row.kind == MODEL_DB_ALARM_DEVICE_DELETED && strcmp(row.uniqueId, "00:15:8d:00:01:02:03:04-01-0406") == 0,
          "its row to delete, by its uniqueid");
    Alarm_RowSaved(&s_alarm, &row);
    CHECK(!Alarm_NextRow(&s_alarm, &row) && s_alarm.devices[0].ieee == 0, "its entry freed once saved");
}

/* deCONZ v2's triggers among a device's items */
static void testOnItem(void)
{
    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    (void)Alarm_SetCode(&s_alarm, testText("1234"));
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_AWAY_EXIT, 0);
    (void)Alarm_PutDevice(&s_alarm, testText("x"), TEST_IEEE, ALARM_FLAG_ARMED_AWAY);
    (void)Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_AWAY, testText("1234"), TEST_START);
    (void)testPanelAt(TEST_START + 2000);

    Alarm_OnItem(&s_alarm, TEST_IEEE, 0, testText("state/presence"), 0, 1, TEST_START + 2100);
    Alarm_OnItem(&s_alarm, TEST_IEEE, 0, testText("state/temperature"), 2100, 1, TEST_START + 2100);
    Alarm_OnItem(&s_alarm, TEST_IEEE, 1, testText("state/on"), 1, 0, TEST_START + 2100);
    Alarm_OnItem(&s_alarm, TEST_IEEE, 1, testText("state/on"), 0, 1, TEST_START + 2100);
    CHECK(s_alarm.stats.triggered == 0,
          "presence false, a temperature, a light's on set but not changed or turned off: no trigger");
    Alarm_OnItem(&s_alarm, TEST_IEEE, 0, testText("state/buttonevent"), 1002, 0, TEST_START + 2100);
    CHECK(s_alarm.stats.triggered == 1 && Alarm_Panel(&s_alarm) == TEST_ENTRY, "any buttonevent set: a trigger");

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    (void)Alarm_SetCode(&s_alarm, testText("1234"));
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_AWAY_EXIT, 0);
    (void)Alarm_PutDevice(&s_alarm, testText("x"), TEST_IEEE, ALARM_FLAG_ARMED_AWAY);
    (void)Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_AWAY, testText("1234"), TEST_START);
    (void)testPanelAt(TEST_START + 2000);
    Alarm_OnItem(&s_alarm, TEST_IEEE, 1, testText("state/on"), 1, 1, TEST_START + 2100);
    CHECK(s_alarm.stats.triggered == 1, "a light's on turned true: a trigger");
}

/* a keypad's Arm and Get Panel Status, as deCONZ v2 asks the system */
static void testKeypad(void)
{
    uint8_t status = 0xff;
    uint8_t seconds = 0xff;

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    (void)Alarm_SetCode(&s_alarm, testText("1234"));
    CHECK(Alarm_KeypadArm(&s_alarm, TEST_IEEE, ALARM_MODE_ARMED_AWAY, testText("1234"), TEST_START) ==
              ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM &&
              !Alarm_KeypadPanel(&s_alarm, TEST_IEEE, &status, &seconds),
          "a keypad not added: not ready, no panel");
    (void)Alarm_PutDevice(&s_alarm, testText("k"), TEST_IEEE, ALARM_FLAG_KEYPAD);
    CHECK(Alarm_KeypadArm(&s_alarm, TEST_IEEE, ALARM_MODE_DISARMED, testText("1234"), TEST_START) ==
              ZCL_IAS_ACE_ARM_NOTIFICATION_ALREADY_DISARMED,
          "disarming what is disarmed: already disarmed");
    CHECK(Alarm_KeypadArm(&s_alarm, TEST_IEEE, ALARM_MODE_ARMED_NIGHT, testText("0000"), TEST_START) ==
              ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE,
          "another code: invalid code");
    CHECK(Alarm_KeypadArm(&s_alarm, TEST_IEEE, ALARM_MODE_ARMED_NIGHT, testText("1234"), TEST_START) ==
              ALARM_MODE_ARMED_NIGHT && s_alarm.mode == ALARM_MODE_ARMED_NIGHT,
          "its code: armed night, the notification the mode's value");
    CHECK(Alarm_KeypadPanel(&s_alarm, TEST_IEEE, &status, &seconds) && status == TEST_EXIT && seconds == 120,
          "its panel: the exit delay, its seconds");
    CHECK(DcStr_EqualText(Alarm_ArmResponseName(ZCL_IAS_ACE_ARM_NOTIFICATION_ALREADY_DISARMED), "already_disarmed") &&
              DcStr_EqualText(Alarm_ArmResponseName(ZCL_IAS_ACE_ARM_NOTIFICATION_ONLY_NIGHT_SLEEP_ZONES_ARMED),
                              "armed_night"),
          "the answers' names, as state/action takes them");
}

/* the delays as the mode took them; a second across the clock's wrap; a device removed and added
   again before its delete is written; a run that keeps nothing; one check of a keypad's code */
static void testEdges(void)
{
    const uint32_t nearWrap = 0xFFFFFC00u;  /* the monotonic clock just before it wraps */
    AlarmRow row;
    uint8_t status;
    uint8_t seconds;

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, nearWrap);
    (void)Alarm_SetCode(&s_alarm, testText("1234"));
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_AWAY_EXIT, 2);
    (void)Alarm_Arm(&s_alarm, ALARM_MODE_ARMED_AWAY, testText("1234"), nearWrap);
    Alarm_SetDelay(&s_alarm, ALARM_DELAY_ARMED_AWAY_EXIT, 60);
    CHECK(testPanelAt(nearWrap + 1000) == TEST_EXIT && Alarm_SecondsShown(&s_alarm) == 0,
          "a delay set while counting down: the one the mode took, as deCONZ v2");
    CHECK(testPanelAt(nearWrap + 2000u) == TEST_ARMING_AWAY && testPanelAt(nearWrap + 3000u) == ALARM_MODE_ARMED_AWAY,
          "its seconds told across the clock's wrap");

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    (void)Alarm_PutDevice(&s_alarm, testText("a"), TEST_IEEE + 1, ALARM_FLAG_ARMED_AWAY);
    (void)Alarm_PutDevice(&s_alarm, testText("b"), TEST_IEEE, ALARM_FLAG_ARMED_AWAY);

    while (Alarm_NextRow(&s_alarm, &row))
        Alarm_RowSaved(&s_alarm, &row);

    (void)Alarm_RemoveDevice(&s_alarm, TEST_IEEE + 1);
    (void)Alarm_RemoveDevice(&s_alarm, TEST_IEEE);
    (void)Alarm_PutDevice(&s_alarm, testText("b"), TEST_IEEE, ALARM_FLAG_ARMED_STAY);
    CHECK(Alarm_NextRow(&s_alarm, &row) && row.kind == MODEL_DB_ALARM_DEVICE_DELETED && strcmp(row.uniqueId, "a") == 0,
          "removed and added again before the delete is written: the deletes first");
    Alarm_RowSaved(&s_alarm, &row);
    CHECK(Alarm_NextRow(&s_alarm, &row) && row.kind == MODEL_DB_ALARM_DEVICE_DELETED && strcmp(row.uniqueId, "b") == 0,
          "its own old row's delete");
    Alarm_RowSaved(&s_alarm, &row);
    CHECK(Alarm_NextRow(&s_alarm, &row) && row.kind == MODEL_DB_ALARM_DEVICE && strcmp(row.uniqueId, "b") == 0 &&
              row.flags == ALARM_FLAG_ARMED_STAY,
          "then its new row, which stays");

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_NO_DB, TEST_START);
    (void)Alarm_PutDevice(&s_alarm, testText("a"), TEST_IEEE, ALARM_FLAG_ARMED_AWAY);
    CHECK(DcStr_EqualText(Alarm_Name(&s_alarm), "default") && !Alarm_NextRow(&s_alarm, &row) &&
              Alarm_RemoveDevice(&s_alarm, TEST_IEEE) && s_alarm.devices[0].ieee == 0,
          "nothing kept: named default, no row due, a removed device's entry free at once");

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    (void)Alarm_SetCode(&s_alarm, testText("1234"));
    (void)Alarm_PutDevice(&s_alarm, testText("k"), TEST_IEEE, ALARM_FLAG_KEYPAD);
    s_verified = 0;
    CHECK(Alarm_KeypadArm(&s_alarm, TEST_IEEE, ALARM_MODE_ARMED_AWAY, testText("1234"), TEST_START) ==
              ALARM_MODE_ARMED_AWAY && s_verified == 1 && Alarm_KeypadPanel(&s_alarm, TEST_IEEE, &status, &seconds),
          "a keypad's arm: its code checked once");
}

static void testDevices(void)
{
    char mask[4];
    uint32_t i;

    testInit();
    Alarm_Start(&s_alarm, ALARM_START_FROM_DB, TEST_START);
    CHECK(Alarm_PutDevice(&s_alarm, testText("00:15:8d:00:01:02:03:04-01-0406-000000000"), TEST_IEEE, 0) ==
              ALARM_REFUSED_TOO_LONG,
          "a uniqueid past 31 refused");

    for (i = 0; i < ALARM_DEVICES_MAX; i++)
        (void)Alarm_PutDevice(&s_alarm, testText("a"), TEST_IEEE + i, ALARM_FLAG_KEYPAD);

    CHECK(Alarm_PutDevice(&s_alarm, testText("a"), TEST_IEEE + i, ALARM_FLAG_KEYPAD) == ALARM_REFUSED_FULL &&
              s_alarm.stats.full == 1,
          "past its devices refused, counted");
    CHECK(strcmp(Alarm_ArmMask(ALARM_FLAG_KEYPAD, mask), "none") == 0 &&
              strcmp(Alarm_ArmMask(ALARM_FLAG_ARM_MASK, mask), "ASN") == 0 &&
              strcmp(Alarm_ArmMask(ALARM_FLAG_ARMED_NIGHT | ALARM_FLAG_ARMED_STAY, mask), "SN") == 0,
          "arm masks as deCONZ v2 writes them");
}

int main(void)
{
    testDefaults();
    testRestore();
    testSet();
    testArm();
    testTrigger();
    testOnItem();
    testKeypad();
    testEdges();
    testDevices();
    return Harness_Finish("unit.alarm");
}
