/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/device/bind_round: the merge of a DDF's bindings, a round through every state,
   deCONZ v2's chunks of six records and its busy mark, the second round's skips, every
   failure, a sleeper, a stale answer, the removal of a stray, and what devices answer that
   deCONZ v2's handlers take too. */

#include "harness.h"
#include "bind_round.h"
#include "dc_mem.h"

#define TEST_IEEE 0xF0D1B8FFFE000001u
#define TEST_COORDINATOR 0x00212EFFFF0A0B0Cu
#define TEST_OTHER 0x00212EFFFF0D0E0Fu

static BindRound s_bind;
static BindRoundAction s_action;
static uint32_t s_nowMs;
static DdfDevice s_ddf;
static DdfBinding s_bindings[BIND_ROUND_MAX + 2];
static DdfReport s_reports[BIND_ROUND_REPORT_MAX + 8];

static DdfReport *testReport(uint32_t index, uint16_t at, uint8_t dt, uint16_t mf)
{
    DdfReport *report = &s_reports[index];

    Dc_memset(report, 0, sizeof(*report));
    report->at = at;
    report->dt = dt;
    report->min = 1;
    report->max = 300;
    report->hasMf = mf != 0;
    report->mf = mf;
    return report;
}

static void testBinding(uint32_t index, uint16_t cluster, uint8_t srcEp, uint32_t firstReport, uint32_t reports)
{
    DdfBinding *binding = &s_bindings[index];

    Dc_memset(binding, 0, sizeof(*binding));
    binding->cluster = cluster;
    binding->srcEp = srcEp;
    binding->reports = &s_reports[firstReport];
    binding->reportCount = reports;
}

static void testDdf(uint32_t bindings)
{
    Dc_memset(&s_ddf, 0, sizeof(s_ddf));
    s_ddf.bindings = s_bindings;
    s_ddf.bindingCount = bindings;
}

static void testEvent(BindRoundEventType type, uint32_t step)
{
    BindRoundEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = s_nowMs;
    event.step = step;
    BindRound_Handle(&s_bind, &event, &s_action);
}

static void testStatus(BindRoundEventType type, uint8_t status)
{
    BindRoundEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = s_nowMs;
    event.step = s_bind.step;
    event.status = status;
    BindRound_Handle(&s_bind, &event, &s_action);
}

static void testTable(const ZdpCodecMgmtBindRsp *table)
{
    BindRoundEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = BIND_ROUND_EV_TABLE;
    event.nowMs = s_nowMs;
    event.step = s_bind.step;
    event.table = table;
    BindRound_Handle(&s_bind, &event, &s_action);
}

/* A Read Reporting Configuration Response: the records asked, as the DDF has them or not. */
static void testConfig(int isValid)
{
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX];
    BindRoundEvent event;
    const DdfReport *ddf;
    uint32_t i;

    Dc_memset(records, 0, sizeof(records));
    Dc_memset(&event, 0, sizeof(event));

    for (i = 0; i < s_bind.askedCount; i++)
    {
        ddf = s_bind.reports[s_bind.asked[i]].ddf;
        records[i].attributeId = ddf->at;
        records[i].type = ddf->dt;
        records[i].minInterval = ddf->min;
        records[i].maxInterval = ddf->max;
        records[i].change = ddf->change;
        event.manufacturerCode = ddf->mf;

        if (!isValid)
            records[i].status = 0x8b;
    }

    event.type = BIND_ROUND_EV_CONFIG;
    event.nowMs = s_nowMs;
    event.step = s_bind.step;
    event.recordCount = s_bind.askedCount;
    event.records = records;
    BindRound_Handle(&s_bind, &event, &s_action);
}

static void testRecord(ZdpCodecBindingRecord *record, uint64_t dst, uint16_t cluster, uint8_t dstEndpoint)
{
    Dc_memset(record, 0, sizeof(*record));
    record->srcIeee = TEST_IEEE;
    record->srcEndpoint = 0x01;
    record->clusterId = cluster;
    record->dstMode = ZDP_ADDR_MODE_IEEE;
    record->dstIeee = dst;
    record->dstEndpoint = dstEndpoint;
}

static void testStart(int isRxOn)
{
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, isRxOn);
    s_nowMs = 1000;
    BindRound_Start(&s_bind, TEST_COORDINATOR, s_nowMs, 1);
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
}

