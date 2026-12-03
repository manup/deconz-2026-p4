/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* vgor put and get, through the run the program's main calls, against a server of the
   suite's own on the loopback that answers as p4's /graphics does. A put sends its file
   once the server says 100 Continue, and is done on 200; one the server refuses at its
   head sends no body; one to a server that never says 100 Continue sends its body after
   a wait, and is done. A get writes the file the server serves; a 404 is refused. A key
   file others may read, a file with a problem, or no --host, and nothing is sent; a port
   nothing listens on answers refused. */

#include "check.h"
#include "dc_mem.h"
#include "pl.h"
#include "pl_net.h"
#include "u_sstream_ex.h"
#include "u_threads.h"
#include "vgor.h"

#define TEST_BUFFER (128u * 1024u)
#define TEST_WAIT_MS 10000u

typedef enum TestServe
{
    TEST_CONTINUE_THEN_OK = 0,
    TEST_REFUSE_AT_HEAD,
    TEST_FILE,
    TEST_NOT_FOUND,
    TEST_OK_WITHOUT_CONTINUE
} TestServe;

static const TestServe s_script[] = {
    TEST_CONTINUE_THEN_OK, TEST_REFUSE_AT_HEAD, TEST_OK_WITHOUT_CONTINUE, TEST_FILE, TEST_NOT_FOUND
};

#define TEST_CONNECTIONS ((uint32_t)(sizeof(s_script) / sizeof(s_script[0])))

typedef struct TestServer
{
    PlSocket listener;
    U_Mutex lock;
    uint32_t served;
    char head[TEST_BUFFER];
    uint32_t headLength;
    uint8_t body[TEST_BUFFER];
    uint32_t bodyLength;
    uint8_t file[TEST_BUFFER];
    uint32_t fileLength;
} TestServer;

static TestServer s_server;

static int testWait(PlSocket *socket, uint8_t wants)
{
    PlPoll entry;
    uint32_t ready = 0;

    entry.socket = socket;
    entry.wants = wants;
    entry.ready = 0;
    return Pl_Poll(&entry, 1, TEST_WAIT_MS, &ready) == DC_OK && ready > 0;
}

static void testSend(PlSocket *socket, const char *text, uint32_t length)
{
    uint32_t done = 0;
    uint32_t sent;
    DcStatus status;

    while (done < length)
    {
        status = Pl_TcpWrite(socket, (const uint8_t *)text + done, length - done, &sent);

        if (status == DC_OK)
            done += sent;
        else if (status != DC_ERR_WOULD_BLOCK || !testWait(socket, PL_POLL_WRITE))
            return;
    }
}

/* Octets read into out until want have come, or the peer closes or keeps silent. */
static uint32_t testRead(PlSocket *socket, uint8_t *out, uint32_t have, uint32_t want, uint32_t waitMs)
{
    PlPoll entry;
    uint32_t ready;
    uint32_t got;
    DcStatus status;

    while (have < want)
    {
        entry.socket = socket;
        entry.wants = PL_POLL_READ;
        entry.ready = 0;

        if (Pl_Poll(&entry, 1, waitMs, &ready) != DC_OK || ready == 0)
            return have;

        status = Pl_TcpRead(socket, out + have, want - have, &got);

        if (status == DC_OK)
            have += got;
        else if (status != DC_ERR_WOULD_BLOCK)
            return have;
    }

    return have;
}

static uint32_t testHeadEnd(const char *head, uint32_t length)
{
    uint32_t i;

    for (i = 3; i < length; i++)
    {
        if (head[i - 3] == '\r' && head[i - 2] == '\n' && head[i - 1] == '\r' && head[i] == '\n')
            return i + 1;
    }

    return 0;
}

static uint32_t testContentLength(DcStr head)
{
    DcStr rest = head;
    DcStr line;
    uint32_t value = 0;
    uint32_t i;

    while (DcStr_Split(&rest, '\n', &line))
    {
        if (!DcStr_StartsWith(line, DC_STR("Content-Length: ")))
            continue;

        for (i = 16; i < line.length && line.text[i] >= '0' && line.text[i] <= '9'; i++)
            value = value * 10 + (uint32_t)(line.text[i] - '0');
    }

    return value;
}

