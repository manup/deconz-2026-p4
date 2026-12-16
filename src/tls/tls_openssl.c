/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The TLS interface on the OpenSSL openssl_load opened: its objects are opaque here, and the few
   constants used are OpenSSL 3's own values, which its ABI keeps and 4 keeps too. A session runs
   over two memory BIOs. */

#include "tls.h"
#include "openssl_load.h"
#include "dc_mem.h"
#include "dc_str.h"
#include "pl.h"
#include "u_sstream.h"

/* OpenSSL 3's and 4's values */
#define TLS_SSL_ERROR_WANT_READ 2
#define TLS_SSL_ERROR_WANT_WRITE 3
#define TLS_SSL_ERROR_ZERO_RETURN 6
#define TLS_SSL_VERIFY_PEER 0x01
#define TLS_SSL_CTRL_SET_TLSEXT_HOSTNAME 55
#define TLS_SSL_CTRL_SET_MIN_PROTO_VERSION 123
#define TLS_TLSEXT_NAMETYPE_HOST_NAME 0
#define TLS_TLS1_2_VERSION 0x0303
#define TLS_EVP_PKEY_RSA 6
#define TLS_MBSTRING_ASC 0x1001
#define TLS_NID_SUBJECT_ALT_NAME 85

#define TLS_SECONDS_A_DAY 86400l
#define TLS_HOST_NAME_MAX 253



static uint8_t s_pem[TLS_PEM_MAX];      /* a file read whole: contexts are made from one thread at a time */


/* The newest failure in this thread's queue, which says the most: the queue is drained to it */
static unsigned long tlsTakeError(void)
{
    const OpensslApi *api = Openssl_Api();
    unsigned long error = 0;
    unsigned long next;

    for (next = api->ERR_get_error(); next != 0; next = api->ERR_get_error())
        error = next;

    return error;
}

static void tlsErrorText(unsigned long error, char out[TLS_ERROR_TEXT_MAX])
{
    const OpensslApi *api = Openssl_Api();

    out[0] = '\0';

    if (api && error != 0)
        api->ERR_error_string_n(error, out, TLS_ERROR_TEXT_MAX);
}

void Tls_LastError(char out[TLS_ERROR_TEXT_MAX])
{
    const OpensslApi *api = Openssl_Api();

    out[0] = '\0';

    if (api)
        tlsErrorText(tlsTakeError(), out);
}

void Tls_SessionError(const TlsSession *session, char out[TLS_ERROR_TEXT_MAX])
{
    tlsErrorText((unsigned long)session->error, out);
}

/* A memory BIO's whole content into a file */
static DcStatus tlsWriteBio(void *bio, const char *path, int isPrivate)
{
    const OpensslApi *api = Openssl_Api();
    int n = api->BIO_read(bio, s_pem, (int)sizeof(s_pem));
    DcStatus status;

    if (n <= 0 || api->BIO_ctrl_pending(bio) != 0)
        return DC_ERR_NO_SPACE;

    status = Pl_WriteFile(path, s_pem, (uint32_t)n, isPrivate);
    Dc_memset(s_pem, 0, (uint32_t)n);
    return status;
}

/* A host name of letters, digits, dots and hyphens, as RFC 1123 has them: nothing that
   would be read as a second entry where it goes into the subjectAltName */
