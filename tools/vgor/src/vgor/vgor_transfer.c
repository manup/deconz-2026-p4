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
#include "jsjson.h"
#include "pl.h"
#include "pl_net.h"
#include "u_sstream_ex.h"
#include "vgor.h"
#include "vgor_inner.h"

#define VGOR_NAME_MAX 64
#define VGOR_KEY_MAX 40
#define VGOR_HOST_MAX 256
#define VGOR_HEAD_MAX 1024
#define VGOR_PATH_MAX (VGOR_NAME_MAX + VGOR_KEY_MAX + 32)

/* A gateway: the address it was found at and the host the Host header names. */
typedef struct VgorGateway
{
    PlAddress address;
    DcStr host;
    char key[VGOR_KEY_MAX + 1];
    uint32_t keyLength;
} VgorGateway;

static void vgorSay2(const char *a, const char *b)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, a);
    U_sstream_put_str(&line.ss, b);
    VgorSay_End(&line);
}

static int vgorIsNameOctet(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

/* A library's name: two parts of a-z, 0-9 and -, joined by one /, 64 octets at most. */
static int vgorIsName(const char *name)
{
    DcStr text = DcStr_Bounded(name, VGOR_NAME_MAX + 1);
    uint32_t slashes = 0;
    uint32_t i;

    if (text.length == 0 || text.length > VGOR_NAME_MAX || text.text[0] == '/' || text.text[text.length - 1] == '/')
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] == '/' && (slashes > 0 || text.text[i - 1] == '/'))
            return 0;

        if (text.text[i] == '/')
            slashes++;
        else if (!vgorIsNameOctet(text.text[i]))
            return 0;
    }

    return slashes == 1;
}

static int vgorIsKeyOctet(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

/* The key from its file, which its owner alone may read; never said. */
static int vgorReadKey(const char *path, VgorGateway *gateway)
{
    uint8_t octets[VGOR_KEY_MAX + 8];
    uint32_t length;
    DcStr key;
    uint32_t i;
    int isPrivate;

    if (Pl_FileIsPrivate(path, &isPrivate) != DC_OK)
    {
        vgorSay2(path, ": cannot be read");
        return 0;
    }

    if (!isPrivate)
    {
        vgorSay2(path, ": may be read by others; a key's file must be its owner's alone, mode 600");
        return 0;
    }

    if (Pl_ReadFile(path, octets, sizeof(octets), &length) != DC_OK)
    {
        vgorSay2(path, ": holds no key of 1 to 40 letters and digits");
        return 0;
    }

    key = DcStr_Trimmed(DcStr_Make((const char *)octets, length));

    for (i = 0; i < key.length && vgorIsKeyOctet(key.text[i]); i++)
        continue;

    if (key.length == 0 || key.length > VGOR_KEY_MAX || i != key.length)
    {
        vgorSay2(path, ": holds no key of 1 to 40 letters and digits");
        return 0;
    }

    Dc_memcpy(gateway->key, key.text, key.length);
    gateway->keyLength = key.length;
    return 1;
}

/* "host:port" or "[v6]:port": the host's address, found by its name. */
static int vgorFindGateway(const char *host, VgorGateway *gateway)
{
    DcStr text = DcStr_Bounded(host, VGOR_HOST_MAX);
    DcStr name;
    uint32_t colon = text.length;
    uint32_t port = 0;
    uint32_t i;

    while (colon > 0 && text.text[colon - 1] != ':')
        colon--;

    for (i = colon; i < text.length && text.text[i] >= '0' && text.text[i] <= '9' && port <= 65535; i++)
        port = port * 10 + (uint32_t)(text.text[i] - '0');

    if (colon < 2 || i != text.length || i == colon || port == 0 || port > 65535)
    {
        vgorSay2(host, ": no host:port");
        return 0;
    }

    name = DcStr_Make(text.text, colon - 1);

    if (name.length > 2 && name.text[0] == '[' && name.text[name.length - 1] == ']')
        name = DcStr_Make(name.text + 1, name.length - 2);

    if (Pl_AddressResolve(name.text, name.length, (uint16_t)port, &gateway->address) != DC_OK)
    {
        vgorSay2(host, ": no address for its name");
        return 0;
    }

    gateway->host = text;
    return 1;
}

/* A command's gateway from its options: its host found, its key read. */
static int vgorGateway(const VgorArgs *args, const char *usage, VgorGateway *gateway)
{
    if (!args->host || !args->keyFile)
    {
        VgorSay_Text(usage);
        return 0;
    }

    return vgorFindGateway(args->host, gateway) && vgorReadKey(args->keyFile, gateway);
}

static DcStatus vgorPath(const VgorGateway *gateway, const char *name, char *out, uint32_t cap, DcStr *path)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/api/");
    U_sstream_put_strn(&ss, gateway->key, gateway->keyLength);
    U_sstream_put_str(&ss, "/graphics/");
    U_sstream_put_str(&ss, name);

    if (ss.status != U_SSTREAM_OK)
        return DC_ERR_NO_SPACE;

    *path = DcStr_Make(out, U_sstream_pos(&ss));
    return DC_OK;
}

/* Why the gateway refused: its error's description, when its body gives one, its status. */
static void vgorSayRefused(const char *what, const HttpMessageAnswer *answer)
{
    Arena *arena = VgorRun_Arena();
    JsJson json;
    VgorLine line;
    DcStr description = DcStr_Make(0, 0);
    uint32_t error;

    if (JsJson_Parse(&json, answer->body, arena) == DC_OK)
    {
        error = JsJson_Member(&json, JsJson_First(&json, JsJson_Root(&json)), "error");

        if (JsJson_String(&json, JsJson_Member(&json, error, "description"), arena, &description) != DC_OK)
            description = DcStr_Make(0, 0);
    }

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, what);
    U_sstream_put_str(&line.ss, ": the gateway answered ");
    U_sstream_put_ulonglong(&line.ss, answer->status);

    if (description.length > 0)
    {
        U_sstream_put_str(&line.ss, ", ");
        U_sstream_put_strn(&line.ss, description.text, description.length);
    }
    else if (answer->reason.length > 0)
    {
        U_sstream_put_char(&line.ss, ' ');
        U_sstream_put_strn(&line.ss, answer->reason.text, answer->reason.length);
    }

    VgorSay_End(&line);
}