static void testMerge(void)
{
    uint32_t i;

    testReport(0, 0x0000, 0x10, 0);
    testReport(1, 0x0000, 0x10, 0);
    testReport(2, 0x4003, 0x30, 0);
    testBinding(0, 0x0006, 0x01, 0, 1);
    testBinding(1, 0x0006, 0x01, 1, 2);
    testBinding(2, 0x0008, 0x01, 0, 0);
    s_bindings[2].isGroupcast = 1;
    testBinding(3, 0x0702, 0x01, 0, 0);
    s_bindings[3].hasDstEp = 1;
    s_bindings[3].dstEp = 0x02;
    testDdf(4);
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, 1);
    CHECK(s_bind.bindingCount == 3 && s_bind.bindings[1].isGroupcast && s_bind.bindings[1].reportCount == 0 &&
          s_bind.state == BIND_ROUND_OFF,
          "one binding a cluster and source endpoint; the groupcast one an entry of its own, without reports");
    CHECK(s_bind.bindings[0].reportCount == 2 && s_bind.reports[0].ddf == &s_reports[0] &&
          s_bind.reports[1].ddf == &s_reports[2], "the later's reports join the first's, the first of each attribute kept");
    CHECK(s_bind.bindings[0].dstEndpoint == 0x01 && s_bind.bindings[2].dstEndpoint == 0x02,
          "a destination endpoint not stated is the coordinator's 0x01");
    CHECK(s_bind.mgmtBind == BIND_ROUND_MGMT_UNKNOWN, "a DDF silent on supportsMgmtBind leaves it to the device");
    s_ddf.hasMgmtBind = 1;
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, 1);
    CHECK(s_bind.mgmtBind == BIND_ROUND_MGMT_NOT_SUPPORTED, "one that says false is taken at its word");

    for (i = 0; i < BIND_ROUND_MAX + 1; i++)
        testBinding(i, (uint16_t)(0x0100 + i), 0x01, 0, 0);

    testDdf(BIND_ROUND_MAX + 1);
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, 1);
    CHECK(s_bind.bindingCount == BIND_ROUND_MAX && s_bind.dropped == 1, "bindings past the limit are counted, not made");

    testDdf(0);
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, 1);
    BindRound_Start(&s_bind, TEST_COORDINATOR, 1000, 1);
    CHECK(s_bind.state == BIND_ROUND_OFF && !BindRound_Deadline(&s_bind, &i), "a DDF without bindings never starts");
    testBinding(0, 0x0006, 0x01, 0, 1);
    testDdf(1);
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, 1);
    BindRound_Start(&s_bind, 0, 1000, 1);
    CHECK(s_bind.state == BIND_ROUND_OFF, "nor one without the coordinator's address");
}

