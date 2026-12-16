/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/api_write/api_write_resourcelink: /resourcelinks' writes as deCONZ v2 answers them, the
   model's links behind the sink: a POST's required keys first, then each key in its name's order,
   every fault listed; a body of no object one of no key; a PUT of an unknown link before its body,
   its successes as the link keeps the values; a link too long and a full list refused; a schedule's
   command making one, its owner the key of its address. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "api_write.h"

static Model s_model;
static ModelSink s_modelSink;
static ApiWrite s_write;
static char s_body[MODEL_RESOURCELINK_TEXT_MAX * 2];

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static uint16_t testMake(void *context, const ModelResourceLinkInput *input, DcStr owner,
                         ModelResourceLinkRefusal *refusal)
{
    (void)context;
    return ModelResourceLinks_Make(&s_model.resourceLinks, input, owner, refusal);
}

static ModelResourceLinkRefusal testSet(void *context, uint16_t id, const ModelResourceLinkInput *input)
{
    (void)context;
    return ModelResourceLinks_Set(&s_model.resourceLinks, id, input);
}

static int testDelete(void *context, uint16_t id)
{
    (void)context;
    return ModelResourceLinks_Delete(&s_model.resourceLinks, id);
}

static const ApiWriteSink s_sink = { .makeResourceLink = testMake, .setResourceLink = testSet,
                                     .deleteResourceLink = testDelete };
static const ApiWriteInputs s_in = { .state = { .model = &s_model }, .sink = &s_sink };

static int testWrite(HttpMethod method, const char *path, const char *body)
{
    ApiPath parsed;
    ApiRoute route;

    (void)ApiPath_Parse(DcStr_Bounded(path, 128), &parsed);
    ApiRoute_Of(&parsed, method, &route);
    return ApiWrite_Call(&s_write, &s_in, &route, method, parsed.key, DcStr_Bounded(body, sizeof(s_body)));
}

/* the answer at index: an error of type at address, its description text; or a success of type 0 */
static int testAnswer(uint32_t index, uint32_t type, const char *address, const char *text)
{
    const ApiWriteAnswer *answer = &s_write.answers[index];

    return index < s_write.answerCount && answer->type == type && Dc_streq(answer->address, address) &&
           DcStr_EqualText(ApiWrite_AnswerValue(answer), text);
}

static int testTextIs(uint16_t id, const char *text)
{
    const ModelResourceLink *link = ModelResourceLinks_Find(&s_model.resourceLinks, id);

    return link && DcStr_EqualText(ModelResourceLinks_Text(&s_model.resourceLinks, link), text);
}

static void testPost(void)
{
    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks",
                    "{\"name\": \"opt_x\", \"classid\": 3001.0, \"type\": \"Other\", "
                    "\"links\": [ \"/groups/1\" , \"/sensors/2\" ]}") &&
              s_write.status == 200 && s_write.answerCount == 1 &&
              testTextIs(1, "{\"classid\":3001,\"description\":\"\",\"links\":[\"/groups/1\",\"/sensors/2\"],"
                            "\"name\":\"opt_x\",\"owner\":\"KEY\",\"recycle\":false,\"type\":\"Link\"}"),
          "POST: made at id 1, classid as deCONZ v2 writes a double, links without spaces, its type Link, its "
          "owner the path's key");

    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", "{\"name\":") && s_write.status == 400 &&
              s_write.answerCount == 1 && testAnswer(0, 2, "/resourcelinks", "body contains invalid JSON"),
          "a body that does not parse: invalid JSON at /resourcelinks");
    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", "") && testAnswer(0, 2, "/resourcelinks",
                                                                                   "body contains invalid JSON"),
          "no body: invalid JSON");
    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", "[1]") && s_write.status == 400 &&
              s_write.answerCount == 3 &&
              testAnswer(0, 5, "/resourcelinks/name", "invalid/missing parameters in body") &&
              testAnswer(1, 5, "/resourcelinks/classid", "invalid/missing parameters in body") &&
              testAnswer(2, 5, "/resourcelinks/links", "invalid/missing parameters in body"),
          "a body of no object, as deCONZ v2's toMap takes it: each required key missing, in its order");
    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks",
                    "{\"name\": 5, \"classid\": \"x\", \"links\": {}, \"recycle\": 1, \"type\": 3, \"foo\": 1, "
                    "\"description\": null}") &&
              s_write.status == 400 && s_write.answerCount == 7 &&
              testAnswer(0, 7, "/resourcelinks/classid", "invalid value, x, for parameter, classid") &&
              testAnswer(1, 7, "/resourcelinks/description", "invalid value, , for parameter, description") &&
              testAnswer(2, 6, "/resourcelinks/foo", "parameter, foo, not available") &&
              testAnswer(3, 7, "/resourcelinks/links", "invalid value, , for parameter, links") &&
              testAnswer(4, 7, "/resourcelinks/name", "invalid value, 5, for parameter, name") &&
              testAnswer(5, 7, "/resourcelinks/recycle", "invalid value, 1, for parameter, recycle") &&
              testAnswer(6, 7, "/resourcelinks/type", "invalid value, 3, for parameter, type") &&
              !ModelResourceLinks_Find(&s_model.resourceLinks, 2),
          "every fault listed in the keys' order: an unknown key 6, a wrong kind 7 with its text; nothing made");
}

