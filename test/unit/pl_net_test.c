/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/platform/pl_net: numeric addresses read and written; on the loopback only, at a port
   the system picks, a listener, a connect and an accept, reads and writes that never wait,
   a full send buffer, the peer's close as a status and never a signal, a refused connect,
   and one poll over several sockets with its timeout. One thread. */

#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "pl.h"
#include "pl_net.h"

#define TEST_WAIT_MS 2000

static void testAddresses(void)
{
    PlAddress address;
    char text[PL_ADDRESS_TEXT_MAX];

    CHECK(Pl_AddressParse("127.0.0.1", 9, 80, &address) == DC_OK && address.family == PL_AF_IPV4 &&
          address.octets[0] == 127 && address.octets[3] == 1 && address.port == 80, "an IPv4 address and its port");
    CHECK(Pl_AddressText(&address, text, sizeof(text)) == DC_OK && strcmp(text, "127.0.0.1:80") == 0,
          "written back with its port");
    CHECK(Pl_AddressParse("::1", 3, 443, &address) == DC_OK && address.family == PL_AF_IPV6 && address.octets[15] == 1,
          "an IPv6 address");
    CHECK(Pl_AddressText(&address, text, sizeof(text)) == DC_OK && strcmp(text, "[::1]:443") == 0,
          "written in brackets, then its port");
    CHECK(Pl_AddressText(&address, text, 9) == DC_ERR_NO_SPACE && text[0] == '\0',
          "one octet short of its terminator: refused whole");
    CHECK(Pl_AddressParse("127.0.0.1x", 9, 0, &address) == DC_OK, "only length octets are read");
    CHECK(Pl_AddressParse("256.0.0.1", 9, 0, &address) == DC_ERR_INVALID && address.family == 0,
          "an octet out of range is no address");
    CHECK(Pl_AddressParse("localhost", 9, 0, &address) == DC_ERR_INVALID, "nor is a name: no name server is asked");
    CHECK(Pl_AddressParse("", 0, 0, &address) == DC_ERR_INVALID, "nor nothing");

    CHECK(Pl_AddressResolve("127.0.0.1", 9, 80, &address) == DC_OK && address.family == PL_AF_IPV4 &&
              address.port == 80,
          "a numeric address resolved as it is");
    CHECK(Pl_AddressResolve("localhost", 9, 3700, &address) == DC_OK && address.port == 3700 &&
              ((address.family == PL_AF_IPV4 && address.octets[0] == 127) ||
               (address.family == PL_AF_IPV6 && address.octets[15] == 1)),
          "localhost resolved by the system to the loopback");
    CHECK(Pl_AddressResolve("no-such-host.invalid", 20, 80, &address) == DC_ERR_NOT_FOUND && address.family == 0,
          "a name of the reserved .invalid has none");
    CHECK(Pl_AddressResolve("", 0, 80, &address) == DC_ERR_INVALID, "no name, no address");
}

/* Polls entry alone until it has one of flags, or TEST_WAIT_MS pass. */
static int testWaitFor(PlSocket *socket, uint8_t wants)
{
    PlPoll entry;
    uint32_t ready;
    uint64_t endMs = Pl_MonotonicMs() + TEST_WAIT_MS;

    entry.socket = socket;
    entry.wants = wants;

    while (Pl_MonotonicMs() < endMs)
    {
        if (Pl_Poll(&entry, 1, 50, &ready) != DC_OK)
            return 0;

        if (entry.ready & (wants | PL_POLL_ERROR))
            return 1;
    }

    return 0;
}

/* A listener at host, port 0; a client connected to it and the accepted end. */
static int testPair(const char *host, PlSocket *listener, PlSocket *client, PlSocket *server, PlAddress *peer)
{
    PlAddress address;
    PlAddress bound;

    if (Pl_AddressParse(host, (uint32_t)strlen(host), 0, &address) != DC_OK ||
        Pl_TcpListen(listener, &address, 4) != DC_OK || Pl_SocketAddress(listener, &bound) != DC_OK || bound.port == 0)
        return 0;

    if (Pl_TcpConnect(client, &bound) != DC_OK || !testWaitFor(listener, PL_POLL_READ) ||
        Pl_TcpAccept(listener, server, peer) != DC_OK || !testWaitFor(client, PL_POLL_WRITE))
        return 0;

    return Pl_TcpConnected(client) == DC_OK;
}

