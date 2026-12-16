/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/tls: OpenSSL 3 or 4 opened at run time; a self-signed certificate made as deCONZ v2
   makes one, its key private; a server and a client run back to back in memory, no socket:
   the handshake, text both ways, a write larger than a record, the close; and what the
   client refuses: a certificate it was not told to trust, one for another host, a record
   changed on the way; scrypt at RFC 7914's vector. The suite is given a directory of its
   own for the files. */

#include <string.h>
#include <sys/stat.h>
#include "harness.h"
#include "pl.h"
#include "tls.h"
#include "openssl_load.h"

#define TEST_ROUNDS 64
#define TEST_BITS 2048                  /* deCONZ v2 makes 4096; the suite's own need not take that long */

typedef struct TestPaths
{
    char cert[PL_PATH_MAX];
    char key[PL_PATH_MAX];
    char otherCert[PL_PATH_MAX];
    char otherKey[PL_PATH_MAX];
} TestPaths;

static TestPaths s_paths;

static void testCarry(TlsSession *from, TlsSession *to, uint32_t chunk)
{
    static uint8_t buffer[4096];
    uint32_t got;

    if (chunk > sizeof(buffer))
        chunk = sizeof(buffer);

    while (Tls_TakeOutgoing(from, buffer, chunk, &got) == DC_OK)
        Tls_PutReceived(to, buffer, got);
}

static uint32_t s_outgoingAtClientDone;    /* what the client had to send as its handshake first answered DC_OK */

/* Both handshakes driven until both are done or one fails: DC_OK only when both are done. */
static DcStatus testHandshake(TlsSession *client, TlsSession *server)
{
    DcStatus clientStatus = DC_ERR_WOULD_BLOCK;
    DcStatus serverStatus = DC_ERR_WOULD_BLOCK;
    uint32_t i;

    s_outgoingAtClientDone = 0;

    for (i = 0; i < TEST_ROUNDS; i++)
    {
        int wasDone = client->isEstablished;

        clientStatus = Tls_Handshake(client);

        if (clientStatus == DC_OK && !wasDone)
            s_outgoingAtClientDone = Tls_Outgoing(client);

        testCarry(client, server, 1000);
        serverStatus = Tls_Handshake(server);
        testCarry(server, client, 1000);

        if ((clientStatus == DC_OK && serverStatus == DC_OK) || clientStatus == DC_ERR_IO || serverStatus == DC_ERR_IO)
            break;
    }

    if (clientStatus == DC_OK && serverStatus != DC_OK)
        return serverStatus;

    return clientStatus;
}

static int testIsPrivate(const char *path)
{
    struct stat info;

    return stat(path, &info) == 0 && (info.st_mode & 0777) == 0600;
}

/* The OpenSSL found, or the one named: ssl, crypto and the name it must give, all or none */
static void testInit(const char *ssl, const char *crypto, const char *name)
{
    CHECK(Openssl_InitFrom("/nonexistent/libssl", "/nonexistent/libcrypto") == DC_ERR_UNSUPPORTED,
          "a library that is not there is refused");
    CHECK(strcmp(Openssl_Version(), "none") == 0, "and nothing is loaded");

    if (ssl)
    {
        CHECK(Openssl_InitFrom(ssl, crypto) == DC_OK, "the OpenSSL named is opened");
        CHECK(strncmp(Openssl_Version(), name, strlen(name)) == 0, "and names itself as the one asked for");
    }
    else
    {
        CHECK(Openssl_Init() == DC_OK, "an OpenSSL 4 or 3 is found and opened");
        CHECK(strncmp(Openssl_Version(), "OpenSSL 4.", 10) == 0 || strncmp(Openssl_Version(), "OpenSSL 3.", 10) == 0,
              "and names itself");
    }

    CHECK(Openssl_Init() == DC_OK, "opening it again changes nothing");
    CHECK(Openssl_InitFrom("/nonexistent/libssl", "/nonexistent/libcrypto") == DC_OK, "nor does naming another");
}