/* Two bindings, On/Off bound already, metering not; a stray to the coordinator's endpoint 2. */
static void testRound(void)
{
    ZdpCodecMgmtBindRsp table;
    uint32_t atMs = 0;

    testReport(0, 0x0000, 0x10, 0);
    testReport(1, 0x0000, 0x25, 0);
    s_reports[1].change = 1;
    testBinding(0, 0x0006, 0x01, 0, 1);
    testBinding(1, 0x0702, 0x01, 1, 1);
    testDdf(2);
    testStart(1);
    CHECK(s_action.type == BIND_ROUND_ACT_SEND && s_action.request == BIND_ROUND_REQ_MGMT_BIND &&
          s_action.startIndex == 0 && s_action.step == 1, "a round starts with the table, from index 0");
    CHECK(BindRound_IsRunning(&s_bind) && BindRound_Deadline(&s_bind, &atMs) &&
          atMs == s_nowMs + BIND_ROUND_CONFIRM_WITHIN_MS, "and waits for the confirm");
    testEvent(BIND_ROUND_EV_CONFIRMED, 1);
    CHECK(s_action.type == BIND_ROUND_ACT_WAIT && s_action.deadlineMs == s_nowMs + BIND_ROUND_ANSWER_RX_ON_MS,
          "then for the answer, 2 s for a device that is awake");

    Dc_memset(&table, 0, sizeof(table));
    table.entries = 4;
    table.count = 2;
    table.recordCount = 2;
    testRecord(&table.records[0], TEST_COORDINATOR, 0x0006, 0x01);
    testRecord(&table.records[1], TEST_OTHER, 0x0702, 0x01);
    testTable(&table);
    CHECK(s_action.request == BIND_ROUND_REQ_MGMT_BIND && s_action.startIndex == 2 && s_bind.bindings[0].isBound &&
          !s_bind.bindings[1].isBound, "a page names On/Off bound; metering to another device is not ours; next page");

    table.startIndex = 2;
    testRecord(&table.records[0], TEST_COORDINATOR, 0x0006, 0x02);
    table.records[1].srcIeee = TEST_OTHER;
    testTable(&table);
    CHECK(s_bind.isTableWhole && s_bind.strayCount == 1 && s_bind.strays[0].dstEndpoint == 0x02,
          "the last page: On/Off to the coordinator's endpoint 2 is a stray, another device's record is not looked at");
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.binding == 0 && s_action.recordCount == 1 &&
          s_action.records[0].attributeId == 0x0000, "On/Off is bound now, so its report is read back");

    testConfig(1);
    CHECK(s_action.notes.verified == 1 && s_bind.reports[0].isChecked && s_action.request == BIND_ROUND_REQ_BIND &&
          s_action.binding == 1, "read back as the DDF has it; metering is not in the table, so it is bound");
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.notes.isBound && s_action.notes.binding == 1 && s_bind.bindings[1].isBound &&
          s_action.request == BIND_ROUND_REQ_READ_CONFIG, "the Bind_rsp makes it bound, and its report is read back");
    testConfig(0);
    CHECK(s_action.request == BIND_ROUND_REQ_CONFIGURE && s_action.recordCount == 1 && s_action.records[0].type == 0x25 &&
          s_action.records[0].change == 1 && s_action.records[0].maxInterval == 300,
          "not found, so it is configured as the DDF has it");
    testStatus(BIND_ROUND_EV_CONFIGURED, 0);
    CHECK(s_action.notes.configured == 1 && s_action.notes.binding == 1 && s_bind.round == 1 &&
          s_action.request == BIND_ROUND_REQ_UNBIND && s_action.stray.clusterId == 0x0006 &&
          s_action.stray.dstEndpoint == 0x02 && !s_action.notes.isRoundDone,
          "taken; with every binding checked, the stray is unbound before the round is done");
    testStatus(BIND_ROUND_EV_UNBOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.notes.isUnbound && s_action.notes.unbound.dstEndpoint == 0x02 &&
          s_action.request == BIND_ROUND_REQ_MGMT_BIND && s_bind.strayCount == 0,
          "removed, and a round starts again at once, as deCONZ v2's does");

    table.startIndex = 0;
    table.entries = 2;
    testRecord(&table.records[0], TEST_COORDINATOR, 0x0006, 0x01);
    testRecord(&table.records[1], TEST_COORDINATOR, 0x0702, 0x01);
    testTable(&table);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.binding == 1,
          "that round finds both bound; On/Off's report was checked an instant ago, metering's only configured: "
          "it is read back");
    testConfig(1);
    CHECK(s_action.type == BIND_ROUND_ACT_WAIT && s_action.notes.isRoundDone && s_bind.round == 2 &&
          s_bind.state == BIND_ROUND_READY && s_action.deadlineMs == s_nowMs + BIND_ROUND_CHECK_MS,
          "as configured: done, the next an hour away");
    CHECK(s_bind.stale == 0, "nothing was stale");

    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_bind.stale == 1 && s_action.type == BIND_ROUND_ACT_NONE, "an answer while ready is stale");
}