static void testConnection(const char *host, uint8_t family)
{
    static const uint8_t hello[] = "hello";
    PlSocket listener;
    PlSocket client;
    PlSocket server;
    PlSocket none;
    PlAddress peer;
    PlAddress local;
    uint8_t buffer[64];
    uint32_t n;

    CHECK(testPair(host, &listener, &client, &server, &peer), "a listener at a port the system picks, connected to and accepted");
    CHECK(peer.family == family && Pl_SocketAddress(&client, &local) == DC_OK && local.port == peer.port,
          "the accepted end knows its peer's address: the client's own");
    CHECK(Pl_TcpAccept(&listener, &none, &peer) == DC_ERR_WOULD_BLOCK && !none.isOpen,
          "a second accept with nothing waiting does not wait");
    CHECK(Pl_TcpRead(&server, buffer, sizeof(buffer), &n) == DC_ERR_WOULD_BLOCK && n == 0,
          "nor does a read with nothing to read");

    CHECK(Pl_TcpWrite(&client, hello, 5, &n) == DC_OK && n == 5, "the client writes");
    CHECK(testWaitFor(&server, PL_POLL_READ) && Pl_TcpRead(&server, buffer, sizeof(buffer), &n) == DC_OK && n == 5 &&
          memcmp(buffer, hello, 5) == 0, "the server reads it");

    Pl_SocketClose(&client);
    CHECK(testWaitFor(&server, PL_POLL_READ) && Pl_TcpRead(&server, buffer, sizeof(buffer), &n) == DC_ERR_CLOSED,
          "the client's close reaches the server as closed");
    Pl_SocketClose(&server);
    Pl_SocketClose(&listener);
    CHECK(!server.isOpen && Pl_TcpRead(&server, buffer, sizeof(buffer), &n) == DC_ERR_STATE,
          "a closed socket is no socket to read");
}

/* The send buffer fills: a write then takes nothing, and the peer's close afterwards is a status. */
static void testFullAndClosed(void)
{
    static uint8_t block[16384];
    PlSocket listener;
    PlSocket client;
    PlSocket server;
    PlAddress peer;
    DcStatus status = DC_OK;
    uint32_t total = 0;
    uint32_t n;
    uint32_t i;

    CHECK(testPair("127.0.0.1", &listener, &client, &server, &peer), "a connection");

    for (i = 0; i < 4096 && status == DC_OK; i++)
    {
        status = Pl_TcpWrite(&client, block, sizeof(block), &n);
        total += n;
    }

    CHECK(status == DC_ERR_WOULD_BLOCK && total > 0, "writing to a peer that reads nothing fills the buffers: then no wait, nothing taken");

    Pl_SocketClose(&server);

    for (i = 0; i < 4096 && status != DC_ERR_CLOSED; i++)
    {
        if (testWaitFor(&client, PL_POLL_WRITE))
            status = Pl_TcpWrite(&client, block, sizeof(block), &n);
    }

    CHECK(status == DC_ERR_CLOSED, "the peer gone, a write says closed");
    /* the first after a reset is ECONNRESET; the next, EPIPE, is the one that raises SIGPIPE unguarded */
    CHECK(Pl_TcpWrite(&client, block, sizeof(block), &n) == DC_ERR_CLOSED && Pl_TcpWrite(&client, block, 1, &n) == DC_ERR_CLOSED,
          "and so do the writes after it, and no SIGPIPE ends the process");
    Pl_SocketClose(&client);
    Pl_SocketClose(&listener);
}