static int tlsIsHostName(const char *name)
{
    DcStr host = DcStr_Bounded(name, TLS_HOST_NAME_MAX + 1);
    uint32_t i;
    char c;

    if (host.length == 0 || host.length > TLS_HOST_NAME_MAX)
        return 0;

    for (i = 0; i < host.length; i++)
    {
        c = host.text[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-'))
            return 0;
    }

    return 1;
}

/* The host name as a subjectAltName too: OpenSSL 4, as browsers do, matches a host name
   against that alone, not against the CN */
static int tlsAddAltName(void *x509, const char *commonName)
{
    const OpensslApi *api = Openssl_Api();
    char value[TLS_HOST_NAME_MAX + 8];
    U_SStream ss;
    void *extension;
    int isOk;

    U_sstream_init(&ss, value, sizeof(value));
    U_sstream_put_str(&ss, "DNS:");
    U_sstream_put_str(&ss, commonName);

    if (ss.status != U_SSTREAM_OK)
        return 0;

    extension = api->X509V3_EXT_conf_nid(0, 0, TLS_NID_SUBJECT_ALT_NAME, value);

    if (!extension)
        return 0;

    isOk = api->X509_add_ext(x509, extension, -1) == 1;
    api->X509_EXTENSION_free(extension);
    return isOk;
}

static DcStatus tlsSignedCertificate(void *key, const char *commonName, uint32_t days, void **out)
{
    const OpensslApi *api = Openssl_Api();
    void *x509;
    void *name;
    uint8_t octets[8];
    uint64_t serial = 0;
    uint32_t i;
    int isOk;

    *out = 0;

    if (Pl_Entropy(octets, sizeof(octets)) != DC_OK)
        return DC_ERR_IO;

    for (i = 0; i < sizeof(octets); i++)
        serial = (serial << 8) | octets[i];

    /* positive and not 0, as RFC 5280 4.1.2.2 asks */
    serial = (serial & 0x7fffffffffffffffull) | 1u;
    x509 = api->X509_new();

    if (!x509)
        return DC_ERR_NO_SPACE;

    /* a name of its own: OpenSSL 4 gives the certificate's as const */
    name = api->X509_NAME_new();
    isOk = name && api->X509_set_version(x509, 2) == 1 &&
           api->ASN1_INTEGER_set_uint64(api->X509_get_serialNumber(x509), serial) == 1 &&
           api->X509_gmtime_adj(api->X509_getm_notBefore(x509), 0) != 0 &&
           api->X509_gmtime_adj(api->X509_getm_notAfter(x509), (long)days * TLS_SECONDS_A_DAY) != 0 &&
           api->X509_set_pubkey(x509, key) == 1 &&
           api->X509_NAME_add_entry_by_txt(name, "CN", TLS_MBSTRING_ASC, (const unsigned char *)commonName, -1, -1,
                                            0) == 1 &&
           api->X509_set_subject_name(x509, name) == 1 && api->X509_set_issuer_name(x509, name) == 1 &&
           tlsAddAltName(x509, commonName) && api->X509_sign(x509, key, api->EVP_sha256()) > 0;

    if (name)
        api->X509_NAME_free(name);

    if (!isOk)
    {
        api->X509_free(x509);
        return DC_ERR_INVALID;
    }

    *out = x509;
    return DC_OK;
}

DcStatus Tls_MakeSelfSigned(const char *certPath, const char *keyPath, const char *commonName, uint32_t bits,
                            uint32_t days)
{
    const OpensslApi *api = Openssl_Api();
    void *ctx;
    void *key = 0;
    void *x509 = 0;
    void *certBio = 0;
    void *keyBio = 0;
    DcStatus status = DC_ERR_INVALID;

    if (!api)
        return DC_ERR_STATE;

    /* past 2^31 seconds a long overflows where it has 32 bits */
    if (bits < 2048 || days == 0 || days > 24000 || !tlsIsHostName(commonName))
        return DC_ERR_INVALID;

    api->ERR_clear_error();
    ctx = api->EVP_PKEY_CTX_new_id(TLS_EVP_PKEY_RSA, 0);

    if (!ctx)
        return DC_ERR_NO_SPACE;

    if (api->EVP_PKEY_keygen_init(ctx) == 1 && api->EVP_PKEY_CTX_set_rsa_keygen_bits(ctx, (int)bits) > 0)
        (void)api->EVP_PKEY_keygen(ctx, &key);

    api->EVP_PKEY_CTX_free(ctx);

    if (key)
        status = tlsSignedCertificate(key, commonName, days, &x509);

    if (status == DC_OK)
    {
        certBio = api->BIO_new(api->BIO_s_mem());
        keyBio = api->BIO_new(api->BIO_s_mem());
        status = DC_ERR_NO_SPACE;

        if (certBio && keyBio && api->PEM_write_bio_X509(certBio, x509) == 1 &&
            api->PEM_write_bio_PrivateKey(keyBio, key, 0, 0, 0, 0, 0) == 1)
        {
            /* the key first: a certificate without its key would be taken for a pair next time */
            status = tlsWriteBio(keyBio, keyPath, 1);

            if (status == DC_OK)
                status = tlsWriteBio(certBio, certPath, 0);
        }
    }

    if (certBio)
        api->BIO_free(certBio);

    if (keyBio)
        api->BIO_free(keyBio);

    if (x509)
        api->X509_free(x509);

    if (key)
        api->EVP_PKEY_free(key);

    return status;
}

/* A PEM file read whole into a memory BIO over s_pem */
static DcStatus tlsReadPem(const char *path, void **bio)
{
    const OpensslApi *api = Openssl_Api();
    uint32_t length = 0;
    DcStatus status = Pl_ReadFile(path, s_pem, sizeof(s_pem), &length);

    *bio = 0;

    if (status == DC_ERR_NO_SPACE)
        return DC_ERR_INVALID;

    if (status != DC_OK)
        return status;

    *bio = api->BIO_new_mem_buf(s_pem, (int)length);

    if (!*bio)
        return DC_ERR_NO_SPACE;

    return DC_OK;
}

static void tlsForgetPem(void *bio)
{
    const OpensslApi *api = Openssl_Api();

    if (bio)
        api->BIO_free(bio);

    Dc_memset(s_pem, 0, sizeof(s_pem));
}

static void *tlsNewCtx(int isServer)
{
    const OpensslApi *api = Openssl_Api();
    void *ctx;

    if (isServer)
        ctx = api->SSL_CTX_new(api->TLS_server_method());
    else
        ctx = api->SSL_CTX_new(api->TLS_client_method());

    if (ctx && api->SSL_CTX_ctrl(ctx, TLS_SSL_CTRL_SET_MIN_PROTO_VERSION, TLS_TLS1_2_VERSION, 0) != 1)
    {
        api->SSL_CTX_free(ctx);
        ctx = 0;
    }

    return ctx;
}

DcStatus Tls_ServerContext(TlsContext *out, const char *certPath, const char *keyPath)
{
    const OpensslApi *api = Openssl_Api();
    void *bio = 0;
    void *x509 = 0;
    void *key = 0;
    void *ctx;
    DcStatus status;

    out->ctx = 0;
    out->isServer = 1;

    if (!api)
        return DC_ERR_STATE;

    api->ERR_clear_error();
    status = tlsReadPem(certPath, &bio);

    if (status == DC_OK)
        x509 = api->PEM_read_bio_X509(bio, 0, 0, 0);

    tlsForgetPem(bio);

    if (status == DC_OK)
        status = tlsReadPem(keyPath, &bio);

    if (status == DC_OK)
        key = api->PEM_read_bio_PrivateKey(bio, 0, 0, 0);

    tlsForgetPem(bio);

    if (status == DC_OK && (!x509 || !key))
        status = DC_ERR_INVALID;

    ctx = 0;

    if (status == DC_OK)
    {
        ctx = tlsNewCtx(1);
        status = DC_ERR_NO_SPACE;
    }

    if (ctx)
    {
        status = DC_ERR_INVALID;

        if (api->SSL_CTX_use_certificate(ctx, x509) == 1 && api->SSL_CTX_use_PrivateKey(ctx, key) == 1 &&
            api->SSL_CTX_check_private_key(ctx) == 1)
        {
            out->ctx = ctx;
            status = DC_OK;
        }
        else
        {
            api->SSL_CTX_free(ctx);
        }
    }

    /* the context holds its own references */
    if (x509)
        api->X509_free(x509);

    if (key)
        api->EVP_PKEY_free(key);

    return status;
}

DcStatus Tls_ClientContext(TlsContext *out, const char *trustedPath)
{
    const OpensslApi *api = Openssl_Api();
    void *bio = 0;
    void *x509;
    void *ctx = 0;
    void *store;
    uint32_t trusted = 0;
    DcStatus status;

    out->ctx = 0;
    out->isServer = 0;

    if (!api)
        return DC_ERR_STATE;

    api->ERR_clear_error();
    status = tlsReadPem(trustedPath, &bio);

    if (status == DC_OK)
    {
        ctx = tlsNewCtx(0);
        status = DC_ERR_NO_SPACE;
    }

    if (ctx)
    {
        status = DC_OK;
        store = api->SSL_CTX_get_cert_store(ctx);

        for (x509 = api->PEM_read_bio_X509(bio, 0, 0, 0); x509; x509 = api->PEM_read_bio_X509(bio, 0, 0, 0))
        {
            if (api->X509_STORE_add_cert(store, x509) == 1)
                trusted++;

            api->X509_free(x509);
        }

        /* the end of the file is an error in the queue too, not one of ours */
        api->ERR_clear_error();

        if (trusted == 0)
        {
            api->SSL_CTX_free(ctx);
            status = DC_ERR_INVALID;
        }
        else
        {
            api->SSL_CTX_set_verify(ctx, TLS_SSL_VERIFY_PEER, 0);
            out->ctx = ctx;
        }
    }

    tlsForgetPem(bio);
    return status;
}

void Tls_ContextClose(TlsContext *context)
{
    const OpensslApi *api = Openssl_Api();

    if (context->ctx && api)
        api->SSL_CTX_free(context->ctx);

    context->ctx = 0;
}

static DcStatus tlsSession(TlsContext *context, TlsSession *out)
{
    const OpensslApi *api = Openssl_Api();
    void *ssl;

    Dc_memset(out, 0, sizeof(*out));

    if (!api || !context->ctx)
        return DC_ERR_STATE;

    ssl = api->SSL_new(context->ctx);
    out->received = api->BIO_new(api->BIO_s_mem());
    out->outgoing = api->BIO_new(api->BIO_s_mem());

    if (!ssl || !out->received || !out->outgoing)
    {
        if (ssl)
            api->SSL_free(ssl);

        if (out->received)
            api->BIO_free(out->received);

        if (out->outgoing)
            api->BIO_free(out->outgoing);

        Dc_memset(out, 0, sizeof(*out));
        return DC_ERR_NO_SPACE;
    }

    /* the session owns both from here: SSL_free frees them */
    api->SSL_set_bio(ssl, out->received, out->outgoing);
    out->ssl = ssl;
    out->isOpen = 1;
    return DC_OK;
}

DcStatus Tls_ServerSession(TlsContext *context, TlsSession *out)
{
    const OpensslApi *api = Openssl_Api();
    DcStatus status;

    Dc_memset(out, 0, sizeof(*out));

    if (!context->isServer)
        return DC_ERR_INVALID;

    status = tlsSession(context, out);

    if (status == DC_OK)
        api->SSL_set_accept_state(out->ssl);

    return status;
}

DcStatus Tls_ClientSession(TlsContext *context, const char *host, TlsSession *out)
{
    const OpensslApi *api = Openssl_Api();
    DcStatus status;

    Dc_memset(out, 0, sizeof(*out));

    if (context->isServer || !host || host[0] == '\0')
        return DC_ERR_INVALID;

    status = tlsSession(context, out);

    if (status != DC_OK)
        return status;

    /* SNI, and the name the certificate must carry */
    if (api->SSL_ctrl(out->ssl, TLS_SSL_CTRL_SET_TLSEXT_HOSTNAME, TLS_TLSEXT_NAMETYPE_HOST_NAME, (void *)host) != 1 ||
        api->SSL_set1_host(out->ssl, host) != 1)
    {
        Tls_SessionClose(out);
        return DC_ERR_NO_SPACE;
    }

    api->SSL_set_connect_state(out->ssl);
    return DC_OK;
}

DcStatus Tls_PutReceived(TlsSession *session, const uint8_t *data, uint32_t length)
{
    const OpensslApi *api = Openssl_Api();

    if (!session->isOpen)
        return DC_ERR_STATE;

    if (length == 0)
        return DC_OK;

    if (length > 0x7fffffffu || api->BIO_write(session->received, data, (int)length) != (int)length)
        return DC_ERR_NO_SPACE;

    return DC_OK;
}

/* What a call that returned result <= 0 means */
static DcStatus tlsOutcome(TlsSession *session, int result)
{
    const OpensslApi *api = Openssl_Api();
    int error = api->SSL_get_error(session->ssl, result);

    if (error == TLS_SSL_ERROR_WANT_READ || error == TLS_SSL_ERROR_WANT_WRITE)
        return DC_ERR_WOULD_BLOCK;

    if (error == TLS_SSL_ERROR_ZERO_RETURN)
        return DC_ERR_CLOSED;

    /* kept with the session: the next session's call on this thread clears the queue */
    session->error = tlsTakeError();
    return DC_ERR_IO;
}

DcStatus Tls_Handshake(TlsSession *session)
{
    const OpensslApi *api = Openssl_Api();
    int result;

    if (!session->isOpen)
        return DC_ERR_STATE;

    if (session->isEstablished)
        return DC_OK;

    api->ERR_clear_error();
    result = api->SSL_do_handshake(session->ssl);

    if (result == 1 && api->SSL_is_init_finished(session->ssl) == 1)
    {
        session->isEstablished = 1;
        return DC_OK;
    }

    if (result == 1)
        return DC_ERR_WOULD_BLOCK;

    return tlsOutcome(session, result);
}

DcStatus Tls_Read(TlsSession *session, uint8_t *out, uint32_t cap, uint32_t *got)
{
    const OpensslApi *api = Openssl_Api();
    DcStatus status;
    int result;

    *got = 0;

    if (!session->isOpen)
        return DC_ERR_STATE;

    if (cap == 0)
        return DC_ERR_INVALID;

    if (!session->isEstablished)
    {
        status = Tls_Handshake(session);

        if (status != DC_OK)
            return status;
    }

    if (cap > 0x7fffffffu)
        cap = 0x7fffffffu;

    api->ERR_clear_error();
    result = api->SSL_read(session->ssl, out, (int)cap);

    if (result > 0)
    {
        *got = (uint32_t)result;
        return DC_OK;
    }

    return tlsOutcome(session, result);
}

DcStatus Tls_Write(TlsSession *session, const uint8_t *data, uint32_t length)
{
    const OpensslApi *api = Openssl_Api();
    int result;

    if (!session->isOpen)
        return DC_ERR_STATE;

    if (!session->isEstablished)
        return DC_ERR_STATE;

    if (length == 0)
        return DC_OK;

    if (length > 0x7fffffffu)
        return DC_ERR_INVALID;

    /* over a memory BIO, which grows, a write takes all of it or fails */
    api->ERR_clear_error();
    result = api->SSL_write(session->ssl, data, (int)length);

    if (result == (int)length)
        return DC_OK;

    return DC_ERR_IO;
}

uint32_t Tls_Outgoing(const TlsSession *session)
{
    const OpensslApi *api = Openssl_Api();
    unsigned long pending;

    if (!session->isOpen)
        return 0;

    pending = api->BIO_ctrl_pending(session->outgoing);

    if (pending > 0xffffffffu)
        return 0xffffffffu;

    return (uint32_t)pending;
}

DcStatus Tls_TakeOutgoing(TlsSession *session, uint8_t *out, uint32_t cap, uint32_t *got)
{
    const OpensslApi *api = Openssl_Api();
    int n;

    *got = 0;

    if (!session->isOpen)
        return DC_ERR_STATE;

    if (cap == 0)
        return DC_ERR_INVALID;

    if (api->BIO_ctrl_pending(session->outgoing) == 0)
        return DC_ERR_WOULD_BLOCK;

    if (cap > 0x7fffffffu)
        cap = 0x7fffffffu;

    n = api->BIO_read(session->outgoing, out, (int)cap);

    if (n <= 0)
        return DC_ERR_WOULD_BLOCK;

    *got = (uint32_t)n;
    return DC_OK;
}

DcStatus Tls_Shutdown(TlsSession *session)
{
    const OpensslApi *api = Openssl_Api();

    if (!session->isOpen)
        return DC_ERR_STATE;

    api->ERR_clear_error();

    /* 0: sent, the peer's own close_notify not had yet, which is all a server waits for */
    if (api->SSL_shutdown(session->ssl) < 0)
        return DC_ERR_IO;

    return DC_OK;
}

void Tls_SessionClose(TlsSession *session)
{
    const OpensslApi *api = Openssl_Api();

    if (session->isOpen && api)
        api->SSL_free(session->ssl);

    Dc_memset(session, 0, sizeof(*session));
}

DcStatus Tls_Scrypt(DcStr password, DcStr salt, uint32_t n, uint32_t r, uint32_t p, uint8_t *out, uint32_t length)
{
    const OpensslApi *api = Openssl_Api();

    if (!api || !api->EVP_PBE_scrypt)
        return DC_ERR_UNSUPPORTED;

    /* maxMemory 0: OpenSSL's own bound, past what deCONZ v2's parameters take */
    if (api->EVP_PBE_scrypt(password.text, password.length, (const unsigned char *)salt.text, salt.length, n, r, p,
                             0, out, length) != 1)
    {
        api->ERR_clear_error();
        return DC_ERR_INVALID;
    }

    return DC_OK;
}