/* Eight reports of one manufacturer code and two of another, on one binding. */
static void testChunks(void)
{
    uint32_t i;

    for (i = 0; i < 8; i++)
        testReport(i, (uint16_t)(0x0500 + i), 0x21, 0);

    testReport(8, 0x0600, 0x21, 0x115f);
    testReport(9, 0x0601, 0x21, 0x115f);
    testBinding(0, 0x0b04, 0x01, 0, 10);
    testDdf(1);
    s_ddf.hasMgmtBind = 1;
    testStart(1);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND, "a device without Mgmt_Bind_req is bound at once");
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.recordCount == 6 &&
          s_action.records[5].attributeId == 0x0505 && s_bind.reportIter == 5,
          "six records read back in one frame, deCONZ v2's most; its loop stops before it counts the sixth");
    testConfig(0);
    CHECK(s_action.request == BIND_ROUND_REQ_CONFIGURE && s_action.recordCount == 5 &&
          s_action.records[4].attributeId == 0x0504, "so five are configured");
    testStatus(BIND_ROUND_EV_CONFIGURED, 0);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.recordCount == 3 &&
          s_action.records[0].attributeId == 0x0505 && s_action.manufacturerCode == 0,
          "and the sixth is read again with the rest of its manufacturer code");
    testConfig(1);
    CHECK(s_action.notes.verified == 8 && s_action.request == BIND_ROUND_REQ_READ_CONFIG &&
          s_action.manufacturerCode == 0x115f && s_action.recordCount == 2,
          "valid: every report marked busy counts as checked, the five configured too; the other code's in a frame "
          "of their own");
    testConfig(0);
    CHECK(s_action.request == BIND_ROUND_REQ_CONFIGURE && s_action.recordCount == 2 && s_action.manufacturerCode == 0x115f,
          "configured from the binding's first report on, those of the code read only");
    testStatus(BIND_ROUND_EV_CONFIGURED, 0);
    CHECK(s_action.notes.isRoundDone && s_bind.round == 1, "the round is done");

    s_nowMs += BIND_ROUND_CHECK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND, "an hour on, a binding made 3600 s ago is made again, past 1800 s");
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.recordCount == 6 &&
          s_action.records[0].attributeId == 0x0500, "and its reports, checked an hour ago, are read back again");

    s_nowMs += 10;
    testConfig(1);
    s_bind.state = BIND_ROUND_READY;
    s_bind.round = 1;
    s_bind.deadlineMs = s_nowMs;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.records[0].attributeId == 0x0506,
          "in a later round, a report checked within the hour is skipped");
}

static void testFailures(void)
{
    ZdpCodecMgmtBindRsp table;
    uint32_t atMs = 0;
    uint32_t step;

    testReport(0, 0x0000, 0x10, 0);
    testBinding(0, 0x0006, 0x01, 0, 1);
    testDdf(1);
    testStart(1);
    step = s_bind.step;
    testEvent(BIND_ROUND_EV_NOT_CONFIRMED, step);
    CHECK(s_action.notes.isRoundFailed && s_bind.state == BIND_ROUND_READY &&
          s_action.deadlineMs == s_nowMs + BIND_ROUND_TICK_MS, "a request not delivered fails the round: again in 5 s");
    testEvent(BIND_ROUND_EV_CONFIRMED, step);
    CHECK(s_bind.stale == 1, "and its late confirm is stale");

    s_nowMs += BIND_ROUND_TICK_MS - 1;
    testEvent(BIND_ROUND_EV_DEADLINE, step);
    CHECK(s_action.type == BIND_ROUND_ACT_NONE, "not before the tick");
    s_nowMs++;
    testEvent(BIND_ROUND_EV_DEADLINE, step);
    CHECK(s_action.request == BIND_ROUND_REQ_MGMT_BIND && s_bind.step == step + 1, "then the round starts over");

    testEvent(BIND_ROUND_EV_CONFIRMED, s_bind.step);
    s_nowMs += BIND_ROUND_ANSWER_RX_ON_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.notes.isRoundFailed && s_action.deadlineMs == s_nowMs + 2 * BIND_ROUND_TICK_MS,
          "an answer that does not come fails it too, the second in a row: again in 10 s");

    s_nowMs += 2 * BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    testEvent(BIND_ROUND_EV_BUSY, s_bind.step);
    CHECK(!s_action.notes.isRoundFailed && s_action.deadlineMs == s_nowMs + BIND_ROUND_BUSY_RETRY_MS,
          "a full network is no failure: again in a second");

    s_nowMs += BIND_ROUND_BUSY_RETRY_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    Dc_memset(&table, 0, sizeof(table));
    table.status = ZDP_STATUS_NOT_SUPPORTED;
    testTable(&table);
    CHECK(s_action.notes.isRoundFailed && s_bind.mgmtBind == BIND_ROUND_MGMT_NOT_SUPPORTED,
          "a device that has no Mgmt_Bind_req says so");
    s_nowMs += 4 * BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND, "and is bound without its table from then on");

    /* an answer before its confirm is taken */
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG, "a Bind_rsp ahead of its confirm moves on");
    testStatus(BIND_ROUND_EV_UNBOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_bind.stale == 2 && s_bind.state == BIND_ROUND_READ_CONFIG, "an answer of another state is stale");
    testConfig(0);
    testStatus(BIND_ROUND_EV_CONFIGURED, 0x86);
    CHECK(s_action.notes.isRoundFailed, "a Configure Reporting refused fails the round");
    CHECK(!BindRound_IsRunning(&s_bind) && BindRound_Deadline(&s_bind, &atMs) && atMs == s_nowMs + 8 * BIND_ROUND_TICK_MS,
          "which waits twice as long again: the fourth in a row");
}