static void testMake(const char *dir)
{
    char text[TLS_ERROR_TEXT_MAX];
    char stale[PL_PATH_MAX];
    char longName[255];

    CHECK(Pl_MakeDirs(dir) == DC_OK && Pl_PathJoin(s_paths.cert, PL_PATH_MAX, dir, "cert.pem") == DC_OK &&
          Pl_PathJoin(s_paths.key, PL_PATH_MAX, dir, "key.pem") == DC_OK &&
          Pl_PathJoin(s_paths.otherCert, PL_PATH_MAX, dir, "other-cert.pem") == DC_OK &&
          Pl_PathJoin(s_paths.otherKey, PL_PATH_MAX, dir, "other-key.pem") == DC_OK, "the suite's directory");
    CHECK(Tls_MakeSelfSigned(s_paths.cert, s_paths.key, "localhost", TEST_BITS, 365 * 42) == DC_OK,
          "a self-signed certificate for localhost, valid 42 years as deCONZ v2's");
    CHECK(testIsPrivate(s_paths.key), "its key readable by the user alone");
    CHECK(Pl_PathJoin(stale, PL_PATH_MAX, dir, "key.pem.new") == DC_OK &&
          Pl_WriteFile(stale, (const uint8_t *)"x", 1, 0) == DC_OK && Pl_WriteFile(stale, (const uint8_t *)"x", 1, 0) == DC_OK,
          "a file the next write of the key goes through, left readable by all");
    CHECK(Tls_MakeSelfSigned(s_paths.cert, s_paths.key, "localhost", TEST_BITS, 365 * 42) == DC_OK &&
          testIsPrivate(s_paths.key), "made again over it, the key is still the user's alone");
    CHECK(Tls_MakeSelfSigned(s_paths.otherCert, s_paths.otherKey, "localhost", TEST_BITS, 30) == DC_OK,
          "and a second, unrelated one");
    CHECK(Tls_MakeSelfSigned(s_paths.otherCert, s_paths.otherKey, "localhost", 1024, 30) == DC_ERR_INVALID,
          "a key shorter than 2048 bits is not made");
    CHECK(Tls_MakeSelfSigned(s_paths.otherCert, s_paths.otherKey, "localhost,IP:192.0.2.1", TEST_BITS, 30) ==
                  DC_ERR_INVALID &&
              Tls_MakeSelfSigned(s_paths.otherCert, s_paths.otherKey, "", TEST_BITS, 30) == DC_ERR_INVALID,
          "a name that is not a host name is not made: it would be a second subjectAltName, or none");
    memset(longName, 'a', sizeof(longName) - 1);
    longName[sizeof(longName) - 1] = '\0';
    CHECK(Tls_MakeSelfSigned(s_paths.otherCert, s_paths.otherKey, longName, TEST_BITS, 30) == DC_ERR_INVALID,
          "nor one longer than 253 octets");
    Tls_LastError(text);
    CHECK(text[0] == '\0', "no failure is left behind");
}

static void testContexts(void)
{
    TlsContext context;
    TlsSession session;

    CHECK(Tls_ServerContext(&context, "/nonexistent/cert.pem", s_paths.key) == DC_ERR_NOT_FOUND && !context.ctx,
          "a server without its certificate's file: not found");
    CHECK(Tls_ServerContext(&context, s_paths.cert, s_paths.otherKey) == DC_ERR_INVALID && !context.ctx,
          "a key that is not the certificate's: refused");
    CHECK(Tls_ServerContext(&context, s_paths.key, s_paths.key) == DC_ERR_INVALID, "a key read as a certificate: refused");
    CHECK(Tls_ClientContext(&context, s_paths.key) == DC_ERR_INVALID, "a client trusting a file of no certificate: refused");
    CHECK(Tls_ServerContext(&context, s_paths.cert, s_paths.key) == DC_OK, "a certificate and its own key");
    CHECK(Tls_ClientSession(&context, "localhost", &session) == DC_ERR_INVALID && !session.isOpen,
          "a server's context opens no client session");
    Tls_ContextClose(&context);
}