static void testRefused(void)
{
    PlSocket listener;
    PlSocket client;
    PlAddress address;
    PlAddress bound;

    Pl_AddressParse("127.0.0.1", 9, 0, &address);
    CHECK(Pl_TcpListen(&listener, &address, 1) == DC_OK && Pl_SocketAddress(&listener, &bound) == DC_OK,
          "a port the system picks");
    Pl_SocketClose(&listener);

    CHECK(Pl_TcpConnect(&client, &bound) == DC_OK && testWaitFor(&client, PL_POLL_WRITE) &&
          Pl_TcpConnected(&client) == DC_ERR_IO, "a connect to it, nobody listening now, ends refused");
    Pl_SocketClose(&client);

    CHECK(Pl_TcpListen(&listener, &address, 0) == DC_ERR_INVALID && !listener.isOpen, "a backlog of 0 is refused");
    address.family = 0;
    CHECK(Pl_TcpConnect(&client, &address) == DC_ERR_INVALID && !client.isOpen, "and an address of no family");
}

/* An IPv6 listener takes IPv6 only, so IPv4 can listen on the same port beside it. */
static void testBothFamilies(void)
{
    PlSocket six;
    PlSocket four;
    PlAddress address;
    PlAddress bound;

    Pl_AddressParse("::", 2, 0, &address);
    CHECK(Pl_TcpListen(&six, &address, 4) == DC_OK && Pl_SocketAddress(&six, &bound) == DC_OK, "every IPv6 address");
    Pl_AddressParse("0.0.0.0", 7, bound.port, &address);
    CHECK(Pl_TcpListen(&four, &address, 4) == DC_OK, "and every IPv4 address on the same port");
    Pl_SocketClose(&four);
    Pl_SocketClose(&six);
}

static void testPoll(void)
{
    static const uint8_t one[] = { 1 };
    PlSocket listener;
    PlSocket client;
    PlSocket server;
    PlSocket closed;
    PlAddress peer;
    PlPoll entries[3];
    uint32_t ready;
    uint64_t startMs;
    uint32_t n;

    CHECK(testPair("127.0.0.1", &listener, &client, &server, &peer), "a connection");
    entries[0].socket = &listener;
    entries[0].wants = PL_POLL_READ;
    entries[1].socket = &server;
    entries[1].wants = PL_POLL_READ;
    closed.isOpen = 0;
    entries[2].socket = &closed;
    entries[2].wants = PL_POLL_READ;

    startMs = Pl_MonotonicMs();
    CHECK(Pl_Poll(entries, 3, 30, &ready) == DC_OK && ready == 0 && Pl_MonotonicMs() - startMs >= 25,
          "with nothing ready, a poll waits out its timeout");
    CHECK(Pl_Poll(entries, 3, 0, &ready) == DC_OK && ready == 0, "and with 0 only looks");

    Pl_TcpWrite(&client, one, 1, &n);
    startMs = Pl_MonotonicMs();
    CHECK(Pl_Poll(entries, 3, TEST_WAIT_MS, &ready) == DC_OK && ready == 1 && entries[1].ready == PL_POLL_READ &&
          entries[0].ready == 0 && entries[2].ready == 0, "a frame for one socket of three wakes it alone");
    CHECK(Pl_MonotonicMs() - startMs < TEST_WAIT_MS, "before the timeout");
    CHECK(Pl_Poll(entries, PL_POLL_MAX + 1, 0, &ready) == DC_ERR_INVALID, "more entries than it holds are refused");

    Pl_SocketClose(&client);
    Pl_SocketClose(&server);
    Pl_SocketClose(&listener);
}

/* a datagram between two sockets on the loopback, each at a port the system picks; a second
   socket on the first one's port beside it, as SSDP listeners share 1900 */