/* A device that never answers is asked less and less often, down to once an hour; a
   round done, or the device starting over, asks again at the tick. */
static void testBackoff(void)
{
    uint32_t atMs = 0;
    uint32_t i;

    CHECK(BindRound_RetryMs(0) == BIND_ROUND_TICK_MS && BindRound_RetryMs(1) == BIND_ROUND_TICK_MS &&
          BindRound_RetryMs(2) == 2 * BIND_ROUND_TICK_MS && BindRound_RetryMs(3) == 4 * BIND_ROUND_TICK_MS,
          "5 s, 10 s, 20 s");
    CHECK(BindRound_RetryMs(10) == 512 * BIND_ROUND_TICK_MS && BindRound_RetryMs(11) == BIND_ROUND_CHECK_MS &&
          BindRound_RetryMs(0xffffffffu) == BIND_ROUND_CHECK_MS, "and at most the hour between rounds");

    testReport(0, 0x0000, 0x10, 0);
    testBinding(0, 0x0006, 0x01, 0, 1);
    testDdf(1);
    s_ddf.hasMgmtBind = 1;
    testStart(1);

    /* switched off: each request confirmed not sent, the round failed */
    for (i = 1; i <= 14; i++)
    {
        testEvent(BIND_ROUND_EV_NOT_CONFIRMED, s_bind.step);

        if (!BindRound_Deadline(&s_bind, &atMs) || atMs != s_nowMs + BindRound_RetryMs(i))
            break;

        s_nowMs = atMs;
        testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    }

    CHECK(i == 15 && s_bind.failures == 14, "fourteen rounds failed, each waited for longer");
    testEvent(BIND_ROUND_EV_NOT_CONFIRMED, s_bind.step);
    CHECK(s_action.deadlineMs == s_nowMs + BIND_ROUND_CHECK_MS, "now an hour apart");
    s_nowMs += BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_AWAKE, s_bind.step);
    CHECK(s_action.type == BIND_ROUND_ACT_NONE && s_bind.failures == 15, "heard: no sooner, as one that refuses a step");

    /* it announces itself again: the round starts at once, and a failure waits the tick */
    BindRound_Start(&s_bind, TEST_COORDINATOR, s_nowMs, 1);
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    testEvent(BIND_ROUND_EV_NOT_CONFIRMED, s_bind.step);
    CHECK(s_bind.failures == 1 && s_action.deadlineMs == s_nowMs + BIND_ROUND_TICK_MS, "started over: 5 s");

    /* a round done starts over too */
    s_nowMs += BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    testEvent(BIND_ROUND_EV_NOT_CONFIRMED, s_bind.step);
    s_nowMs += 2 * BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    testConfig(1);
    CHECK(s_action.notes.isRoundDone && s_bind.failures == 0, "a round done: none in a row");
}