static void testAnswer(PlSocket *socket, const char *status, const char *body, uint32_t bodyLength)
{
    char head[256];
    U_SStream ss;

    U_sstream_init(&ss, head, sizeof(head));
    U_sstream_put_str(&ss, "HTTP/1.1 ");
    U_sstream_put_str(&ss, status);
    U_sstream_put_str(&ss, "\r\nConnection: close\r\nContent-Length: ");
    U_sstream_put_ulonglong(&ss, bodyLength);
    U_sstream_put_str(&ss, "\r\nETag: \"2c0f\"\r\n\r\n");
    testSend(socket, head, U_sstream_pos(&ss));
    testSend(socket, body, bodyLength);
}

static void testServeOne(PlSocket *socket, TestServe serve)
{
    static const char refused[] = "[{\"error\": {\"type\": 1, \"address\": \"/graphics\", \"description\": "
                                  "\"unauthorized user\"}}]";
    static const char missing[] = "[{\"error\": {\"type\": 3, \"address\": \"/graphics/light/none\", \"description\": "
                                  "\"resource, /graphics/light/none, not available\"}}]";
    static const char done[] = "[{\"success\": {\"/graphics/plan/test\": {\"hash\": \"91ab\", \"size\": 1}}}]";
    uint32_t got = 0;
    uint32_t headEnd = 0;
    uint32_t length;

    U_thread_mutex_lock(&s_server.lock);

    while (headEnd == 0 && got < TEST_BUFFER)
    {
        length = testRead(socket, (uint8_t *)s_server.head, got, got + 1, TEST_WAIT_MS);

        if (length == got)
            break;

        got = length;
        headEnd = testHeadEnd(s_server.head, got);
    }

    s_server.headLength = headEnd;
    s_server.bodyLength = 0;
    length = testContentLength(DcStr_Make(s_server.head, headEnd));

    if (serve == TEST_CONTINUE_THEN_OK)
        testSend(socket, "HTTP/1.1 100 Continue\r\n\r\n", 25);

    if (serve == TEST_CONTINUE_THEN_OK || serve == TEST_OK_WITHOUT_CONTINUE)
        s_server.bodyLength = testRead(socket, s_server.body, 0, length, TEST_WAIT_MS);

    if (serve == TEST_REFUSE_AT_HEAD)
        testAnswer(socket, "403 Forbidden", refused, sizeof(refused) - 1);
    else if (serve == TEST_FILE)
        testAnswer(socket, "200 OK", (const char *)s_server.file, s_server.fileLength);
    else if (serve == TEST_NOT_FOUND)
        testAnswer(socket, "404 Not Found", missing, sizeof(missing) - 1);
    else
        testAnswer(socket, "200 OK", done, sizeof(done) - 1);

    s_server.served++;
    U_thread_mutex_unlock(&s_server.lock);
}

static void testServe(void *argument)
{
    PlSocket socket;
    PlAddress peer;
    uint32_t i;

    (void)argument;

    for (i = 0; i < TEST_CONNECTIONS; i++)
    {
        if (!testWait(&s_server.listener, PL_POLL_READ) || Pl_TcpAccept(&s_server.listener, &socket, &peer) != DC_OK)
            return;

        testServeOne(&socket, s_script[i]);
        Pl_SocketClose(&socket);
    }
}

/* The body the server last read, and whether its head named the key and the name. */
static int testServed(uint32_t served, const uint8_t *body, uint32_t bodyLength, const char *path)
{
    int isSame;

    U_thread_mutex_lock(&s_server.lock);
    isSame = s_server.served == served && s_server.bodyLength == bodyLength &&
             (bodyLength == 0 || Dc_memcmp(s_server.body, body, bodyLength) == 0) &&
             DcStr_Contains(DcStr_Make(s_server.head, s_server.headLength), DcStr_Bounded(path, 128));
    U_thread_mutex_unlock(&s_server.lock);
    return isSame;
}