static void vgorSayUnreached(const VgorGateway *gateway, DcStatus status)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_strn(&line.ss, gateway->host.text, gateway->host.length);

    if (status == DC_ERR_IO || status == DC_ERR_CLOSED)
        U_sstream_put_str(&line.ss, ": cannot be reached, or closed the connection");
    else if (status == DC_ERR_WOULD_BLOCK)
        U_sstream_put_str(&line.ss, ": no answer in time");
    else
        U_sstream_put_str(&line.ss, ": an answer that is no HTTP/1.1 vgor reads");

    VgorSay_End(&line);
}

/* One request to the gateway and its answer: VGOR_EXIT_DONE for a 2xx, else said why. */
static int vgorRequest(const VgorGateway *gateway, const char *what, HttpMessageRequest *request,
                       const uint8_t *body, HttpMessageAnswer *answer)
{
    uint8_t head[VGOR_HEAD_MAX];
    VgorExchange exchange;
    DcStatus status;

    request->host = gateway->host;
    exchange.body = body;
    exchange.bodyLength = request->contentLength;
    exchange.expectsContinue = request->expectsContinue;
    exchange.answer = VgorRun_Out();
    exchange.cap = GRPH_TEXT_MAX;
    exchange.head = head;

    if (HttpMessage_WriteRequest(request, (char *)head, sizeof(head), &exchange.headLength) != DC_OK)
    {
        vgorSay2(what, ": no request vgor can write");
        return VGOR_EXIT_WRONG;
    }

    status = VgorGateway_Exchange(&gateway->address, &exchange, answer);

    if (status != DC_OK)
    {
        vgorSayUnreached(gateway, status);
        return VGOR_EXIT_REFUSED;
    }

    if (answer->status < 200 || answer->status > 299)
    {
        vgorSayRefused(what, answer);
        return VGOR_EXIT_REFUSED;
    }

    return VGOR_EXIT_DONE;
}

int VgorTransfer_Put(int argc, const char *const *argv)
{
    static const char usage[] = "usage: vgor put <file> <name> --host <host:port> --key-file <path>";
    char pathText[VGOR_PATH_MAX];
    HttpMessageRequest request;
    HttpMessageAnswer answer;
    VgorGateway gateway;
    VgorArgs args;
    const uint8_t *octets;
    uint32_t length;
    int result;

    if (!VgorArgs_Parse(argc, argv, &args) || args.positionalCount != 2)
    {
        VgorSay_Text(usage);
        return VGOR_EXIT_WRONG;
    }

    if (!vgorIsName(args.positional[1]))
    {
        vgorSay2(args.positional[1], ": no name of <kind>/<name>, a-z, 0-9 and -, 64 octets at most");
        return VGOR_EXIT_WRONG;
    }

    Dc_memset(&gateway, 0, sizeof(gateway));

    if (!vgorGateway(&args, usage, &gateway))
        return VGOR_EXIT_WRONG;

    result = VgorCheck_File(args.positional[0]);

    if (result != VGOR_EXIT_DONE)
        return result;

    if (VgorFile_Read(args.positional[0], &octets, &length) != DC_OK ||
        vgorPath(&gateway, args.positional[1], pathText, sizeof(pathText), &request.path) != DC_OK)
        return VGOR_EXIT_WRONG;

    request.method = "PUT";
    request.hasBody = 1;
    request.contentLength = length;
    request.expectsContinue = 1;
    result = vgorRequest(&gateway, args.positional[1], &request, octets, &answer);

    if (result == VGOR_EXIT_DONE)
        vgorSay2(args.positional[1], ": put, as the gateway serves it from now on");

    return result;
}

int VgorTransfer_Get(int argc, const char *const *argv)
{
    static const char usage[] = "usage: vgor get <name> <file> --host <host:port> --key-file <path>";
    char pathText[VGOR_PATH_MAX];
    HttpMessageRequest request;
    HttpMessageAnswer answer;
    VgorGateway gateway;
    VgorArgs args;
    int result;

    if (!VgorArgs_Parse(argc, argv, &args) || args.positionalCount != 2)
    {
        VgorSay_Text(usage);
        return VGOR_EXIT_WRONG;
    }

    if (!vgorIsName(args.positional[0]))
    {
        vgorSay2(args.positional[0], ": no name of <kind>/<name>, a-z, 0-9 and -, 64 octets at most");
        return VGOR_EXIT_WRONG;
    }

    Dc_memset(&gateway, 0, sizeof(gateway));

    if (!vgorGateway(&args, usage, &gateway) ||
        vgorPath(&gateway, args.positional[0], pathText, sizeof(pathText), &request.path) != DC_OK)
        return VGOR_EXIT_WRONG;

    request.method = "GET";
    request.hasBody = 0;
    request.contentLength = 0;
    request.expectsContinue = 0;
    result = vgorRequest(&gateway, args.positional[0], &request, 0, &answer);

    if (result != VGOR_EXIT_DONE)
        return result;

    if (VgorFile_Write(args.positional[1], (const uint8_t *)answer.body.text, answer.body.length) != DC_OK)
        return VGOR_EXIT_WRONG;

    vgorSay2(args.positional[0], ": got");
    return VGOR_EXIT_DONE;
}