static void testSleeper(void)
{
    uint32_t atMs = 0;
    BindRoundEvent event;

    testReport(0, 0x0000, 0x10, 0);
    testBinding(0, 0x0006, 0x01, 0, 1);
    testDdf(1);
    s_ddf.hasMgmtBind = 1;
    testStart(0);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND, "a sleeper's first round runs at once: it was just heard");
    testEvent(BIND_ROUND_EV_CONFIRMED, s_bind.step);
    CHECK(s_action.deadlineMs == s_nowMs + BIND_ROUND_ANSWER_RX_OFF_MS, "its answers are waited for 8 s");
    testEvent(BIND_ROUND_EV_NOT_CONFIRMED, s_bind.step);
    s_nowMs += BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.type == BIND_ROUND_ACT_NONE && s_bind.isWaitingOnAwake && !BindRound_Deadline(&s_bind, &atMs),
          "after a failure the next waits until it is heard, with no deadline");
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.type == BIND_ROUND_ACT_NONE, "a deadline meanwhile changes nothing");

    Dc_memset(&event, 0, sizeof(event));
    event.type = BIND_ROUND_EV_AWAKE;
    event.nowMs = s_nowMs;
    event.isAtCapacity = 1;
    BindRound_Handle(&s_bind, &event, &s_action);
    CHECK(s_action.type == BIND_ROUND_ACT_WAIT && s_action.deadlineMs == s_nowMs + BIND_ROUND_BUSY_RETRY_MS,
          "heard while too many rounds run: it waits a second");
    s_nowMs += BIND_ROUND_BUSY_RETRY_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND, "and starts then, still counted awake");
    testEvent(BIND_ROUND_EV_AWAKE, s_bind.step);
    CHECK(s_action.type == BIND_ROUND_ACT_NONE && s_bind.stale == 0, "heard while a round runs: nothing to do");

    /* kept from an earlier run, not heard yet */
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, 0);
    BindRound_Start(&s_bind, TEST_COORDINATOR, s_nowMs, 0);
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.type == BIND_ROUND_ACT_NONE && s_bind.isWaitingOnAwake,
          "a kept sleeper's first round waits until it is heard");
    testEvent(BIND_ROUND_EV_AWAKE, s_bind.step);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND, "and starts when it is");
}

static void testUnbindRefused(void)
{
    ZdpCodecMgmtBindRsp table;
    uint32_t i;

    testReport(0, 0x0000, 0x10, 0);
    testBinding(0, 0x0006, 0x01, 0, 0);
    testDdf(1);
    testStart(1);
    Dc_memset(&table, 0, sizeof(table));
    table.entries = 2;
    table.count = 2;
    table.recordCount = 2;
    testRecord(&table.records[0], TEST_COORDINATOR, 0x0006, 0x01);
    testRecord(&table.records[1], TEST_COORDINATOR, 0x0300, 0x01);
    testTable(&table);
    CHECK(s_action.request == BIND_ROUND_REQ_UNBIND && s_action.stray.clusterId == 0x0300,
          "a binding to the coordinator of a cluster the DDF has none for is a stray");
    testStatus(BIND_ROUND_EV_UNBOUND, 0x88);
    CHECK(s_action.notes.isUnbindRefused && s_action.notes.isRoundDone && s_bind.state == BIND_ROUND_READY,
          "a device that will not remove it ends the round, asked again in the next one, not at each tick");

    s_nowMs += BIND_ROUND_CHECK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);

    for (i = 0; i < BIND_ROUND_REMOVALS_MAX + 1 && s_action.request != 0; i++)
    {
        testTable(&table);

        if (s_action.request == BIND_ROUND_REQ_UNBIND)
            testStatus(BIND_ROUND_EV_UNBOUND, ZDP_STATUS_SUCCESS);
    }

    CHECK(s_bind.removals == 0 && s_action.notes.isRoundDone && i == BIND_ROUND_REMOVALS_MAX + 1,
          "one that says it removed it but keeps it is unbound 16 times, then left until the next hour");
}

static void testGroupRecord(ZdpCodecBindingRecord *record, uint16_t cluster, uint16_t group)
{
    testRecord(record, 0, cluster, 0);
    record->dstMode = ZDP_ADDR_MODE_GROUP;
    record->dstGroup = group;
}

/* A dimmer as IKEA's RODRET: On/Off and Level to config/group's first group, its battery
   reported to the coordinator. */
