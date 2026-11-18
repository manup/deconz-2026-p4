/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The web app's snapshot (src/webapp/stats_json.h) and the reports it is made of
   (src/runtime/stats.h): a report goes through a message and back the same; the
   snapshot of fixed reports and devices is, octet for octet, the fixture the page's own
   suite reads (test/fixtures/webapp/snapshot.json, the first argument), so the two sides
   agree on its shape. */

#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "actor/message_rw.h"
#include "stats_json.h"

static Model s_model;
static StatsSource s_sources[4];
static char s_json[16384];

static void testReportMessage(void)
{
    static unsigned char buffer[4096];
    StatsReport report;
    StatsReport back;
    struct am_message msg;
    uint32_t length;
    uint16_t tag;

    Stats_Begin(&report, DC_STR("store"), DC_STR("store"));
    Stats_Region(&report, DC_STR("sqlite heap"), STATS_REGION_BYTES, 8388608, 312000, 401344, 2);
    Stats_Region(&report, DC_STR("a name much longer than its room"), STATS_REGION_ENTRIES, 64, 6, 7, 0);
    Stats_Counter(&report, DC_STR("jobsRun"), 418);
    CHECK(strcmp(report.regions[1].name, "a name much longer than") == 0, "a name past its room is cut, terminated");

    AM_MessageInit(&msg, sizeof(buffer), buffer);
    Stats_PutReport(&msg, 77, &report);
    length = msg.pos;
    CHECK(msg.status == AM_MSG_STATUS_OK && length < 4096, "a report fits a message");
    AM_MessageInit(&msg, length, buffer);
    CHECK(Stats_GetReport(&msg, &tag, &back) == DC_OK && tag == 77, "a report read back from its message");
    CHECK(memcmp(&report, &back, sizeof(report)) == 0, "the same");
    AM_MessageInit(&msg, length - 3, buffer);
    CHECK(Stats_GetReport(&msg, &tag, &back) == DC_ERR_INVALID, "one cut short is refused");
}

static DcAtom testAtom(const char *text)
{
    DcAtom atom = 0;

    DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(text, 64), &atom);
    return atom;
}

/* The fixture's inputs: four sources, one not answered, one an allocator's; two devices and a network up. */
static void testInputs(StatsSnapshot *snapshot)
{
    static DdfDevice weather;
    StatsReport *report;
    ModelDevice *device;

    memset(snapshot, 0, sizeof(*snapshot));
    weather.path = "/usr/share/deCONZ/devices/xiaomi/xiaomi_weather.json";
    report = &s_sources[0].report;
    Stats_Begin(report, DC_STR("runtime"), DC_STR("any"));
    Stats_Region(report, DC_STR("messages"), STATS_REGION_BYTES, 1048576, 412160, 943936, 0);
    Stats_Counter(report, DC_STR("sendsFailed"), 0);
    s_sources[0].hasReport = 1;
    s_sources[0].isAnswered = 1;

    report = &s_sources[1].report;
    Stats_Begin(report, DC_STR("net"), DC_STR("net0"));
    Stats_Region(report, DC_STR("network 0"), STATS_REGION_FIXED, 167144, 0, 0, 0);
    Stats_Region(report, DC_STR("requests"), STATS_REGION_ENTRIES, 32, 3, 9, 1);
    Stats_Counter(report, DC_STR("apsReceived"), 1204);
    Stats_Counter(report, DC_STR("apsSent"), 2310);
    Stats_Counter(report, DC_STR("apsFailed"), 7);
    s_sources[1].hasReport = 1;
    s_sources[1].isAnswered = 0;

    report = &s_sources[2].report;
    Stats_Begin(report, DC_STR("store"), DC_STR("store"));
    Stats_Region(report, DC_STR("sqlite heap"), STATS_REGION_HEAP, 8388608, 249664, 401344, 0);
    s_sources[2].hasReport = 1;
    s_sources[2].isAnswered = 1;

    /* one never reported is left out */
    s_sources[3].hasReport = 0;

    memset(&s_model, 0, sizeof(s_model));
    s_model.atoms = Harness_Atoms();
    s_model.network.state = NET_STATE_UP;
    s_model.network.channel = 12;
    s_model.network.panId = 0x4237;
    s_model.resources[0].itemCount = 4;
    s_model.resources[1].itemCount = 3;

    device = &s_model.devices[3];
    device->isUsed = 1;
    device->ieee = 0x00158d00010ffd66u;
    device->networkAddress = 0x9ce6;
    device->manufacturer = testAtom("LUMI");
    device->model = testAtom("lumi.weather");
    device->ddfDevice = &weather;
    device->firstResource = 0;
    device->resourceCount = 2;
    device->interview.state = INTERVIEW_DONE;
    device->isHeard = 1;
    device->heardMs = 1000 + 3000;
    device->framesIn = 12;
    device->framesOut = 5;
    device->framesFailed = 1;

    device = &s_model.devices[7];
    device->isUsed = 1;
    device->ieee = 0x10bda3fffeb21360u;
    device->networkAddress = 0x2c8c;
    device->isKept = 1;
    device->interview.state = INTERVIEW_IDLE;

    snapshot->t = 5000;
    snapshot->startMs = 1000;
    snapshot->version = DC_STR("0.1.0");
    snapshot->hasNetwork = 1;
    snapshot->hasProcess = 1;
    snapshot->resident = 41000000;
    snapshot->residentPeak = 43118592;
    snapshot->sourceCount = 4;
    snapshot->sources = s_sources;
    snapshot->model = &s_model;
}

static void testSnapshot(const char *fixture)
{
    static char expected[16384];
    StatsSnapshot snapshot;
    JsonOut out;
    DcStr text;
    size_t length = 0;
    FILE *f;

    testInputs(&snapshot);
    JsonOut_Init(&out, s_json, sizeof(s_json));
    StatsJson_Write(&out, &snapshot);
    CHECK(JsonOut_Finish(&out, &text) == DC_OK, "the snapshot written, its keys in order");

    f = fopen(fixture, "rb");

    if (f)
    {
        length = fread(expected, 1, sizeof(expected) - 1, f);
        fclose(f);
    }

    /* the fixture ends with a line end, which the snapshot does not */
    while (length > 0 && expected[length - 1] == '\n')
        length--;

    CHECK(text.length == length && memcmp(text.text, expected, length) == 0, "octet for octet the page's fixture");

    if (text.length != length || memcmp(text.text, expected, length) != 0)
        printf("written:\n%.*s\n", (int)text.length, text.text);

    JsonOut_Init(&out, s_json, 600);
    StatsJson_Write(&out, &snapshot);
    CHECK(JsonOut_Finish(&out, &text) == DC_ERR_NO_SPACE, "one that does not fit is refused, not cut");

    snapshot.hasNetwork = 0;
    JsonOut_Init(&out, s_json, sizeof(s_json));
    StatsJson_Write(&out, &snapshot);
    CHECK(JsonOut_Finish(&out, &text) == DC_OK && strstr(text.text, "\"network\":{\"state\":\"none\"}") != 0,
          "without a network, its state is none");
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;

    testReportMessage();
    testSnapshot(argv[1]);
    return Harness_Finish("stats_json");
}
