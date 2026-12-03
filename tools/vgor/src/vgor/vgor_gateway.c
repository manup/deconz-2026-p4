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
#include "pl.h"
#include "vgor_inner.h"

#define VGOR_CONNECT_MS 5000u
#define VGOR_CONTINUE_MS 2000u          /* how long a body waits for 100 Continue before it goes anyway */
#define VGOR_ANSWER_MS 30000u

typedef struct VgorConnection
{
    PlSocket socket;
    uint8_t *answer;
    uint32_t cap;
    uint32_t got;
    int isClosed;
} VgorConnection;

/* The socket ready for wants, or DC_ERR_WOULD_BLOCK once deadline has passed. */
static DcStatus vgorWait(VgorConnection *connection, uint8_t wants, uint64_t deadline)
{
    PlPoll entry;
    uint64_t now = Pl_MonotonicMs();
    uint32_t ready;

    if (now >= deadline)
        return DC_ERR_WOULD_BLOCK;

    entry.socket = &connection->socket;
    entry.wants = wants;
    entry.ready = 0;

    if (Pl_Poll(&entry, 1, (uint32_t)(deadline - now), &ready) != DC_OK)
        return DC_ERR_IO;

    if (ready == 0)
        return DC_ERR_WOULD_BLOCK;

    return DC_OK;
}

static DcStatus vgorConnect(VgorConnection *connection, const PlAddress *address)
{
    DcStatus status = Pl_TcpConnect(&connection->socket, address);

    if (status == DC_OK)
        status = vgorWait(connection, PL_POLL_WRITE, Pl_MonotonicMs() + VGOR_CONNECT_MS);

    if (status == DC_OK)
        status = Pl_TcpConnected(&connection->socket);

    if (status != DC_OK)
        return DC_ERR_IO;

    return DC_OK;
}

static DcStatus vgorSend(VgorConnection *connection, const uint8_t *data, uint32_t length, uint64_t deadline)
{
    uint32_t done = 0;
    uint32_t sent;
    DcStatus status;

    while (done < length)
    {
        status = Pl_TcpWrite(&connection->socket, data + done, length - done, &sent);

        if (status == DC_ERR_WOULD_BLOCK)
            status = vgorWait(connection, PL_POLL_WRITE, deadline);
        else if (status == DC_OK)
            done += sent;

        if (status != DC_OK)
            return status;
    }

    return DC_OK;
}

/* An answer whole, or DC_ERR_WOULD_BLOCK at deadline; what of it has come stays. */
static DcStatus vgorReceive(VgorConnection *connection, uint64_t deadline, HttpMessageAnswer *answer)
{
    uint32_t read;
    DcStatus status;

    for (;;)
    {
        status = HttpMessage_ParseAnswer(connection->answer, connection->got, connection->isClosed, answer);

        if (status != DC_ERR_WOULD_BLOCK)
            return status;

        if (connection->got == connection->cap)
            return DC_ERR_NO_SPACE;

        status = Pl_TcpRead(&connection->socket, connection->answer + connection->got,
                            connection->cap - connection->got, &read);

        if (status == DC_OK)
            connection->got += read;
        else if (status == DC_ERR_CLOSED)
            connection->isClosed = 1;
        else if (status == DC_ERR_WOULD_BLOCK)
            status = vgorWait(connection, PL_POLL_READ, deadline);

        if (status != DC_OK && status != DC_ERR_CLOSED)
            return status;
    }
}

/* An interim answer dropped from what has come, the next one at its start. */
static void vgorDropInterim(VgorConnection *connection, const HttpMessageAnswer *interim)
{
    Dc_memmove(connection->answer, connection->answer + interim->length, connection->got - interim->length);
    connection->got -= interim->length;
}

static DcStatus vgorExchange(VgorConnection *connection, const VgorExchange *exchange, HttpMessageAnswer *answer)
{
    DcStatus status = vgorSend(connection, exchange->head, exchange->headLength,
                               Pl_MonotonicMs() + VGOR_ANSWER_MS);

    if (status == DC_OK && exchange->expectsContinue)
    {
        status = vgorReceive(connection, Pl_MonotonicMs() + VGOR_CONTINUE_MS, answer);

        if (status == DC_OK && answer->status >= 200)
            return DC_OK;

        if (status == DC_OK)
            vgorDropInterim(connection, answer);
        else if (status == DC_ERR_WOULD_BLOCK)
            status = DC_OK;
    }

    if (status == DC_OK && exchange->bodyLength > 0)
        status = vgorSend(connection, exchange->body, exchange->bodyLength, Pl_MonotonicMs() + VGOR_ANSWER_MS);

    if (status == DC_ERR_CLOSED)
        status = DC_OK;

    while (status == DC_OK)
    {
        status = vgorReceive(connection, Pl_MonotonicMs() + VGOR_ANSWER_MS, answer);

        if (status != DC_OK || answer->status >= 200)
            break;

        vgorDropInterim(connection, answer);
    }

    return status;
}

DcStatus VgorGateway_Exchange(const PlAddress *address, const VgorExchange *exchange, HttpMessageAnswer *answer)
{
    VgorConnection connection;
    DcStatus status;

    Dc_memset(&connection, 0, sizeof(connection));
    connection.answer = exchange->answer;
    connection.cap = exchange->cap;
    status = vgorConnect(&connection, address);

    if (status == DC_OK)
        status = vgorExchange(&connection, exchange, answer);

    Pl_SocketClose(&connection.socket);
    return status;
}