static void testGroupcast(void)
{
    static const uint16_t s_groups[1] = { 20000 };
    ZdpCodecMgmtBindRsp table;

    testReport(0, 0x0021, 0x20, 0);
    testBinding(0, 0x0006, 0x01, 0, 0);
    s_bindings[0].isGroupcast = 1;
    testBinding(1, 0x0008, 0x01, 0, 0);
    s_bindings[1].isGroupcast = 1;
    testBinding(2, 0x0001, 0x01, 0, 1);
    testDdf(3);
    BindRound_Init(&s_bind, &s_ddf, TEST_IEEE, 1);
    CHECK(s_bind.bindingCount == 3 && s_bind.bindings[0].isGroupcast && s_bind.bindings[0].group == 0,
          "both groupcast bindings are entries, no group until config/group names one");
    BindRound_SetGroups(&s_bind, s_groups, 1);
    CHECK(s_bind.bindings[0].group == 20000 && s_bind.bindings[1].group == 20000 && s_bind.bindings[2].group == 0,
          "config/group's first entry is both groupcast bindings' group");
    s_nowMs = 1000;
    BindRound_Start(&s_bind, TEST_COORDINATOR, s_nowMs, 1);
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);

    Dc_memset(&table, 0, sizeof(table));
    table.entries = 3;
    table.count = 3;
    table.recordCount = 3;
    testGroupRecord(&table.records[0], 0x0006, 20000);
    testGroupRecord(&table.records[1], 0x0008, 0x1234);
    testGroupRecord(&table.records[2], 0x0300, 0x1234);
    testTable(&table);
    CHECK(s_bind.bindings[0].isBound && !s_bind.bindings[1].isBound && s_bind.strayCount == 1 &&
          s_bind.strays[0].dstMode == ZDP_ADDR_MODE_GROUP && s_bind.strays[0].clusterId == 0x0008 &&
          s_bind.strays[0].group == 0x1234,
          "On/Off to its group is bound; Level to another group is a stray; a cluster the DDF binds to no group is "
          "none of its business");
    CHECK(s_action.request == BIND_ROUND_REQ_BIND && s_action.binding == 1,
          "On/Off is passed over without a read of reports; Level is bound to its group");
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND && s_action.binding == 2, "then the battery to the coordinator");
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    testConfig(0);
    testStatus(BIND_ROUND_EV_CONFIGURED, 0);
    CHECK(s_action.request == BIND_ROUND_REQ_UNBIND && s_action.stray.dstMode == ZDP_ADDR_MODE_GROUP &&
          s_action.stray.group == 0x1234, "and last, Level's binding to the other group is removed");
    testStatus(BIND_ROUND_EV_UNBOUND, ZDP_STATUS_SUCCESS);

    /* config/group set to null: no group, so the group bindings are strays */
    BindRound_SetGroups(&s_bind, s_groups, 0);
    table.count = 1;
    table.recordCount = 1;
    table.entries = 1;
    testGroupRecord(&table.records[0], 0x0006, 20000);
    testTable(&table);
    CHECK(s_bind.strayCount == 1 && s_bind.strays[0].group == 20000 && s_action.request == BIND_ROUND_REQ_BIND &&
          s_action.binding == 2, "with config/group naming no group, the groupcast bindings are passed over, and a "
          "group binding of theirs is a stray, as deCONZ v2 removes it");
}

/* deCONZ v2's binding to a device its core does not know: a stray only as the model marks it. */
static void testUnknownDevice(void)
{
    ZdpCodecMgmtBindRsp table;
    BindRoundEvent event;

    testReport(0, 0x0000, 0x10, 0);
    testBinding(0, 0x0006, 0x01, 0, 0);
    testDdf(1);
    testStart(1);
    Dc_memset(&table, 0, sizeof(table));
    table.entries = 3;
    table.count = 3;
    table.recordCount = 3;
    testRecord(&table.records[0], TEST_COORDINATOR, 0x0006, 0x01);
    testRecord(&table.records[1], TEST_OTHER, 0x0006, 0x01);
    testRecord(&table.records[2], TEST_OTHER + 1, 0x0006, 0x0b);
    Dc_memset(&event, 0, sizeof(event));
    event.type = BIND_ROUND_EV_TABLE;
    event.nowMs = s_nowMs;
    event.step = s_bind.step;
    event.table = &table;
    event.unknownMask = 0x04;
    BindRound_Handle(&s_bind, &event, &s_action);
    CHECK(s_bind.strayCount == 1 && s_bind.strays[0].dstIeee == TEST_OTHER + 1 && s_bind.strays[0].dstEndpoint == 0x0b,
          "the binding to the device the model marks unknown is a stray; the one to a device it knows is not");
    CHECK(s_action.request == BIND_ROUND_REQ_UNBIND && s_action.stray.dstIeee == TEST_OTHER + 1 &&
          s_action.stray.dstMode == ZDP_ADDR_MODE_IEEE, "and it is unbound, its Unbind_req naming that device");
}

/* A read that timed out leaves its report busy; the next round's first valid read marks
   it checked as deCONZ v2's busy mark does, and its own read again: counted once. */
