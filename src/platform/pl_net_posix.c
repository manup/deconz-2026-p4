/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* SO_NOSIGPIPE and MSG_NOSIGNAL are no POSIX names: each system shows its own only beside them */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "pl_net.h"

/* Linux and the BSDs but macOS take it per send; macOS only per socket */
#ifdef MSG_NOSIGNAL
#define PL_SEND_FLAGS MSG_NOSIGNAL
#else
#define PL_SEND_FLAGS 0
#endif

static int plFd(const PlSocket *socket)
{
    return (int)socket->handle;
}

static void plSetOpen(PlSocket *socket, int fd)
{
    socket->handle = (uint64_t)fd;
    socket->isOpen = 1;
}

static DcStatus plSockaddr(const PlAddress *address, struct sockaddr_storage *out, socklen_t *length)
{
    struct sockaddr_in *v4 = (struct sockaddr_in *)out;
    struct sockaddr_in6 *v6 = (struct sockaddr_in6 *)out;

    memset(out, 0, sizeof(*out));

    if (address->family == PL_AF_IPV4)
    {
        v4->sin_family = AF_INET;
        v4->sin_port = htons(address->port);
        memcpy(&v4->sin_addr, address->octets, 4);
        *length = (socklen_t)sizeof(*v4);
        return DC_OK;
    }

    if (address->family == PL_AF_IPV6)
    {
        v6->sin6_family = AF_INET6;
        v6->sin6_port = htons(address->port);
        memcpy(&v6->sin6_addr, address->octets, 16);
        *length = (socklen_t)sizeof(*v6);
        return DC_OK;
    }

    return DC_ERR_INVALID;
}

static DcStatus plAddress(const struct sockaddr_storage *in, PlAddress *out)
{
    const struct sockaddr_in *v4 = (const struct sockaddr_in *)in;
    const struct sockaddr_in6 *v6 = (const struct sockaddr_in6 *)in;

    memset(out, 0, sizeof(*out));

    if (in->ss_family == AF_INET)
    {
        out->family = PL_AF_IPV4;
        out->port = ntohs(v4->sin_port);
        memcpy(out->octets, &v4->sin_addr, 4);
        return DC_OK;
    }

    if (in->ss_family == AF_INET6)
    {
        out->family = PL_AF_IPV6;
        out->port = ntohs(v6->sin6_port);
        memcpy(out->octets, &v6->sin6_addr, 16);
        return DC_OK;
    }

    return DC_ERR_INVALID;
}

/* Non-blocking, closed in a child process, and never raising SIGPIPE */
static DcStatus plPrepare(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
#ifdef SO_NOSIGPIPE
    int on = 1;
#endif

    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0 || fcntl(fd, F_SETFD, FD_CLOEXEC) != 0)
        return DC_ERR_IO;

#ifdef SO_NOSIGPIPE
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)) != 0)
        return DC_ERR_IO;
#endif

    return DC_OK;
}

static int plOpen(const PlAddress *address, int type)
{
    int domain = AF_INET;
    int fd;

    if (address->family == PL_AF_IPV6)
        domain = AF_INET6;

    fd = socket(domain, type, 0);

    if (fd < 0)
        return -1;

    if (plPrepare(fd) != DC_OK)
    {
        close(fd);
        return -1;
    }

    return fd;
}

DcStatus Pl_AddressParse(const char *text, uint32_t length, uint16_t port, PlAddress *out)
{
    char copy[PL_ADDRESS_TEXT_MAX];

    memset(out, 0, sizeof(*out));

    if (length == 0 || length >= sizeof(copy))
        return DC_ERR_INVALID;

    memcpy(copy, text, length);
    copy[length] = '\0';
    out->port = port;

    if (inet_pton(AF_INET, copy, out->octets) == 1)
    {
        out->family = PL_AF_IPV4;
        return DC_OK;
    }

    if (inet_pton(AF_INET6, copy, out->octets) == 1)
    {
        out->family = PL_AF_IPV6;
        return DC_OK;
    }

    memset(out, 0, sizeof(*out));
    return DC_ERR_INVALID;
}