int main(void)
{
    static uint8_t file[TEST_BUFFER];
    static uint8_t got[TEST_BUFFER];
    char host[PL_ADDRESS_TEXT_MAX];
    char closedHost[PL_ADDRESS_TEXT_MAX];
    char library[PL_PATH_MAX];
    PlAddress address;
    PlSocket closed;
    U_Thread thread;
    uint32_t fileLength = 0;
    uint32_t gotLength = 0;
    const char *put[7] = { "vgor", "put", library, "plan/test", "--host", host, "--key-file" };
    const char *putArgs[8];
    const char *getArgs[8];

    U_thread_mutex_init(&s_server.lock);
    CHECK(Pl_PathJoin(library, sizeof(library), VGOR_TREE_ROOT, "graphics/switch/dimmer.grph") == DC_OK &&
              Pl_ReadFile(library, file, sizeof(file), &fileLength) == DC_OK,
          "a library file read");
    Dc_memcpy(s_server.file, file, fileLength);
    s_server.fileLength = fileLength;
    CHECK(Pl_AddressParse("127.0.0.1", 9, 0, &address) == DC_OK && Pl_TcpListen(&s_server.listener, &address, 4) == DC_OK &&
              Pl_SocketAddress(&s_server.listener, &address) == DC_OK &&
              Pl_AddressText(&address, host, sizeof(host)) == DC_OK,
          "the suite's server listening on the loopback");
    CHECK(Pl_WriteFile("vgor_transfer_key", (const uint8_t *)"Key42\n", 6, 1) == DC_OK &&
              Pl_WriteFile("vgor_transfer_open_key", (const uint8_t *)"Key42\n", 6, 0) == DC_OK,
          "a key file of the owner's alone, and one others may read");
    CHECK(U_thread_create(&thread, testServe, 0) == 1, "the server's thread");

    Dc_memcpy(putArgs, put, sizeof(put));
    putArgs[7] = "vgor_transfer_key";
    CHECK(Vgor_Run(8, putArgs) == VGOR_EXIT_DONE, "a put done");
    CHECK(testServed(1, file, fileLength, "PUT /api/Key42/graphics/plan/test"), "its file sent after 100 Continue");
    CHECK(Vgor_Run(8, putArgs) == VGOR_EXIT_REFUSED, "a put the server refuses at its head");
    CHECK(testServed(2, file, 0, "Expect: 100-continue"), "no body sent");
    CHECK(Vgor_Run(8, putArgs) == VGOR_EXIT_DONE, "a put to a server that never says 100 Continue done");
    CHECK(testServed(3, file, fileLength, "Content-Length: "), "its file sent after a wait");

    getArgs[0] = "vgor";
    getArgs[1] = "get";
    getArgs[2] = "switch/dimmer";
    getArgs[3] = "vgor_transfer_got.grph";
    getArgs[4] = "--host";
    getArgs[5] = host;
    getArgs[6] = "--key-file";
    getArgs[7] = "vgor_transfer_key";
    CHECK(Vgor_Run(8, getArgs) == VGOR_EXIT_DONE && testServed(4, file, 0, "GET /api/Key42/graphics/switch/dimmer"),
          "a get done");
    CHECK(Pl_ReadFile("vgor_transfer_got.grph", got, sizeof(got), &gotLength) == DC_OK && gotLength == fileLength &&
              Dc_memcmp(got, file, fileLength) == 0,
          "the file it got written");
    getArgs[2] = "light/none";
    CHECK(Vgor_Run(8, getArgs) == VGOR_EXIT_REFUSED && testServed(5, file, 0, "light/none"), "a 404 refused");
    U_thread_join(&thread);

    putArgs[7] = "vgor_transfer_open_key";
    CHECK(Vgor_Run(8, putArgs) == VGOR_EXIT_WRONG, "a key file others may read: a wrong command");
    putArgs[7] = "vgor_transfer_key";
    putArgs[4] = "--key-file";
    putArgs[5] = "vgor_transfer_key";
    CHECK(Vgor_Run(6, putArgs) == VGOR_EXIT_WRONG, "no --host: a wrong command");
    CHECK(testServed(5, file, 0, ""), "none of them sent anything");

    CHECK(Pl_AddressParse("127.0.0.1", 9, 0, &address) == DC_OK && Pl_TcpListen(&closed, &address, 1) == DC_OK &&
              Pl_SocketAddress(&closed, &address) == DC_OK && Pl_AddressText(&address, closedHost, sizeof(closedHost)) == DC_OK,
          "a port taken");
    Pl_SocketClose(&closed);
    putArgs[4] = "--host";
    putArgs[5] = closedHost;
    putArgs[6] = "--key-file";
    putArgs[7] = "vgor_transfer_key";
    CHECK(Vgor_Run(8, putArgs) == VGOR_EXIT_REFUSED, "and closed again: nothing listens, refused");

    Pl_SocketClose(&s_server.listener);
    (void)Pl_FileRemove("vgor_transfer_key");
    (void)Pl_FileRemove("vgor_transfer_open_key");
    (void)Pl_FileRemove("vgor_transfer_got.grph");
    return Check_Finish("vgor.transfer");
}
