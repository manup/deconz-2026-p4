/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/ddf/ddf_compile: a DDF's sub-devices, items, functions and bindings, the merge with
   the generic items as deCONZ v2 merges them, what is left out as deCONZ v2 leaves it out,
   and what is refused. */

#include "harness.h"
#include "ddf_compile.h"
#include "dc_mem.h"
#include "pl.h"
#include "harness_atoms.h"

#define TEST_ARENA_BYTES (256 * 1024)
#define TEST_TOKENS 4096

static DdfIndex s_index;
static DdfGeneric s_generic;
static Arena s_arena;
static cj_token s_tokens[TEST_TOKENS];
ARENA_STORAGE(s_storage, TEST_ARENA_BYTES);

static const char s_constants[] = "{\"manufacturers\": {}, \"device-types\": {\"$TYPE_SMART_PLUG\": \"Smart plug\"}}";

static const char s_genericOn[] =
    "{\"schema\": \"resourceitem1.schema.json\", \"id\": \"state/on\", \"datatype\": \"Bool\", \"access\": \"RW\", "
    "\"public\": true, \"default\": false, \"implicit\": false, \"description\": \"On or off.\", "
    "\"parse\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0006\", \"at\": \"0x0000\", \"eval\": \"Item.val = Attr.val\"}, "
    "\"read\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0006\", \"at\": \"0x0000\"}, \"refresh.interval\": 5}";

static const char s_genericId[] = "{\"schema\": \"resourceitem1.schema.json\", \"id\": \"attr/id\", \"datatype\": \"String\", "
                                  "\"access\": \"R\", \"public\": true, \"implicit\": true}";