DcStatus Pl_AddressText(const PlAddress *address, char *out, uint32_t cap)
{
    char host[INET6_ADDRSTRLEN];
    char port[8];
    uint32_t hostLength;
    uint32_t portLength = 0;
    uint32_t at = 0;
    uint32_t need;
    uint32_t value = address->port;
    int i;

    if (cap > 0)
        out[0] = '\0';

    if (address->family == PL_AF_IPV4)
    {
        if (!inet_ntop(AF_INET, address->octets, host, sizeof(host)))
            return DC_ERR_INVALID;
    }
    else if (address->family == PL_AF_IPV6)
    {
        if (!inet_ntop(AF_INET6, address->octets, host, sizeof(host)))
            return DC_ERR_INVALID;
    }
    else
    {
        return DC_ERR_INVALID;
    }

    do
    {
        port[portLength] = (char)('0' + value % 10);
        portLength++;
        value /= 10;
    } while (value != 0);

    hostLength = (uint32_t)strlen(host);
    need = hostLength + 1 + portLength + 1;

    if (address->family == PL_AF_IPV6)
        need += 2;

    if (need > cap)
        return DC_ERR_NO_SPACE;

    if (address->family == PL_AF_IPV6)
    {
        out[at] = '[';
        at++;
    }

    memcpy(out + at, host, hostLength);
    at += hostLength;

    if (address->family == PL_AF_IPV6)
    {
        out[at] = ']';
        at++;
    }

    out[at] = ':';
    at++;

    for (i = (int)portLength - 1; i >= 0; i--)
    {
        out[at] = port[i];
        at++;
    }

    out[at] = '\0';
    return DC_OK;
}

DcStatus Pl_TcpListen(PlSocket *out, const PlAddress *address, uint32_t backlog)
{
    struct sockaddr_storage addr;
    socklen_t length;
    int on = 1;
    int fd;

    out->isOpen = 0;

    if (plSockaddr(address, &addr, &length) != DC_OK || backlog == 0)
        return DC_ERR_INVALID;

    fd = plOpen(address, SOCK_STREAM);

    if (fd < 0)
        return DC_ERR_IO;

    /* a restart binds again at once, past the old connections' TIME_WAIT; an IPv6
       listener takes IPv6 alone, so one for IPv4 can have the same port beside it */
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) != 0 ||
        (address->family == PL_AF_IPV6 && setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &on, sizeof(on)) != 0) ||
        bind(fd, (struct sockaddr *)&addr, length) != 0 || listen(fd, (int)backlog) != 0)
    {
        close(fd);
        return DC_ERR_IO;
    }

    plSetOpen(out, fd);
    return DC_OK;
}

DcStatus Pl_TcpAccept(PlSocket *listener, PlSocket *out, PlAddress *peer)
{
    struct sockaddr_storage addr;
    socklen_t length = (socklen_t)sizeof(addr);
    int fd;

    out->isOpen = 0;

    if (!listener->isOpen)
        return DC_ERR_STATE;

    for (;;)
    {
        fd = accept(plFd(listener), (struct sockaddr *)&addr, &length);

        if (fd >= 0 || errno != EINTR)
            break;
    }

    if (fd < 0)
    {
        /* one that gave up before it was taken is no failure of the listener */
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED)
            return DC_ERR_WOULD_BLOCK;

        return DC_ERR_IO;
    }

    if (plPrepare(fd) != DC_OK)
    {
        close(fd);
        return DC_ERR_IO;
    }

    plSetOpen(out, fd);

    if (peer && plAddress(&addr, peer) != DC_OK)
        memset(peer, 0, sizeof(*peer));

    return DC_OK;
}

DcStatus Pl_TcpConnect(PlSocket *out, const PlAddress *address)
{
    struct sockaddr_storage addr;
    socklen_t length;
    int fd;
    int rc;

    out->isOpen = 0;

    if (plSockaddr(address, &addr, &length) != DC_OK)
        return DC_ERR_INVALID;

    fd = plOpen(address, SOCK_STREAM);

    if (fd < 0)
        return DC_ERR_IO;

    for (;;)
    {
        rc = connect(fd, (struct sockaddr *)&addr, length);

        if (rc == 0 || errno != EINTR)
            break;
    }

    /* an interrupted connect goes on, as one in progress does */
    if (rc != 0 && errno != EINPROGRESS && errno != EINTR)
    {
        close(fd);
        return DC_ERR_IO;
    }

    plSetOpen(out, fd);
    return DC_OK;
}