static void testPut(void)
{
    CHECK(testWrite(HTTP_METHOD_PUT, "/api/KEY/resourcelinks/1", "{\"name\": \"n\", \"classid\": 2.50, "
                                                                 "\"links\": [\"/rules/1\"]}") &&
              s_write.status == 200 && s_write.answerCount == 3 &&
              testAnswer(0, 0, "/resourcelinks/1/classid", "2.5") &&
              testAnswer(1, 0, "/resourcelinks/1/links", "[\"/rules/1\"]") &&
              testAnswer(2, 0, "/resourcelinks/1/name", "\"n\"") &&
              testTextIs(1, "{\"classid\":2.5,\"description\":\"\",\"links\":[\"/rules/1\"],\"name\":\"n\","
                            "\"owner\":\"KEY\",\"recycle\":false,\"type\":\"Link\"}"),
          "PUT: each key's success in their order, its value as the link keeps it");
    CHECK(testWrite(HTTP_METHOD_PATCH, "/api/KEY/resourcelinks/1", "{\"type\": \"x\"}") && s_write.status == 400 &&
              testAnswer(0, 6, "/resourcelinks/type", "parameter, type, not available"),
          "PATCH as PUT; type not available to a PUT");
    CHECK(testWrite(HTTP_METHOD_PUT, "/api/KEY/resourcelinks/1", "5") && s_write.status == 200 &&
              s_write.answerCount == 0,
          "a body of no key: no answer, deCONZ v2's []");
    CHECK(!testWrite(HTTP_METHOD_PUT, "/api/KEY/resourcelinks/9", "{\"name\":"),
          "an unknown link: not available, before its body is read");
    CHECK(testWrite(HTTP_METHOD_DELETE, "/api/KEY/resourcelinks/1", "") &&
              testAnswer(0, 0, "", "\"/resourcelinks/1 deleted.\"") &&
              !testWrite(HTTP_METHOD_DELETE, "/api/KEY/resourcelinks/1", ""),
          "DELETE: deCONZ v2's success of a text; again, not available");
}

static const char *testLinks(uint32_t count)
{
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, s_body, sizeof(s_body));
    U_sstream_put_str(&ss, "{\"name\": \"n\", \"classid\": 1, \"links\": [");

    for (i = 0; i < count; i++)
        U_sstream_put_str(&ss, "\"/lights/1\",");

    U_sstream_put_str(&ss, "\"/x\"]}");
    return s_body;
}

/* a body of a list of count ones: a token each in few octets */
static const char *testOnes(uint32_t count)
{
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, s_body, sizeof(s_body));
    U_sstream_put_str(&ss, "{\"name\": \"n\", \"classid\": 1, \"links\": [");

    for (i = 0; i < count; i++)
        U_sstream_put_str(&ss, "1,");

    U_sstream_put_str(&ss, "1]}");
    return s_body;
}