static const char s_plug[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"plug\", \"status\": \"Gold\", "
    "\"sleeper\": false, \"subdevices\": [{\"type\": \"$TYPE_SMART_PLUG\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], \"items\": [{\"name\": \"attr/id\"}, "
    "{\"name\": \"state/on\", \"refresh.interval\": 360}, "
    "{\"name\": \"config/on/startup\", \"static\": 255, \"parse\": {\"fn\": \"none\"}}, "
    "{\"name\": \"state/current\", \"default\": 0, \"parse\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0B04\", "
    "\"at\": [\"0x0508\", \"0x050B\"], \"eval\": \"if (Attr.val != 65535) { Item.val = Attr.val }\"}, "
    "\"read\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0B04\", \"at\": \"0x0508\"}, \"values\": [[0, \"zero\"]]}]}], "
    "\"bindings\": [{\"bind\": \"unicast\", \"src.ep\": 1, \"cl\": \"0x0006\", \"report\": [{\"at\": \"0x0000\", "
    "\"dt\": \"0x10\", \"min\": 1, \"max\": 300}, {\"at\": \"0x0000\", \"dt\": \"0x10\", \"min\": 1, \"max\": 84600}, "
    "{\"at\": \"0x0000\", \"dt\": \"0x25\", \"min\": 1, \"max\": 300, \"change\": 1}, "
    "{\"at\": \"0x0000\", \"dt\": \"0x25\", \"min\": 1, \"max\": 300, \"change\": \"0x000000000000000000000001\"}]}, "
    "{\"bind\": \"groupcast\", \"src.ep\": 1, \"cl\": \"0x0006\", \"config.group\": 0}]}";

static DcStatus testCompile(const char *text, const DdfDevice **device, DdfCompileReport *report)
{
    return Ddf_Compile(text, Dc_strnlen(text, 8192), "m/plug.json", &s_index, &s_generic, 0, &s_arena, s_tokens,
                       TEST_TOKENS, device, report);
}

static DcAtom testAtom(const char *text)
{
    DcAtom atom = 0;

    (void)DcAtoms_Find(Harness_Atoms(), DcStr_Bounded(text, 64), &atom);
    return atom;
}

static const char *testText(DcAtom atom)
{
    return DcAtoms_Text(Harness_Atoms(), atom).text;
}

static void testInit(void)
{
    DdfCompileReport report;

    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfIndex_AddConstants(&s_index, s_constants, sizeof(s_constants) - 1, s_tokens, TEST_TOKENS);
    Arena_Init(&s_arena, s_storage, TEST_ARENA_BYTES);
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    DdfGeneric_AddFile(&s_generic, s_genericOn, sizeof(s_genericOn) - 1, "generic/items/x.json", 0, &s_arena,
                       s_tokens, TEST_TOKENS, &report);
    DdfGeneric_AddFile(&s_generic, s_genericId, sizeof(s_genericId) - 1, "generic/items/x.json", 0, &s_arena,
                       s_tokens, TEST_TOKENS, &report);
}

static void testGeneric(void)
{
    const DdfItem *on;

    testInit();
    on = DdfGeneric_Item(&s_generic, testAtom("state/on"));
    CHECK(s_generic.count == 2 && on != 0, "generic items are read by their id");
    CHECK(on && Dc_streq(testText(on->datatype), "Bool") && on->access == 'B' && on->hasPublic && on->isPublic,
          "with their type, access and visibility");
    CHECK(on && on->parse.fn == DDF_FN_ZCL_ATTR && on->parse.cluster == 0x0006 && on->parse.hasEp &&
          on->parse.ep == DDF_EP_AUTO && on->refreshInterval == 5, "and their functions");
    CHECK(on && on->defaultValue.kind == DDF_VALUE_BOOL && on->defaultValue.number == 0, "and their default");
}

/* A generic command with parameters and a computed payload, as the generic bri;
   one of the same id later takes its place; and a DDF's entries, which change one, take
   one away and add its own. */
static const char s_bri[] =
    "{\"schema\": \"resourcecommand1.schema.json\", \"id\": \"bri\", \"description\": \"To a brightness.\", "
    "\"params\": [{\"name\": \"bri\", \"datatype\": \"UInt8\", \"range\": [1, 254]}, "
    "{\"name\": \"transitiontime\", \"datatype\": \"UInt16\", \"default\": 4}], "
    "\"targets\": {\"state/bri\": \"Param.bri\", \"state/on\": \"true\"}, \"requires\": [\"state/bri\"], "
    "\"send\": {\"fn\": \"zcl:cmd\", \"ep\": 0, \"cl\": \"0x0008\", \"cmd\": \"0x04\", "
    "\"eval\": \"('00' + Param.bri.toString(16)).slice(-2)\"}, \"state.timeout\": 8}";

static const char s_warn[] =
    "{\"schema\": \"resourcecommand1.schema.json\", \"id\": \"warn\", \"params\": [], \"requires\": [\"state/alert\"], "
    "\"clusters\": [\"0x0502\", 3], \"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0502\", \"cmd\": \"0x00\"}}";

static const char s_warnBad[] =
    "{\"schema\": \"resourcecommand1.schema.json\", \"id\": \"warn\", \"params\": [], \"clusters\": \"0x0502\", "
    "\"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0502\", \"cmd\": \"0x00\"}}";

static const char s_briAgain[] =
    "{\"schema\": \"resourcecommand1.schema.json\", \"id\": \"bri\", \"description\": \"The user's.\", "
    "\"params\": [], \"targets\": {\"state/bri\": \"254\"}, "
    "\"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0008\", \"cmd\": \"0x04\", \"payload\": \"fe0a00\"}}";

static const char s_commanded[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"tuyaplug\", "
    "\"subdevices\": [{\"type\": \"$TYPE_SMART_PLUG\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], \"items\": [{\"name\": \"state/on\"}], "
    "\"commands\": [{\"name\": \"toggle\", \"send\": {\"fn\": \"tuya\", \"dpid\": 1, \"dt\": \"0x01\", "
    "\"eval\": \"Item.val ? '01' : '00'\"}}, {\"name\": \"identify\", \"disabled\": true}, "
    "{\"name\": \"vendor/calibrate\", \"description\": \"Calibrates.\", \"targets\": {}, "
    "\"send\": {\"fn\": \"zcl:cmd\", \"ep\": 1, \"cl\": \"0xfc00\", \"cmd\": \"0x02\", \"mf\": \"0x1234\"}}]}]}";

/* A function file: its parse a script, its read
   a frame alone, its write a frame and a script; the scripts read beside the file. */
static const char s_vendorFunction[] =
    "{\"fn\": \"vendor:dp\", \"parse\": {\"script\": \"vendor_dp_from_report.js\"}, "
    "\"read\": {\"cl\": \"0xef00\", \"cmd\": \"0x03\", \"fc\": \"0x11\", \"ep\": 1}, "
    "\"write\": {\"cl\": \"0xef00\", \"cmd\": \"0x00\", \"fc\": \"0x11\", \"ep\": 1, "
    "\"eval\": \"'00' + Param.value\"}}";

static const char s_nativeFunction[] = "{\"fn\": \"zcl:attr\", \"parse\": {}}";
static const char s_deprecatedZcl[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"old\", "
    "\"subdevices\": [{\"type\": \"t\", \"restapi\": \"/sensors\", \"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\", \"parse\": {\"fn\": \"zcl\", \"cl\": \"0x0006\", \"at\": \"0x0000\", "
    "\"eval\": \"Item.val = Attr.val\"}}]}]}";

static DcStatus testScript(void *context, const char *path, const char *script, const char **text, uint32_t *length)
{
    static const char source[] = "Attr.id = Param.dpid; Attr.val = ZclFrame.at(6); true";

    (void)context;

    if (!Dc_streq(path, "generic/functions/vendor_dp.json") || !Dc_streq(script, "vendor_dp_from_report.js"))
        return DC_ERR_NOT_FOUND;

    *text = source;
    *length = sizeof(source) - 1;
    return DC_OK;
}

static void testFunctionFiles(void)
{
    DdfScriptReader reader = { testScript, 0 };
    const DdfFunctionFile *file;
    const DdfDevice *device = 0;
    DdfCompileReport report;

    testInit();
    CHECK(DdfGeneric_AddFunctionFile(&s_generic, s_vendorFunction, sizeof(s_vendorFunction) - 1,
                                     "generic/functions/vendor_dp.json", &reader, &s_arena, s_tokens, TEST_TOKENS,
                                     &report) == DC_OK && s_generic.functionCount == 1,
          "a function file is read by its function's name");
    file = DdfGeneric_Function(&s_generic, testAtom("vendor:dp"));
    CHECK(file && file->parse.fn == DDF_FN_SCRIPTED && file->parse.program && file->read.fn == DDF_FN_ZCL_CMD &&
              file->read.cluster == 0xef00 && file->read.cmd == 0x03 && file->read.fc == 0x11 && file->read.ep == 1 &&
              !file->read.program && file->write.fn == DDF_FN_ZCL_CMD && file->write.cmd == 0x00 && file->write.program,
          "its parse a script read beside it, its read a frame, its write a frame with an eval");
    CHECK(testCompile(s_deprecatedZcl, &device, &report) == DC_OK && device &&
              device->subDevices[0].items[0].parse.fn == DDF_FN_ZCL_ATTR && report.functionsUnknown == 0,
          "deCONZ v2's deprecated zcl is zcl:attr");
    CHECK(DdfGeneric_AddFunctionFile(&s_generic, s_nativeFunction, sizeof(s_nativeFunction) - 1,
                                     "generic/functions/x.json", 0, &s_arena, s_tokens, TEST_TOKENS, &report) ==
              DC_ERR_INVALID && s_generic.functionCount == 1,
          "a file of a native function refused");
}

static const char s_virtualType[] =
    "{\"schema\": \"p4-resource1\", \"type\": \"Daylight\", \"virtual\": true, \"modelid\": \"PHDL00\", "
    "\"manufacturername\": \"Philips\", \"swversion\": \"1.0\", \"items\": [{\"name\": \"state/on\"}]}";
static const char s_virtualUnnamed[] =
    "{\"schema\": \"p4-resource1\", \"type\": \"CLIPGenericFlag\", \"virtual\": true, \"items\": [{\"name\": \"state/on\"}]}";

/* a virtual type's names a sensor of it alone is made with, as its resource file gives them */
static void testVirtualTypes(void)
{
    const DdfVirtualType *type;
    DdfCompileReport report;

    testInit();
    CHECK(DdfGeneric_AddVirtualFile(&s_generic, s_virtualType, sizeof(s_virtualType) - 1,
                                    "generic/resources/daylight.json", &s_arena, s_tokens, TEST_TOKENS, &report) == DC_OK,
          "a virtual type read");
    type = DdfGeneric_VirtualType(&s_generic, testAtom("Daylight"));
    CHECK(type && type->itemCount == 1 && type->modelId == testAtom("PHDL00") &&
              type->manufacturer == testAtom("Philips") && type->swVersion == testAtom("1.0"),
          "its modelid, manufacturername and swversion");
    CHECK(DdfGeneric_AddVirtualFile(&s_generic, s_virtualUnnamed, sizeof(s_virtualUnnamed) - 1,
                                    "generic/resources/clip_generic_flag.json", &s_arena, s_tokens, TEST_TOKENS,
                                    &report) == DC_OK &&
              DdfGeneric_VirtualType(&s_generic, testAtom("CLIPGenericFlag"))->modelId == 0,
          "one without them: none, a client's POST giving them");
}

static void testCommands(void)
{
    const DdfDevice *device = 0;
    const DdfCommand *bri;
    const DdfSubDevice *sub;
    DdfCompileReport report;

    testInit();
    CHECK(DdfGeneric_AddCommandFile(&s_generic, s_bri, sizeof(s_bri) - 1, "generic/commands/bri_command.json", 0,
                                    &s_arena, s_tokens, TEST_TOKENS, &report) == DC_OK && s_generic.commandCount == 1,
          "a generic command is read by its id");
    bri = DdfGeneric_Command(&s_generic, testAtom("bri"));
    CHECK(bri && Dc_streq(bri->description, "To a brightness.") && bri->paramCount == 2 &&
          bri->params[0].name == testAtom("bri") && Dc_streq(testText(bri->params[0].datatype), "UInt8") &&
          bri->params[0].hasRange && bri->params[0].rangeMin == 1 && bri->params[0].rangeMax == 254 &&
          bri->params[0].defaultValue.kind == DDF_VALUE_NONE && bri->params[1].defaultValue.kind == DDF_VALUE_NUMBER &&
          bri->params[1].defaultValue.number == 4, "its parameters, a range, one that must be given and one with a default");
    CHECK(bri && bri->hasTargets && bri->targetCount == 2 && bri->targets[0].item == testAtom("state/bri") &&
          bri->targets[0].program && bri->targets[1].program, "its targets, each an item and its compiled expression");
    CHECK(bri && bri->hasRequires && bri->requiresCount == 1 && bri->hasSend && bri->send.fn == DDF_FN_ZCL_CMD &&
          bri->send.cluster == 0x0008 && bri->send.cmd == 0x04 && bri->send.program && !bri->payload &&
          bri->hasStateTimeout && bri->stateTimeout == 8, "what it requires, its send with its eval, its state timeout");

    CHECK(DdfGeneric_AddCommandFile(&s_generic, s_briAgain, sizeof(s_briAgain) - 1, "generic/commands/bri_command.json",
                                    0, &s_arena, s_tokens, TEST_TOKENS, &report) == DC_OK &&
          s_generic.commandCount == 1, "one of the same id takes its place, as a user's file does");
    bri = DdfGeneric_Command(&s_generic, testAtom("bri"));
    CHECK(bri && Dc_streq(bri->description, "The user's.") && bri->paramCount == 0 && bri->payload &&
          Dc_streq(bri->payload, "fe0a00") && !bri->send.program, "with its own fields: a static payload");

    CHECK(testCompile(s_commanded, &device, &report) == DC_OK && device && device->subDeviceCount == 1,
          "a DDF with commands compiles");
    sub = &device->subDevices[0];
    CHECK(sub->commandCount == 3 && sub->commands[0].name == testAtom("toggle") && sub->commands[0].hasSend &&
          !sub->commands[0].hasTargets && sub->commands[0].send.fn == DDF_FN_SCRIPTED &&
              sub->commands[0].send.name == testAtom("tuya") &&
              sub->commands[0].send.fieldCount == 3 && sub->commands[0].send.fields[0].name == testAtom("dpid") &&
              sub->commands[0].send.fields[0].number == 1 && sub->commands[0].send.fields[1].number == 1 &&
          sub->commands[0].send.program, "an entry that changes a generic command gives only what it changes");
    CHECK(report.functionsUnknown == 1, "its tuya, no function file of this generic set's, counted");
    CHECK(sub->commands[1].isDisabled && sub->commands[2].hasTargets && sub->commands[2].targetCount == 0 &&
          sub->commands[2].send.hasMf && sub->commands[2].send.mf == 0x1234 && report.unknownKeys == 0,
          "one taken away, and one of the DDF's own");

    CHECK(DdfGeneric_AddCommandFile(&s_generic, s_warn, sizeof(s_warn) - 1, "generic/commands/warn_command.json", 0,
                                    &s_arena, s_tokens, TEST_TOKENS, &report) == DC_OK &&
              DdfGeneric_Command(&s_generic, testAtom("warn"))->hasClusters &&
              DdfGeneric_Command(&s_generic, testAtom("warn"))->clusterCount == 2 &&
              DdfGeneric_Command(&s_generic, testAtom("warn"))->clusters[0] == 0x0502 &&
              DdfGeneric_Command(&s_generic, testAtom("warn"))->clusters[1] == 3,
          "the server clusters a command requires, of hex text or a number");
    CHECK(DdfGeneric_AddCommandFile(&s_generic, s_warnBad, sizeof(s_warnBad) - 1, "generic/commands/warn_command.json",
                                    0, &s_arena, s_tokens, TEST_TOKENS, &report) == DC_ERR_INVALID,
          "clusters that is no list: refused");
}

/* a switch's buttonevents: each decimal key once, in the file's order; a key of no number left
   out; buttonevents of no object skipped, as deCONZ v2 ignores them */
static void testButtonEvents(void)
{
    static const char s_switch[] =
        "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"sw\", \"status\": \"Gold\", "
        "\"subdevices\": [{\"type\": \"ZHASwitch\", \"restapi\": \"/sensors\", \"uuid\": [\"$address.ext\", \"0x01\"], "
        "\"buttonevents\": {\"2002\": {}, \"1002\": {\"action\": \"SHORT_RELEASE\", \"button\": 1}, \"x1\": {}, "
        "\"1002\": {}, \"-1\": {}, \"\": {}, \"10002\": {}}, \"items\": [{\"name\": \"state/buttonevent\"}]}, "
        "{\"type\": \"ZHASwitch\", \"restapi\": \"/sensors\", \"uuid\": [\"$address.ext\", \"0x02\"], "
        "\"buttonevents\": [1002], \"items\": [{\"name\": \"state/buttonevent\"}]}, "
        "{\"type\": \"ZHASwitch\", \"restapi\": \"/sensors\", \"uuid\": [\"$address.ext\", \"0x03\"], "
        "\"buttonevents\": {\"1001\": {}, \"4294967296\": {}, \"4294967295\": {}}, \"buttonevents\": {\"1001\": {}, "
        "\"1\": {}, \"2\": {}, \"3\": {}, \"4\": {}, \"5\": {}, \"6\": {}, \"7\": {}, \"8\": {}, \"9\": {}, \"10\": {}, "
        "\"11\": {}, \"12\": {}, \"13\": {}, \"14\": {}, \"15\": {}, \"16\": {}, \"17\": {}, \"18\": {}, \"19\": {}, "
        "\"20\": {}, \"21\": {}, \"22\": {}, \"23\": {}, \"24\": {}, \"25\": {}, \"26\": {}, \"27\": {}, \"28\": {}, "
        "\"29\": {}, \"30\": {}, \"31\": {}}, \"items\": [{\"name\": \"state/buttonevent\"}]}]}";
    const DdfDevice *device = 0;
    const DdfSubDevice *sub;
    DdfCompileReport report;

    testInit();
    CHECK(testCompile(s_switch, &device, &report) == DC_OK && device && device->subDeviceCount == 3,
          "a switch with buttonevents compiles");

    if (!device)
        return;

    sub = &device->subDevices[0];
    CHECK(sub->buttonEventCount == 3 && sub->buttonEvents[0] == 2002 && sub->buttonEvents[1] == 1002 &&
              sub->buttonEvents[2] == 10002,
          "its button events, each once, in the file's order; a key of no decimal number left out");
    CHECK(device->subDevices[1].buttonEventCount == 0,
          "buttonevents of no object: none");
    sub = &device->subDevices[2];
    CHECK(sub->buttonEventCount == DDF_BUTTON_EVENT_MAX && sub->buttonEvents[0] == 1001 &&
              sub->buttonEvents[1] == 0xffffffffu && sub->buttonEvents[2] == 1 && sub->buttonEvents[31] == 30 &&
              report.skipped == 2,
          "a second buttonevents adds to the first; a key past 32 bits left out; past DDF_BUTTON_EVENT_MAX skipped, "
          "as the list of no object is");
}

static void testPlug(void)
{
    const DdfDevice *device = 0;
    const DdfSubDevice *sub;
    const DdfItem *item;
    DdfCompileReport report;
    DdfBinding *binding;

    testInit();
    CHECK(testCompile(s_plug, &device, &report) == DC_OK && device, "a device DDF compiles");

    if (!device)
        return;

    sub = &device->subDevices[0];
    CHECK(device->subDeviceCount == 1 && Dc_streq(testText(sub->type), "Smart plug") && sub->isLight && sub->endpoint == 1 &&
          !sub->hasCluster, "its sub-device: its type resolved, on /lights, endpoint 1 from its uuid");
    CHECK(sub->itemCount == 4 && Dc_streq(device->path, "m/plug.json"), "with its four items");

    item = &sub->items[0];
    CHECK(item->isImplicit && item->access == 'R' && Dc_streq(testText(item->datatype), "String"),
          "an item that states nothing takes all from the generic item of its name");

    item = &sub->items[1];
    CHECK(item->refreshInterval == 360, "an item's own refresh interval stands");
    CHECK(item->parse.fn == DDF_FN_ZCL_ATTR && item->parse.cluster == 0x0006 && item->read.fn == DDF_FN_ZCL_ATTR,
          "and the functions it does not state are the generic item's");
    CHECK(item->write.fn == DDF_FN_ABSENT, "one neither states stays absent");

    item = &sub->items[2];
    CHECK(item->isStatic && item->defaultValue.kind == DDF_VALUE_NUMBER && item->defaultValue.number == 255 &&
          item->parse.fn == DDF_FN_NONE && item->refreshInterval == -1, "a static item keeps its value, no refresh");

    item = &sub->items[3];
    CHECK(item->parse.atCount == 2 && item->parse.at[1] == 0x050b && item->parse.hasEp && item->parse.ep == 1,
          "a function may name several attributes");
    CHECK(item->parse.eval && Dc_streq(item->parse.eval, "if (Attr.val != 65535) { Item.val = Attr.val }"),
          "its eval is kept as written");
    CHECK(report.skipped == 1 && report.unknownKeys == 0, "values, not used yet, are counted as skipped");

    binding = &device->bindings[0];
    CHECK(device->bindingCount == 2 && !binding->isGroupcast && binding->srcEp == 1 && binding->cluster == 0x0006,
          "the bindings are read");
    CHECK(binding->reportCount == 2 && binding->reports[0].max == 300 && binding->reports[1].hasChange &&
          binding->reports[1].change == 1, "a report with a change in hex is kept, leading zeros aside");
    CHECK(report.droppedReports == 2,
          "one past 16 bits, and one whose change is a JSON number, are left out, as deCONZ v2 leaves them out");
    CHECK(device->bindings[1].isGroupcast && device->bindings[1].configGroup == 0, "and a groupcast binding");
}

static void testRefusals(void)
{
    static const char *const refused[] = {
        "{\"modelid\": \"x\", \"subdevices\": []}",
        "{\"modelid\": \"x\", \"subdevices\": [{\"type\": \"t\", \"restapi\": \"/groups\", \"uuid\": [\"$a\", \"0x01\"], "
        "\"items\": [{\"name\": \"a\"}]}]}",
        "{\"modelid\": \"x\", \"subdevices\": [{\"type\": \"t\", \"restapi\": \"/sensors\", \"uuid\": [\"$a\"], "
        "\"items\": [{\"name\": \"a\"}]}]}",
        "{\"modelid\": \"x\", \"subdevices\": [{\"type\": \"t\", \"restapi\": \"/sensors\", \"uuid\": [\"$a\", \"0x01\"], "
        "\"items\": [{\"name\": \"a\", \"parse\": {\"fn\": 7}}]}]}",
        "{\"modelid\": \"x\", \"subdevices\": [{\"type\": \"t\", \"restapi\": \"/sensors\", \"uuid\": [\"$a\", \"0x01\"], "
        "\"items\": [{\"name\": \"a\", \"parse\": {\"cl\": \"0x10000\"}}]}]}",
        "{\"modelid\": \"x\", \"subdevices\": [{\"type\": \"t\", \"restapi\": \"/sensors\", \"uuid\": [\"$a\", \"0x01\"], "
        "\"items\": [{\"name\": \"a\", \"parse\": {\"eval\": \"1\", \"script\": \"a.js\"}}]}]}",
        "{\"modelid\": \"x\", \"subdevices\": [{\"type\": \"t\", \"restapi\": \"/sensors\", \"uuid\": [\"$a\", \"0x01\"], "
        "\"items\": [{\"parse\": {}}]}]}"
    };
    static const char *const why[] = {
        "a DDF without sub-devices", "a REST path that is neither /lights nor /sensors", "a uuid without an endpoint",
        "a function named by no string", "a cluster past 16 bits", "both an eval and a script", "an item without a name"
    };
    const DdfDevice *device;
    DdfCompileReport report;
    uint32_t used;
    uint32_t i;
    int isEach = 1;
    int isClean = 1;

    testInit();
    used = s_arena.used;

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
    {
        device = 0;

        if (testCompile(refused[i], &device, &report) != DC_ERR_INVALID || device || !report.refusal)
        {
            isEach = 0;
            Harness_Check(0, why[i], __FILE__, __LINE__);
        }

        if (s_arena.used != used)
            isClean = 0;
    }

    CHECK(isEach, "a malformed DDF is refused, saying why");
    CHECK(isClean, "and leaves the arena as it was");
}

static void testFixture(const char *path)
{
    static char text[64 * 1024];
    const DdfDevice *device = 0;
    DdfCompileReport report;
    uint32_t length = 0;

    CHECK(Pl_ReadFile(path, (uint8_t *)text, sizeof(text), &length) == DC_OK, "the bench plug's DDF is read");
    testInit();
    CHECK(testCompile(text, &device, &report) == DC_OK && device, "and compiles");
    CHECK(device && device->subDeviceCount == 3 && device->bindingCount == 3, "three sub-devices, three bindings");
    CHECK(device && device->subDevices[2].hasCluster && device->subDevices[2].cluster == 0x0b04,
          "the power sensor's uuid names its cluster");
    CHECK(report.droppedReports == 0 && report.unknownKeys == 0, "nothing left out, no key unknown");
}

int main(int argc, char **argv)
{
    testGeneric();
    testCommands();
    testFunctionFiles();
    testVirtualTypes();
    testPlug();
    testButtonEvents();
    testRefusals();
    CHECK(argc == 2, "the suite is given the plug's DDF");

    if (argc == 2)
        testFixture(argv[1]);

    return Harness_Finish("unit.ddf_compile");
}