DcStatus Pl_TcpConnected(PlSocket *socket)
{
    struct pollfd entry;
    int error = 0;
    socklen_t length = (socklen_t)sizeof(error);

    if (!socket->isOpen)
        return DC_ERR_STATE;

    entry.fd = plFd(socket);
    entry.events = POLLOUT;
    entry.revents = 0;

    if (poll(&entry, 1, 0) == 0)
        return DC_ERR_WOULD_BLOCK;

    if (getsockopt(plFd(socket), SOL_SOCKET, SO_ERROR, &error, &length) != 0 || error != 0)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus Pl_SocketAddress(const PlSocket *socket, PlAddress *out)
{
    struct sockaddr_storage addr;
    socklen_t length = (socklen_t)sizeof(addr);

    if (!socket->isOpen)
        return DC_ERR_STATE;

    if (getsockname(plFd(socket), (struct sockaddr *)&addr, &length) != 0)
        return DC_ERR_IO;

    return plAddress(&addr, out);
}

DcStatus Pl_TcpRead(PlSocket *socket, uint8_t *out, uint32_t cap, uint32_t *got)
{
    ssize_t n;

    *got = 0;

    if (!socket->isOpen)
        return DC_ERR_STATE;

    if (cap == 0)
        return DC_ERR_INVALID;

    for (;;)
    {
        n = recv(plFd(socket), out, cap, 0);

        if (n >= 0 || errno != EINTR)
            break;
    }

    if (n > 0)
    {
        *got = (uint32_t)n;
        return DC_OK;
    }

    if (n == 0)
        return DC_ERR_CLOSED;

    if (errno == EAGAIN || errno == EWOULDBLOCK)
        return DC_ERR_WOULD_BLOCK;

    if (errno == ECONNRESET || errno == ENOTCONN || errno == ETIMEDOUT || errno == EPIPE)
        return DC_ERR_CLOSED;

    return DC_ERR_IO;
}

DcStatus Pl_TcpWrite(PlSocket *socket, const uint8_t *data, uint32_t length, uint32_t *sent)
{
    ssize_t n;

    *sent = 0;

    if (!socket->isOpen)
        return DC_ERR_STATE;

    if (length == 0)
        return DC_ERR_INVALID;

    for (;;)
    {
        n = send(plFd(socket), data, length, PL_SEND_FLAGS);

        if (n >= 0 || errno != EINTR)
            break;
    }

    if (n > 0)
    {
        *sent = (uint32_t)n;
        return DC_OK;
    }

    if (n == 0 || errno == EAGAIN || errno == EWOULDBLOCK)
        return DC_ERR_WOULD_BLOCK;

    if (errno == EPIPE || errno == ECONNRESET || errno == ENOTCONN || errno == ETIMEDOUT)
        return DC_ERR_CLOSED;

    return DC_ERR_IO;
}

void Pl_SocketClose(PlSocket *socket)
{
    if (!socket->isOpen)
        return;

    close(plFd(socket));
    socket->isOpen = 0;
    socket->handle = 0;
}

DcStatus Pl_Poll(PlPoll *entries, uint32_t count, uint32_t timeoutMs, uint32_t *readyCount)
{
    struct pollfd fds[PL_POLL_MAX];
    uint32_t index[PL_POLL_MAX];
    uint32_t used = 0;
    uint32_t i;
    int timeout = (int)timeoutMs;
    int rc;

    *readyCount = 0;

    if (count > PL_POLL_MAX)
        return DC_ERR_INVALID;

    if (timeoutMs > 0x7fffffffu)
        timeout = 0x7fffffff;

    for (i = 0; i < count; i++)
    {
        entries[i].ready = 0;

        if (!entries[i].socket || !entries[i].socket->isOpen)
            continue;

        fds[used].fd = plFd(entries[i].socket);
        fds[used].events = 0;
        fds[used].revents = 0;

        if (entries[i].wants & PL_POLL_READ)
            fds[used].events |= POLLIN;

        if (entries[i].wants & PL_POLL_WRITE)
            fds[used].events |= POLLOUT;

        index[used] = i;
        used++;
    }

    rc = poll(fds, (nfds_t)used, timeout);

    if (rc < 0 && errno == EINTR)
        return DC_OK;

    if (rc < 0)
        return DC_ERR_IO;

    for (i = 0; i < used; i++)
    {
        PlPoll *entry = &entries[index[i]];

        if (fds[i].revents & POLLIN)
            entry->ready |= PL_POLL_READ;

        if (fds[i].revents & POLLOUT)
            entry->ready |= PL_POLL_WRITE;

        if (fds[i].revents & (POLLERR | POLLHUP | POLLNVAL))
            entry->ready |= PL_POLL_ERROR;

        if (entry->ready)
            (*readyCount)++;
    }

    return DC_OK;
}

DcStatus Pl_UdpOpen(PlSocket *out, const PlAddress *address, const PlAddress *group)
{
    struct sockaddr_storage addr;
    struct ip_mreq membership;
    socklen_t length;
    unsigned char loop = 0;
    int on = 1;
    int fd;

    out->isOpen = 0;

    if (plSockaddr(address, &addr, &length) != DC_OK || (group && group->family != PL_AF_IPV4))
        return DC_ERR_INVALID;

    fd = plOpen(address, SOCK_DGRAM);

    if (fd < 0)
        return DC_ERR_IO;

    memset(&membership, 0, sizeof(membership));

    if (group)
    {
        memcpy(&membership.imr_multiaddr.s_addr, group->octets, 4);
        membership.imr_interface.s_addr = htonl(INADDR_ANY);
    }

    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) != 0 ||
#ifdef SO_REUSEPORT
        setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &on, sizeof(on)) != 0 ||