static void testUdp(void)
{
    static const uint8_t datagram[] = "M-SEARCH * HTTP/1.1\r\n\r\n";
    PlAddress address;
    PlAddress bound;
    PlAddress from;
    PlSocket first;
    PlSocket second;
    PlSocket beside;
    PlPoll poll;
    uint8_t got[64];
    uint32_t length = 0;
    uint32_t ready = 0;

    Pl_AddressParse("127.0.0.1", 9, 0, &address);
    CHECK(Pl_UdpOpen(&first, &address) == DC_OK && Pl_UdpOpen(&second, &address) == DC_OK &&
              Pl_SocketAddress(&first, &bound) == DC_OK && bound.port != 0,
          "two UDP sockets at ports the system picks");
    CHECK(Pl_UdpReceive(&first, got, sizeof(got), &length, &from) == DC_ERR_WOULD_BLOCK, "none waiting: would block");
    CHECK(Pl_UdpSend(&second, &bound, datagram, sizeof(datagram) - 1) == DC_OK, "a datagram sent whole");
    poll.socket = &first;
    poll.wants = PL_POLL_READ;
    CHECK(Pl_Poll(&poll, 1, 1000, &ready) == DC_OK && ready == 1 && (poll.ready & PL_POLL_READ),
          "the receiver readable in Pl_Poll");
    CHECK(Pl_UdpReceive(&first, got, sizeof(got), &length, &from) == DC_OK && length == sizeof(datagram) - 1 &&
              memcmp(got, datagram, length) == 0 && from.family == PL_AF_IPV4 && from.port != 0,
          "received whole, with its sender's address");
    CHECK(Pl_UdpOpen(&beside, &bound) == DC_OK, "another socket bound to the same port beside it");
    Pl_SocketClose(&beside);
    Pl_SocketClose(&second);
    Pl_SocketClose(&first);
}

/* SSDP's group joined, where the host has a route to it; the loopback's own source the
   loopback */
static void testMulticast(void)
{
    PlAddress any;
    PlAddress group;
    PlAddress source;
    PlAddress loopback;
    PlAddress ipv6;
    PlSocket socket;

    Pl_AddressParse("0.0.0.0", 7, 0, &any);
    Pl_AddressParse("239.255.255.250", 15, 1900, &group);
    Pl_AddressParse("127.0.0.1", 9, 1900, &loopback);
    Pl_AddressParse("ff02::c", 7, 1900, &ipv6);
    CHECK(Pl_UdpSource(&loopback, &source) == DC_OK && source.family == PL_AF_IPV4 && source.octets[0] == 127,
          "the address the system sends to the loopback from: the loopback's");
    CHECK(Pl_UdpOpen(&socket, &any) == DC_OK && Pl_UdpJoin(&socket, &ipv6) == DC_ERR_INVALID,
          "a socket at every address; an IPv6 group refused");

    /* a host with no route to the group, as a builder's sandbox, cannot join: told, not failed */
    if (Pl_UdpSource(&group, &source) != DC_OK)
        fprintf(stderr, "pl_net: no route to 239.255.255.250, its join left untried\n");
    else
        CHECK(Pl_UdpJoin(&socket, &group) == DC_OK, "joined to SSDP's group by the routed interface");

    Pl_SocketClose(&socket);
    CHECK(Pl_UdpJoin(&socket, &group) == DC_ERR_INVALID, "a closed socket joins nothing");
}

/* the host's interfaces: the loopback's among them, 127.0.0.1 of eight bits */
static void testInterfaces(void)
{
    PlInterface interfaces[16];
    uint32_t count = Pl_NetInterfaces(interfaces, 16);
    int hasLoopback = 0;
    uint32_t i;

    for (i = 0; i < count; i++)
        hasLoopback |= interfaces[i].isLoopback && interfaces[i].address.octets[0] == 127 && interfaces[i].prefix == 8;

    CHECK(count > 0 && hasLoopback, "the interfaces that are up, the loopback's 127.0.0.1/8 among them");
}

int main(void)
{
    testAddresses();
    testConnection("127.0.0.1", PL_AF_IPV4);
    testConnection("::1", PL_AF_IPV6);
    testFullAndClosed();
    testRefused();
    testBothFamilies();
    testPoll();
    testUdp();
    testMulticast();
    testInterfaces();
    return Harness_Finish("pl_net");
}