static void testBusyCountedOnce(void)
{
    testReport(0, 0x0000, 0x10, 0);
    testReport(1, 0x0000, 0x25, 0);
    testBinding(0, 0x0006, 0x01, 0, 1);
    testBinding(1, 0x0702, 0x01, 1, 1);
    testDdf(2);
    s_ddf.hasMgmtBind = 1;
    testStart(1);
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    testConfig(1);
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.records[0].attributeId == 0x0000 &&
          s_bind.reports[1].isBusy, "metering's report asked: busy");
    s_nowMs += BIND_ROUND_CONFIRM_WITHIN_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.notes.isRoundFailed && s_bind.reports[1].isBusy, "no answer: the round fails, the mark stays");

    s_nowMs += BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.binding == 0,
          "the next round: both bound a moment ago, On/Off's report read first");
    testConfig(1);
    CHECK(s_action.notes.verified == 2 && s_action.request == BIND_ROUND_REQ_READ_CONFIG && s_action.binding == 1,
          "On/Off read back valid: metering's busy report is counted checked with it, unread, then read itself");
    testConfig(1);
    CHECK(s_action.notes.isRoundDone && BindRound_CheckedInRound(&s_bind) == 2,
          "read again in round 0, and the round ends with two reports checked, not three");
}

/* What devices answer that deCONZ v2's handlers take too. */
static void testDeviceAnswers(void)
{
    ZdpCodecMgmtBindRsp table;
    BindRoundEvent event;

    testReport(0, 0x0000, 0x10, 0);
    testBinding(0, 0x0006, 0x01, 0, 1);
    testDdf(1);
    testStart(1);
    Dc_memset(&table, 0, sizeof(table));
    table.status = 0x80;
    testTable(&table);
    CHECK(s_action.notes.isRoundFailed && s_bind.mgmtBind == BIND_ROUND_MGMT_UNKNOWN,
          "a Mgmt_Bind_rsp of another error fails the round and says nothing of the command");

    s_nowMs += BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    Dc_memset(&table, 0, sizeof(table));
    table.entries = 3;
    table.count = 2;
    table.recordCount = 2;
    testRecord(&table.records[0], TEST_COORDINATOR, 0x0006, 0x01);
    table.records[0].dstMode = ZDP_ADDR_MODE_GROUP;
    testRecord(&table.records[1], TEST_COORDINATOR, 0x0300, 0x01);
    table.records[1].dstMode = ZDP_ADDR_MODE_GROUP;
    testTable(&table);
    CHECK(s_action.request == BIND_ROUND_REQ_MGMT_BIND && s_bind.strayCount == 0 && !s_bind.bindings[0].isBound,
          "group records are neither ours nor strays");
    table.startIndex = 2;
    table.count = 0;
    table.recordCount = 0;
    testTable(&table);
    CHECK(s_action.request == BIND_ROUND_REQ_BIND && s_bind.isTableWhole,
          "a page of no records ends the table, short of the entries it names, where deCONZ v2 would ask the same page "
          "again until the round fails");

    testStatus(BIND_ROUND_EV_BOUND, 0x8c);
    CHECK(s_action.notes.isRoundFailed && !s_bind.bindings[0].isBound, "a Bind_rsp of TABLE_FULL fails the round");

    s_nowMs += 2 * BIND_ROUND_TICK_MS;
    testEvent(BIND_ROUND_EV_DEADLINE, s_bind.step);
    table.startIndex = 0;
    table.entries = 0;
    testTable(&table);
    testStatus(BIND_ROUND_EV_BOUND, ZDP_STATUS_SUCCESS);
    CHECK(s_action.request == BIND_ROUND_REQ_READ_CONFIG, "bound the next time");

    /* a Default Response refusing the read reaches the machine with no records */
    Dc_memset(&event, 0, sizeof(event));
    event.type = BIND_ROUND_EV_CONFIG;
    event.nowMs = s_nowMs;
    event.step = s_bind.step;
    BindRound_Handle(&s_bind, &event, &s_action);
    CHECK(s_action.request == BIND_ROUND_REQ_CONFIGURE && s_action.recordCount == 1,
          "a read of the configuration refused: the report is configured");
    testStatus(BIND_ROUND_EV_CONFIGURED, 0);
    CHECK(s_action.notes.isRoundDone && s_bind.stale == 0, "and the round is done");
}

int main(void)
{
    testMerge();
    testRound();
    testChunks();
    testFailures();
    testBackoff();
    testSleeper();
    testUnbindRefused();
    testDeviceAnswers();
    testGroupcast();
    testBusyCountedOnce();
    testUnknownDevice();
    return Harness_Finish("unit.bind_round");
}