static void testSession(void)
{
    static uint8_t large[100000];
    static uint8_t received[100000];
    static const uint8_t request[] = "GET /api HTTP/1.1\r\n\r\n";
    TlsContext server;
    TlsContext client;
    TlsSession serverSide;
    TlsSession clientSide;
    uint32_t total = 0;
    uint32_t got;
    uint32_t i;
    DcStatus status = DC_OK;

    CHECK(Tls_ServerContext(&server, s_paths.cert, s_paths.key) == DC_OK &&
          Tls_ClientContext(&client, s_paths.cert) == DC_OK, "a server, and a client that trusts its certificate");
    CHECK(Tls_ServerSession(&server, &serverSide) == DC_OK && Tls_ClientSession(&client, "localhost", &clientSide) == DC_OK,
          "a session of each");
    CHECK(Tls_Write(&clientSide, request, 4) == DC_ERR_STATE, "nothing is written before the handshake");
    CHECK(Tls_Handshake(&serverSide) == DC_ERR_WOULD_BLOCK && Tls_Outgoing(&serverSide) == 0,
          "the server waits for the client's hello, with nothing to send");
    CHECK(testHandshake(&clientSide, &serverSide) == DC_OK && clientSide.isEstablished && serverSide.isEstablished,
          "the handshake ends on both sides, in memory");
    CHECK(s_outgoingAtClientDone > 0,
          "the client's handshake answered done with its Finished still to send: what is outgoing goes after every call");

    CHECK(Tls_Read(&serverSide, received, sizeof(received), &got) == DC_ERR_WOULD_BLOCK && got == 0,
          "a read with nothing sent does not wait");
    CHECK(Tls_Write(&clientSide, request, sizeof(request) - 1) == DC_OK && Tls_Outgoing(&clientSide) > sizeof(request),
          "the client writes, encrypted for the server");
    testCarry(&clientSide, &serverSide, 7);
    CHECK(Tls_Read(&serverSide, received, sizeof(received), &got) == DC_OK && got == sizeof(request) - 1 &&
          memcmp(received, request, got) == 0, "the server reads it whole, though it came in pieces of 7");

    for (i = 0; i < sizeof(large); i++)
        large[i] = (uint8_t)(i * 7u);

    CHECK(Tls_Write(&serverSide, large, sizeof(large)) == DC_OK, "the server writes 100000 octets, past a record");
    testCarry(&serverSide, &clientSide, 4096);

    while (total < sizeof(large) && status == DC_OK)
    {
        status = Tls_Read(&clientSide, received + total, sizeof(received) - total, &got);
        total += got;
    }

    CHECK(total == sizeof(large) && memcmp(received, large, sizeof(large)) == 0, "the client reads them all, in order");

    CHECK(Tls_Shutdown(&clientSide) == DC_OK && Tls_Outgoing(&clientSide) > 0, "the client closes: a close_notify");
    testCarry(&clientSide, &serverSide, 4096);
    CHECK(Tls_Read(&serverSide, received, sizeof(received), &got) == DC_ERR_CLOSED, "which the server reads as closed");

    Tls_SessionClose(&serverSide);
    Tls_SessionClose(&clientSide);
    CHECK(!serverSide.isOpen && Tls_Read(&serverSide, received, 1, &got) == DC_ERR_STATE, "a closed session is no session");
    Tls_ContextClose(&server);
    Tls_ContextClose(&client);
}