#endif
        bind(fd, (struct sockaddr *)&addr, length) != 0 ||
        (group && (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &membership, sizeof(membership)) != 0 ||
                   setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop)) != 0)))
    {
        close(fd);
        return DC_ERR_IO;
    }

    plSetOpen(out, fd);
    return DC_OK;
}

DcStatus Pl_UdpSend(PlSocket *socket, const PlAddress *to, const uint8_t *data, uint32_t length)
{
    struct sockaddr_storage addr;
    socklen_t addrLength;
    ssize_t sent;

    if (!socket->isOpen || plSockaddr(to, &addr, &addrLength) != DC_OK)
        return DC_ERR_INVALID;

    sent = sendto(plFd(socket), data, length, PL_SEND_FLAGS, (struct sockaddr *)&addr, addrLength);

    if (sent == (ssize_t)length)
        return DC_OK;

    if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        return DC_ERR_WOULD_BLOCK;

    return DC_ERR_IO;
}

DcStatus Pl_UdpReceive(PlSocket *socket, uint8_t *out, uint32_t cap, uint32_t *got, PlAddress *from)
{
    struct sockaddr_storage addr;
    socklen_t addrLength = sizeof(addr);
    ssize_t received;

    *got = 0;

    if (!socket->isOpen)
        return DC_ERR_INVALID;

    received = recvfrom(plFd(socket), out, cap, 0, (struct sockaddr *)&addr, &addrLength);

    if (received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        return DC_ERR_WOULD_BLOCK;

    if (received < 0 || plAddress(&addr, from) != DC_OK)
        return DC_ERR_IO;

    *got = (uint32_t)received;
    return DC_OK;
}

/* the length of an IPv4 netmask's run of ones */
static uint8_t plPrefix(const struct sockaddr *mask)
{
    uint32_t bits;
    uint8_t prefix = 0;

    if (!mask || mask->sa_family != AF_INET)
        return 0;

    bits = ntohl(((const struct sockaddr_in *)(const void *)mask)->sin_addr.s_addr);

    while (prefix < 32 && (bits & (0x80000000u >> prefix)) != 0)
        prefix++;

    return prefix;
}

uint32_t Pl_NetInterfaces(PlInterface *out, uint32_t max)
{
    struct ifaddrs *list = 0;
    struct ifaddrs *entry;
    struct sockaddr_storage addr;
    uint32_t count = 0;

    if (getifaddrs(&list) != 0)
        return 0;

    for (entry = list; entry && count < max; entry = entry->ifa_next)
    {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET || (entry->ifa_flags & IFF_UP) == 0)
            continue;

        memset(&addr, 0, sizeof(addr));
        memcpy(&addr, entry->ifa_addr, sizeof(struct sockaddr_in));

        if (plAddress(&addr, &out[count].address) != DC_OK)
            continue;

        out[count].prefix = plPrefix(entry->ifa_netmask);
        out[count].isLoopback = (entry->ifa_flags & IFF_LOOPBACK) != 0;
        count++;
    }

    freeifaddrs(list);
    return count;
}
