/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef TLS_H
#define TLS_H

/* TLS behind one interface, so the backend can be switched; and scrypt, the one key
   derivation asked of the same backend, for an alarm system's code. A session holds no
   socket: the caller moves octets between it and its socket with Tls_PutReceived and
   Tls_TakeOutgoing, so nothing here waits. After every call, whatever it answered, the
   caller sends what Tls_Outgoing reports: a handshake that answers DC_OK may have just
   written its last message (TLS 1.3's client Finished, a server's session tickets).
   Contexts are made and sessions opened from one thread at a time; a session is used by
   one thread. OpenSSL allocates for itself. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

#define TLS_PEM_MAX (64 * 1024)         /* a certificate, a key or the certificates to trust, read whole */
#define TLS_ERROR_TEXT_MAX 160

/* A server's certificate and key, or a client's certificates to trust: the backend's. */
typedef struct TlsContext
{
    void *ctx;
    int isServer;
} TlsContext;

typedef struct TlsSession
{
    void *ssl;
    void *received;                     /* what came from the peer, not read by the backend yet */
    void *outgoing;                     /* what the backend wrote, to go to the peer */
    int isOpen;
    int isEstablished;
    uint64_t error;                     /* the backend's code for the failure that ended it; 0: none */
} TlsSession;

/* The backend loaded, once, before the threads start: DC_ERR_UNSUPPORTED when no OpenSSL 4
   or 3 is found, or this platform loads no library. Again after DC_OK, DC_OK. */
DcStatus Tls_Init(void);
/* The same from these two files alone, a libssl and its libcrypto: one a bundle carries,
   or the one a suite names. DC_ERR_UNSUPPORTED too for an OpenSSL other than 3 or 4. */
DcStatus Tls_InitFrom(const char *sslPath, const char *cryptoPath);
/* The backend's name and version, "OpenSSL 4.1.0 23 Oct 2026", or "none". */
const char *Tls_BackendName(void);
/* The last failure the backend reported on this thread outside a session, as its text,
   for a log; "" for none. */
void Tls_LastError(char out[TLS_ERROR_TEXT_MAX]);
/* The failure that ended session's handshake or read, kept with it, as its text; "" for none. */
void Tls_SessionError(const TlsSession *session, char out[TLS_ERROR_TEXT_MAX]);

/* A self-signed certificate and its key: RSA of bits, valid from now for days, its subject
   and issuer CN=commonName, its subjectAltName commonName too; the key written readable by
   the user alone. commonName is a host name, of letters, digits, dots and hyphens, else
   DC_ERR_INVALID. Its serial is random, so two made in the same second do not collide in
   a browser, as serials of the time would. Both files replaced whole, or neither written. */
DcStatus Tls_MakeSelfSigned(const char *certPath, const char *keyPath, const char *commonName, uint32_t bits,
                            uint32_t days);

/* A server's context from its PEM certificate and key: DC_ERR_NOT_FOUND when either file
   is missing, DC_ERR_INVALID when they cannot be read as such or do not belong together. */
DcStatus Tls_ServerContext(TlsContext *out, const char *certPath, const char *keyPath);
/* A client's context, trusting the PEM certificates of trustedPath alone: DC_ERR_NOT_FOUND,
   DC_ERR_INVALID as above, the latter too for a file of none. TLS 1.2 at least, both. */
DcStatus Tls_ClientContext(TlsContext *out, const char *trustedPath);
void Tls_ContextClose(TlsContext *context);

/* A session of the context, the server's side, or the client's to host, whose certificate
   must name it and be one the context trusts. DC_ERR_NO_SPACE when the backend's
   allocations fail. */
DcStatus Tls_ServerSession(TlsContext *context, TlsSession *out);
DcStatus Tls_ClientSession(TlsContext *context, const char *host, TlsSession *out);

DcStatus Tls_PutReceived(TlsSession *session, const uint8_t *data, uint32_t length);
/* As far as the handshake goes with what was received: DC_OK once established, perhaps with
   its last message still to send; DC_ERR_WOULD_BLOCK while it needs more from the peer;
   DC_ERR_IO when it failed, the peer's certificate refused among the reasons. Either way,
   Tls_Outgoing may have what is to go to the peer. */
DcStatus Tls_Handshake(TlsSession *session);
/* Plain text the peer sent, up to cap: DC_OK and *got of at least 1; DC_ERR_WOULD_BLOCK when
   none is whole yet; DC_ERR_CLOSED after the peer's close_notify; DC_ERR_IO on a broken
   record. The handshake goes on first, if not done. */
DcStatus Tls_Read(TlsSession *session, uint8_t *out, uint32_t cap, uint32_t *got);
/* Plain text to send, all of it encrypted into what Tls_TakeOutgoing gives: DC_ERR_STATE
   before the handshake is done. */
DcStatus Tls_Write(TlsSession *session, const uint8_t *data, uint32_t length);
uint32_t Tls_Outgoing(const TlsSession *session);
/* Up to cap of them: DC_OK and *got of at least 1, DC_ERR_WOULD_BLOCK when there are none. */
DcStatus Tls_TakeOutgoing(TlsSession *session, uint8_t *out, uint32_t cap, uint32_t *got);
/* A close_notify for the peer, into what Tls_TakeOutgoing gives. */
DcStatus Tls_Shutdown(TlsSession *session);
void Tls_SessionClose(TlsSession *session);

/* scrypt (RFC 7914) of cost n, block size r and parallelism p: DC_ERR_UNSUPPORTED before
   Tls_Init found a backend or of one without it, DC_ERR_INVALID when it refused. It takes
   128 * r * n octets of OpenSSL's heap while it runs. */
DcStatus Tls_Scrypt(DcStr password, DcStr salt, uint32_t n, uint32_t r, uint32_t p, uint8_t *out, uint32_t length);

#endif /* TLS_H */