static void testRefused(void)
{
    uint32_t before;
    uint32_t i;

    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", testLinks(300)) && s_write.status == 200,
          "a link of 300 addresses, as homebridge-deconz keeps one: made");
    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", testLinks(400)) && s_write.status == 400 &&
              testAnswer(0, 7, "/resourcelinks", "resource link too long"),
          "one past a link's length: refused 7");
    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", testOnes(MODEL_RESOURCELINK_TOKENS)) &&
              testAnswer(0, 7, "/resourcelinks", "resource link too long"),
          "one past the tokens a link's longest takes: refused the same");

    CHECK(testWrite(HTTP_METHOD_PUT, "/api/KEY/resourcelinks/2", testLinks(330)) && s_write.status == 200,
          "set to a link near its length");
    before = ModelResourceLinks_Text(&s_model.resourceLinks, ModelResourceLinks_Find(&s_model.resourceLinks, 2)).length;
    CHECK(testWrite(HTTP_METHOD_PUT, "/api/KEY/resourcelinks/2",
                    "{\"name\": \"a name long enough to take the whole link past its length\"}") &&
              s_write.status == 400 && testAnswer(0, 7, "/resourcelinks/2", "resource link too long") &&
              ModelResourceLinks_Text(&s_model.resourceLinks, ModelResourceLinks_Find(&s_model.resourceLinks, 2)).length ==
                  before,
          "a PUT that makes the whole link too long, not its links: refused 7 at the link, the link as it was");

    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", "{\"name\": \"n\", \"classid\": 1, \"links\": []}") &&
              s_write.status == 200,
          "a short link made");

    /* the pool's room taken by links near their length, so the next one finds none */
    for (i = 0; i < MODEL_RESOURCELINKS_MAX; i++)
    {
        (void)testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", testLinks(320));

        if (s_write.status != 200)
            break;
    }

    CHECK(i < MODEL_RESOURCELINKS_MAX && s_write.status == 400 &&
              testAnswer(0, 11, "/resourcelinks", "too many items in list"),
          "the pool full before the count: too many items in list (11)");
    CHECK(testWrite(HTTP_METHOD_PUT, "/api/KEY/resourcelinks/3", testLinks(320)) && s_write.status == 400 &&
              testAnswer(0, 11, "/resourcelinks/3", "too many items in list"),
          "a PUT growing the short link past the pool's room: 11 at the link");

    Model_Init(&s_model, &s_modelSink, Harness_Atoms());

    for (i = 0; i < MODEL_RESOURCELINKS_MAX; i++)
        (void)testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", "{\"name\": \"n\", \"classid\": 1, \"links\": []}");

    CHECK(testWrite(HTTP_METHOD_POST, "/api/KEY/resourcelinks", "{\"name\": \"n\", \"classid\": 1, \"links\": []}") &&
              s_write.status == 400 && testAnswer(0, 11, "/resourcelinks", "too many items in list"),
          "every entry taken: too many items in list (11)");
}

static void testScheduled(void)
{
    Model_Init(&s_model, &s_modelSink, Harness_Atoms());
    CHECK(ApiWrite_Action(&s_write, &s_in, DC_STR("/api/OWNER/resourcelinks"), DC_STR("POST"),
                          DC_STR("{\"name\": \"s\", \"classid\": 1, \"links\": []}")) &&
              testTextIs(1, "{\"classid\":1,\"description\":\"\",\"links\":[],\"name\":\"s\",\"owner\":\"OWNER\","
                            "\"recycle\":false,\"type\":\"Link\"}"),
          "a schedule's command: a link made, its owner the key of the command's address");
    CHECK(ApiWrite_Action(&s_write, &s_in, DC_STR("/resourcelinks"), DC_STR("POST"),
                          DC_STR("{\"name\": \"s\", \"classid\": 1, \"links\": []}")) &&
              testTextIs(2, "{\"classid\":1,\"description\":\"\",\"links\":[],\"name\":\"s\",\"owner\":\"\","
                            "\"recycle\":false,\"type\":\"Link\"}"),
          "one of no key: its owner empty");
}

int main(void)
{
    s_modelSink.event = testNoEvent;
    s_modelSink.context = 0;
    Model_Init(&s_model, &s_modelSink, Harness_Atoms());
    testPost();
    testPut();
    testRefused();
    testScheduled();
    return Harness_Finish("unit.api_write_resourcelink");
}