/* A client that does not trust the server's certificate, or reaches another host by it, ends the handshake. */
static void testRefusals(void)
{
    static uint8_t buffer[256];
    static const uint8_t text[] = "hello";
    char error[TLS_ERROR_TEXT_MAX];
    TlsContext server;
    TlsContext stranger;
    TlsContext client;
    TlsSession serverSide;
    TlsSession clientSide;
    uint32_t got;

    CHECK(Tls_ServerContext(&server, s_paths.cert, s_paths.key) == DC_OK &&
          Tls_ClientContext(&stranger, s_paths.otherCert) == DC_OK && Tls_ClientContext(&client, s_paths.cert) == DC_OK,
          "a server, a client trusting another certificate, and one trusting its own");

    Tls_ServerSession(&server, &serverSide);
    Tls_ClientSession(&stranger, "localhost", &clientSide);
    CHECK(testHandshake(&clientSide, &serverSide) == DC_ERR_IO && !clientSide.isEstablished,
          "the client trusting another certificate ends the handshake");
    Tls_SessionError(&clientSide, error);
    CHECK(strstr(error, "certificate verify failed") != 0, "and keeps why, though the server's side ran after it");
    Tls_SessionClose(&serverSide);
    Tls_SessionClose(&clientSide);

    Tls_ServerSession(&server, &serverSide);
    Tls_ClientSession(&client, "bridge.example.org", &clientSide);
    CHECK(testHandshake(&clientSide, &serverSide) == DC_ERR_IO, "nor does a client to another host take it");
    Tls_SessionError(&clientSide, error);
    CHECK(strstr(error, "certificate verify failed") != 0, "its name not the certificate's");
    Tls_SessionClose(&serverSide);
    Tls_SessionClose(&clientSide);

    Tls_ServerSession(&server, &serverSide);
    Tls_ClientSession(&client, "localhost", &clientSide);
    CHECK(testHandshake(&clientSide, &serverSide) == DC_OK, "the client trusting it, to localhost, connects");
    Tls_Write(&clientSide, text, sizeof(text));
    got = 0;
    CHECK(Tls_TakeOutgoing(&clientSide, buffer, sizeof(buffer), &got) == DC_OK && got > 10, "a record on its way");

    if (got > 0)
        buffer[got - 1] ^= 0x01;

    Tls_PutReceived(&serverSide, buffer, got);
    CHECK(Tls_Read(&serverSide, buffer, sizeof(buffer), &got) == DC_ERR_IO, "one octet of it changed, the server refuses it");
    Tls_SessionError(&serverSide, error);
    CHECK(error[0] != '\0', "and keeps why");
    Tls_SessionClose(&serverSide);
    Tls_SessionClose(&clientSide);

    Tls_ContextClose(&server);
    Tls_ContextClose(&stranger);
    Tls_ContextClose(&client);
}

/* RFC 7914's vector of the parameters deCONZ v2 hashes an alarm code with */
static void testScrypt(void)
{
    static const uint8_t expected[64] = {
        0xfd, 0xba, 0xbe, 0x1c, 0x9d, 0x34, 0x72, 0x00, 0x78, 0x56, 0xe7, 0x19, 0x0d, 0x01, 0xe9, 0xfe,
        0x7c, 0x6a, 0xd7, 0xcb, 0xc8, 0x23, 0x78, 0x30, 0xe7, 0x73, 0x76, 0x63, 0x4b, 0x37, 0x31, 0x62,
        0x2e, 0xaf, 0x30, 0xd9, 0x2e, 0x22, 0xa3, 0x88, 0x6f, 0xf1, 0x09, 0x27, 0x9d, 0x98, 0x30, 0xda,
        0xc7, 0x27, 0xaf, 0xb9, 0x4a, 0x83, 0xee, 0x6d, 0x83, 0x60, 0xcb, 0xdf, 0xa2, 0xcc, 0x06, 0x40,
    };
    uint8_t out[64];

    CHECK(Tls_Scrypt(DC_STR("password"), DC_STR("NaCl"), 1024, 8, 16, out, sizeof(out)) == DC_OK &&
              memcmp(out, expected, sizeof(out)) == 0,
          "scrypt of N 1024, r 8, p 16: RFC 7914's vector");
    CHECK(Tls_Scrypt(DC_STR("password"), DC_STR("NaCl"), 1000, 8, 16, out, sizeof(out)) == DC_ERR_INVALID,
          "an N no power of two refused");
}

int main(int argc, char **argv)
{
    /* a directory of its own; then, optionally, a libssl, its libcrypto and the name it gives */
    CHECK(argc == 2 || argc == 5, "the suite is given a directory of its own");

    if (argc != 2 && argc != 5)
        return Harness_Finish("unit.tls");

    if (argc == 5)
        testInit(argv[2], argv[3], argv[4]);
    else
        testInit(0, 0, 0);

    testMake(argv[1]);
    testContexts();
    testSession();
    testRefusals();
    testScrypt();
    return Harness_Finish("unit.tls");
}
