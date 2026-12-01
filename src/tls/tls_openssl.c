/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* tls.h on OpenSSL 4 or 3, opened at run time, as legacy deCONZ's
   n_ssl_openssl.c opens it: no OpenSSL header is included, its objects are opaque here,
   and the few constants used are OpenSSL 3's own values, which its ABI keeps and 4 keeps
   too (4.1's headers compared on 2026-11-17). Only functions both have are used. Its
   sessions run over two memory BIOs each, as legacy's do. */

#include "tls.h"
#include "dc_mem.h"
#include "dc_str.h"
#include "pl.h"
#include "u_sstream.h"

/* OpenSSL 3's and 4's values (ssl.h, prov_ssl.h, obj_mac.h, asn1.h, crypto.h) */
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
#define TLS_OPENSSL_VERSION 0
#define TLS_VERSION_3 0x30000000ul
#define TLS_VERSION_5 0x50000000ul

#define TLS_SECONDS_A_DAY 86400l
#define TLS_HOST_NAME_MAX 253

typedef struct TlsApi
{
    /* libcrypto */
    unsigned long (*OpenSSL_version_num)(void);
    const char *(*OpenSSL_version)(int type);
    unsigned long (*ERR_get_error)(void);
    void (*ERR_clear_error)(void);
    void (*ERR_error_string_n)(unsigned long error, char *out, unsigned long length);
    const void *(*BIO_s_mem)(void);
    void *(*BIO_new)(const void *method);
    void *(*BIO_new_mem_buf)(const void *data, int length);
    int (*BIO_free)(void *bio);
    int (*BIO_read)(void *bio, void *out, int length);
    int (*BIO_write)(void *bio, const void *data, int length);
    unsigned long (*BIO_ctrl_pending)(void *bio);
    void *(*EVP_PKEY_CTX_new_id)(int id, void *engine);
    int (*EVP_PKEY_keygen_init)(void *ctx);
    int (*EVP_PKEY_CTX_set_rsa_keygen_bits)(void *ctx, int bits);
    int (*EVP_PKEY_keygen)(void *ctx, void **key);
    void (*EVP_PKEY_CTX_free)(void *ctx);
    void (*EVP_PKEY_free)(void *key);
    const void *(*EVP_sha256)(void);
    void *(*X509_new)(void);
    void (*X509_free)(void *x509);
    int (*X509_set_version)(void *x509, long version);
    void *(*X509_get_serialNumber)(void *x509);
    int (*ASN1_INTEGER_set_uint64)(void *integer, uint64_t value);
    void *(*X509_gmtime_adj)(void *time, long seconds);
    void *(*X509_getm_notBefore)(const void *x509);
    void *(*X509_getm_notAfter)(const void *x509);
    int (*X509_set_pubkey)(void *x509, void *key);
    void *(*X509_NAME_new)(void);
    void (*X509_NAME_free)(void *name);
    int (*X509_NAME_add_entry_by_txt)(void *name, const char *field, int type, const unsigned char *bytes, int length,
                                      int location, int set);
    int (*X509_set_subject_name)(void *x509, const void *name);
    int (*X509_set_issuer_name)(void *x509, const void *name);
    void *(*X509V3_EXT_conf_nid)(void *conf, void *ctx, int nid, const char *value);
    int (*X509_add_ext)(void *x509, const void *extension, int location);
    void (*X509_EXTENSION_free)(void *extension);
    int (*X509_sign)(void *x509, void *key, const void *digest);
    int (*X509_STORE_add_cert)(void *store, void *x509);
    int (*PEM_write_bio_X509)(void *bio, void *x509);
    int (*PEM_write_bio_PrivateKey)(void *bio, const void *key, const void *cipher, const unsigned char *password,
                                    int length, void *callback, void *user);
    void *(*PEM_read_bio_X509)(void *bio, void **x509, void *callback, void *user);
    void *(*PEM_read_bio_PrivateKey)(void *bio, void **key, void *callback, void *user);
    /* optional: a libcrypto without it still serves TLS; its size_t an unsigned long, as above */
    int (*EVP_PBE_scrypt)(const char *password, unsigned long passwordLength, const unsigned char *salt,
                          unsigned long saltLength, uint64_t n, uint64_t r, uint64_t p, uint64_t maxMemory,
                          unsigned char *key, unsigned long keyLength);
    /* libssl */
    const void *(*TLS_server_method)(void);
    const void *(*TLS_client_method)(void);
    void *(*SSL_CTX_new)(const void *method);
    void (*SSL_CTX_free)(void *ctx);
    long (*SSL_CTX_ctrl)(void *ctx, int command, long value, void *data);
    int (*SSL_CTX_use_certificate)(void *ctx, void *x509);
    int (*SSL_CTX_use_PrivateKey)(void *ctx, void *key);
    int (*SSL_CTX_check_private_key)(const void *ctx);
    void (*SSL_CTX_set_verify)(void *ctx, int mode, void *callback);
    void *(*SSL_CTX_get_cert_store)(const void *ctx);
    void *(*SSL_new)(void *ctx);
    void (*SSL_free)(void *ssl);
    void (*SSL_set_bio)(void *ssl, void *in, void *out);
    void (*SSL_set_accept_state)(void *ssl);
    void (*SSL_set_connect_state)(void *ssl);
    long (*SSL_ctrl)(void *ssl, int command, long value, void *data);
    int (*SSL_set1_host)(void *ssl, const char *host);
    int (*SSL_do_handshake)(void *ssl);
    int (*SSL_is_init_finished)(const void *ssl);
    int (*SSL_read)(void *ssl, void *out, int length);
    int (*SSL_write)(void *ssl, const void *data, int length);
    int (*SSL_get_error)(const void *ssl, int result);
    int (*SSL_shutdown)(void *ssl);
} TlsApi;

/* Where an OpenSSL 4 or 3 is looked for, libssl and its libcrypto beside it, in order: of
   two in one place, the newer */
typedef struct TlsPlace
{
    const char *ssl;
    const char *crypto;
} TlsPlace;

static const TlsPlace s_places[] = {
#if defined(__APPLE__)
    { "@executable_path/../Frameworks/libssl.4.dylib", "@executable_path/../Frameworks/libcrypto.4.dylib" },
    { "@executable_path/../Frameworks/libssl.3.dylib", "@executable_path/../Frameworks/libcrypto.3.dylib" },
    { "/opt/homebrew/opt/openssl@4/lib/libssl.4.dylib", "/opt/homebrew/opt/openssl@4/lib/libcrypto.4.dylib" },
    { "/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib", "/opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib" },
    { "/opt/homebrew/lib/libssl.4.dylib", "/opt/homebrew/lib/libcrypto.4.dylib" },
    { "/opt/homebrew/lib/libssl.3.dylib", "/opt/homebrew/lib/libcrypto.3.dylib" },
    { "/usr/local/opt/openssl@4/lib/libssl.4.dylib", "/usr/local/opt/openssl@4/lib/libcrypto.4.dylib" },
    { "/usr/local/opt/openssl@3/lib/libssl.3.dylib", "/usr/local/opt/openssl@3/lib/libcrypto.3.dylib" },
    { "/usr/local/lib/libssl.4.dylib", "/usr/local/lib/libcrypto.4.dylib" },
    { "/usr/local/lib/libssl.3.dylib", "/usr/local/lib/libcrypto.3.dylib" },
    { "/opt/local/lib/libssl.4.dylib", "/opt/local/lib/libcrypto.4.dylib" },
    { "/opt/local/lib/libssl.3.dylib", "/opt/local/lib/libcrypto.3.dylib" },
#elif defined(_WIN32)
    { "libssl-4-x64.dll", "libcrypto-4-x64.dll" },
    { "libssl-3-x64.dll", "libcrypto-3-x64.dll" },
    { "libssl-4.dll", "libcrypto-4.dll" },
    { "libssl-3.dll", "libcrypto-3.dll" },
#else
    { "libssl.so.4", "libcrypto.so.4" },
    { "libssl.so.3", "libcrypto.so.3" },
#endif
};

static TlsApi s_api;
static PlLibrary s_ssl;
static PlLibrary s_crypto;
static int s_isLoaded;
static uint8_t s_pem[TLS_PEM_MAX];      /* a file read whole: contexts are made from one thread at a time */

static int tlsLoad(const PlLibrary *library, const char *name, void *member, uint32_t size)
{
    PlFunction function = Pl_LibraryFunction(library, name);

    if (!function || size != sizeof(function))
        return 0;

    Dc_memcpy(member, &function, size);
    return 1;
}

#define TLS_LOAD(library, member) tlsLoad(library, #member, &s_api.member, (uint32_t)sizeof(s_api.member))

static int tlsLoadCrypto(const PlLibrary *c)
{
    return TLS_LOAD(c, OpenSSL_version_num) && TLS_LOAD(c, OpenSSL_version) && TLS_LOAD(c, ERR_get_error) &&
           TLS_LOAD(c, ERR_clear_error) && TLS_LOAD(c, ERR_error_string_n) && TLS_LOAD(c, BIO_s_mem) &&
           TLS_LOAD(c, BIO_new) && TLS_LOAD(c, BIO_new_mem_buf) && TLS_LOAD(c, BIO_free) && TLS_LOAD(c, BIO_read) &&
           TLS_LOAD(c, BIO_write) && TLS_LOAD(c, BIO_ctrl_pending) && TLS_LOAD(c, EVP_PKEY_CTX_new_id) &&
           TLS_LOAD(c, EVP_PKEY_keygen_init) && TLS_LOAD(c, EVP_PKEY_CTX_set_rsa_keygen_bits) &&
           TLS_LOAD(c, EVP_PKEY_keygen) && TLS_LOAD(c, EVP_PKEY_CTX_free) && TLS_LOAD(c, EVP_PKEY_free) &&
           TLS_LOAD(c, EVP_sha256) && TLS_LOAD(c, X509_new) && TLS_LOAD(c, X509_free) && TLS_LOAD(c, X509_set_version) &&
           TLS_LOAD(c, X509_get_serialNumber) && TLS_LOAD(c, ASN1_INTEGER_set_uint64) && TLS_LOAD(c, X509_gmtime_adj) &&
           TLS_LOAD(c, X509_getm_notBefore) && TLS_LOAD(c, X509_getm_notAfter) && TLS_LOAD(c, X509_set_pubkey) &&
           TLS_LOAD(c, X509_NAME_new) && TLS_LOAD(c, X509_NAME_free) && TLS_LOAD(c, X509_NAME_add_entry_by_txt) &&
           TLS_LOAD(c, X509_set_subject_name) && TLS_LOAD(c, X509_set_issuer_name) &&
           TLS_LOAD(c, X509V3_EXT_conf_nid) && TLS_LOAD(c, X509_add_ext) && TLS_LOAD(c, X509_EXTENSION_free) &&
           TLS_LOAD(c, X509_sign) && TLS_LOAD(c, X509_STORE_add_cert) &&
           TLS_LOAD(c, PEM_write_bio_X509) && TLS_LOAD(c, PEM_write_bio_PrivateKey) && TLS_LOAD(c, PEM_read_bio_X509) &&
           TLS_LOAD(c, PEM_read_bio_PrivateKey);
}

static int tlsLoadSsl(const PlLibrary *s)
{
    return TLS_LOAD(s, TLS_server_method) && TLS_LOAD(s, TLS_client_method) && TLS_LOAD(s, SSL_CTX_new) &&
           TLS_LOAD(s, SSL_CTX_free) && TLS_LOAD(s, SSL_CTX_ctrl) && TLS_LOAD(s, SSL_CTX_use_certificate) &&
           TLS_LOAD(s, SSL_CTX_use_PrivateKey) && TLS_LOAD(s, SSL_CTX_check_private_key) &&
           TLS_LOAD(s, SSL_CTX_set_verify) && TLS_LOAD(s, SSL_CTX_get_cert_store) && TLS_LOAD(s, SSL_new) &&
           TLS_LOAD(s, SSL_free) && TLS_LOAD(s, SSL_set_bio) && TLS_LOAD(s, SSL_set_accept_state) &&
           TLS_LOAD(s, SSL_set_connect_state) && TLS_LOAD(s, SSL_ctrl) && TLS_LOAD(s, SSL_set1_host) &&
           TLS_LOAD(s, SSL_do_handshake) && TLS_LOAD(s, SSL_is_init_finished) && TLS_LOAD(s, SSL_read) &&
           TLS_LOAD(s, SSL_write) && TLS_LOAD(s, SSL_get_error) && TLS_LOAD(s, SSL_shutdown);
}

DcStatus Tls_InitFrom(const char *sslPath, const char *cryptoPath)
{
    unsigned long version;

    if (s_isLoaded)
        return DC_OK;

    if (Pl_LibraryOpen(&s_crypto, cryptoPath) != DC_OK)
        return DC_ERR_UNSUPPORTED;

    if (Pl_LibraryOpen(&s_ssl, sslPath) != DC_OK)
    {
        Pl_LibraryClose(&s_crypto);
        return DC_ERR_UNSUPPORTED;
    }

    if (tlsLoadCrypto(&s_crypto) && tlsLoadSsl(&s_ssl))
    {
        version = s_api.OpenSSL_version_num();

        if (version >= TLS_VERSION_3 && version < TLS_VERSION_5)
        {
            (void)TLS_LOAD(&s_crypto, EVP_PBE_scrypt);
            s_isLoaded = 1;
            return DC_OK;
        }
    }

    Dc_memset(&s_api, 0, sizeof(s_api));
    Pl_LibraryClose(&s_ssl);
    Pl_LibraryClose(&s_crypto);
    return DC_ERR_UNSUPPORTED;
}

DcStatus Tls_Init(void)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_places) / sizeof(s_places[0]); i++)
    {
        if (Tls_InitFrom(s_places[i].ssl, s_places[i].crypto) == DC_OK)
            return DC_OK;
    }

    return DC_ERR_UNSUPPORTED;
}

const char *Tls_BackendName(void)
{
    if (!s_isLoaded)
        return "none";

    return s_api.OpenSSL_version(TLS_OPENSSL_VERSION);
}

/* The newest failure in this thread's queue, which says the most: the queue is drained to it */
static unsigned long tlsTakeError(void)
{
    unsigned long error = 0;
    unsigned long next;

    for (next = s_api.ERR_get_error(); next != 0; next = s_api.ERR_get_error())
        error = next;

    return error;
}

static void tlsErrorText(unsigned long error, char out[TLS_ERROR_TEXT_MAX])
{
    out[0] = '\0';

    if (s_isLoaded && error != 0)
        s_api.ERR_error_string_n(error, out, TLS_ERROR_TEXT_MAX);
}

void Tls_LastError(char out[TLS_ERROR_TEXT_MAX])
{
    out[0] = '\0';

    if (s_isLoaded)
        tlsErrorText(tlsTakeError(), out);
}

void Tls_SessionError(const TlsSession *session, char out[TLS_ERROR_TEXT_MAX])
{
    tlsErrorText((unsigned long)session->error, out);
}

/* A memory BIO's whole content into a file */
static DcStatus tlsWriteBio(void *bio, const char *path, int isPrivate)
{
    int n = s_api.BIO_read(bio, s_pem, (int)sizeof(s_pem));
    DcStatus status;

    if (n <= 0 || s_api.BIO_ctrl_pending(bio) != 0)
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
   against that alone, no longer against the CN (legacy's certificate has the CN only) */
static int tlsAddAltName(void *x509, const char *commonName)
{
    char value[TLS_HOST_NAME_MAX + 8];
    U_SStream ss;
    void *extension;
    int isOk;

    U_sstream_init(&ss, value, sizeof(value));
    U_sstream_put_str(&ss, "DNS:");
    U_sstream_put_str(&ss, commonName);

    if (ss.status != U_SSTREAM_OK)
        return 0;

    extension = s_api.X509V3_EXT_conf_nid(0, 0, TLS_NID_SUBJECT_ALT_NAME, value);

    if (!extension)
        return 0;

    isOk = s_api.X509_add_ext(x509, extension, -1) == 1;
    s_api.X509_EXTENSION_free(extension);
    return isOk;
}

static DcStatus tlsSignedCertificate(void *key, const char *commonName, uint32_t days, void **out)
{
    void *x509;
    void *name;
    uint8_t octets[8];
    uint64_t serial = 0;
    uint32_t i;
    int isOk;

    *out = 0;

    /* positive and not 0, as RFC 5280 4.1.2.2 asks */
    if (Pl_Entropy(octets, sizeof(octets)) != DC_OK)
        return DC_ERR_IO;

    for (i = 0; i < sizeof(octets); i++)
        serial = (serial << 8) | octets[i];

    serial = (serial & 0x7fffffffffffffffull) | 1u;
    x509 = s_api.X509_new();

    if (!x509)
        return DC_ERR_NO_SPACE;

    /* a name of its own: OpenSSL 4 gives the certificate's as const */
    name = s_api.X509_NAME_new();
    isOk = name && s_api.X509_set_version(x509, 2) == 1 &&
           s_api.ASN1_INTEGER_set_uint64(s_api.X509_get_serialNumber(x509), serial) == 1 &&
           s_api.X509_gmtime_adj(s_api.X509_getm_notBefore(x509), 0) != 0 &&
           s_api.X509_gmtime_adj(s_api.X509_getm_notAfter(x509), (long)days * TLS_SECONDS_A_DAY) != 0 &&
           s_api.X509_set_pubkey(x509, key) == 1 &&
           s_api.X509_NAME_add_entry_by_txt(name, "CN", TLS_MBSTRING_ASC, (const unsigned char *)commonName, -1, -1,
                                            0) == 1 &&
           s_api.X509_set_subject_name(x509, name) == 1 && s_api.X509_set_issuer_name(x509, name) == 1 &&
           tlsAddAltName(x509, commonName) && s_api.X509_sign(x509, key, s_api.EVP_sha256()) > 0;

    if (name)
        s_api.X509_NAME_free(name);

    if (!isOk)
    {
        s_api.X509_free(x509);
        return DC_ERR_INVALID;
    }

    *out = x509;
    return DC_OK;
}

DcStatus Tls_MakeSelfSigned(const char *certPath, const char *keyPath, const char *commonName, uint32_t bits,
                            uint32_t days)
{
    void *ctx;
    void *key = 0;
    void *x509 = 0;
    void *certBio = 0;
    void *keyBio = 0;
    DcStatus status = DC_ERR_INVALID;

    if (!s_isLoaded)
        return DC_ERR_STATE;

    /* past 2^31 seconds a long overflows where it has 32 bits */
    if (bits < 2048 || days == 0 || days > 24000 || !tlsIsHostName(commonName))
        return DC_ERR_INVALID;

    s_api.ERR_clear_error();
    ctx = s_api.EVP_PKEY_CTX_new_id(TLS_EVP_PKEY_RSA, 0);

    if (!ctx)
        return DC_ERR_NO_SPACE;

    if (s_api.EVP_PKEY_keygen_init(ctx) == 1 && s_api.EVP_PKEY_CTX_set_rsa_keygen_bits(ctx, (int)bits) > 0)
        (void)s_api.EVP_PKEY_keygen(ctx, &key);

    s_api.EVP_PKEY_CTX_free(ctx);

    if (key)
        status = tlsSignedCertificate(key, commonName, days, &x509);

    if (status == DC_OK)
    {
        certBio = s_api.BIO_new(s_api.BIO_s_mem());
        keyBio = s_api.BIO_new(s_api.BIO_s_mem());
        status = DC_ERR_NO_SPACE;

        if (certBio && keyBio && s_api.PEM_write_bio_X509(certBio, x509) == 1 &&
            s_api.PEM_write_bio_PrivateKey(keyBio, key, 0, 0, 0, 0, 0) == 1)
        {
            /* the key first: a certificate without its key would be taken for a pair next time */
            status = tlsWriteBio(keyBio, keyPath, 1);

            if (status == DC_OK)
                status = tlsWriteBio(certBio, certPath, 0);
        }
    }

    if (certBio)
        s_api.BIO_free(certBio);

    if (keyBio)
        s_api.BIO_free(keyBio);

    if (x509)
        s_api.X509_free(x509);

    if (key)
        s_api.EVP_PKEY_free(key);

    return status;
}

/* A PEM file read whole into a memory BIO over s_pem */
static DcStatus tlsReadPem(const char *path, void **bio)
{
    uint32_t length = 0;
    DcStatus status = Pl_ReadFile(path, s_pem, sizeof(s_pem), &length);

    *bio = 0;

    if (status == DC_ERR_NO_SPACE)
        return DC_ERR_INVALID;

    if (status != DC_OK)
        return status;

    *bio = s_api.BIO_new_mem_buf(s_pem, (int)length);

    if (!*bio)
        return DC_ERR_NO_SPACE;

    return DC_OK;
}

static void tlsForgetPem(void *bio)
{
    if (bio)
        s_api.BIO_free(bio);

    Dc_memset(s_pem, 0, sizeof(s_pem));
}

static void *tlsNewCtx(int isServer)
{
    void *ctx;

    if (isServer)
        ctx = s_api.SSL_CTX_new(s_api.TLS_server_method());
    else
        ctx = s_api.SSL_CTX_new(s_api.TLS_client_method());

    if (ctx && s_api.SSL_CTX_ctrl(ctx, TLS_SSL_CTRL_SET_MIN_PROTO_VERSION, TLS_TLS1_2_VERSION, 0) != 1)
    {
        s_api.SSL_CTX_free(ctx);
        ctx = 0;
    }

    return ctx;
}

DcStatus Tls_ServerContext(TlsContext *out, const char *certPath, const char *keyPath)
{
    void *bio = 0;
    void *x509 = 0;
    void *key = 0;
    void *ctx;
    DcStatus status;

    out->ctx = 0;
    out->isServer = 1;

    if (!s_isLoaded)
        return DC_ERR_STATE;

    s_api.ERR_clear_error();
    status = tlsReadPem(certPath, &bio);

    if (status == DC_OK)
        x509 = s_api.PEM_read_bio_X509(bio, 0, 0, 0);

    tlsForgetPem(bio);

    if (status == DC_OK)
        status = tlsReadPem(keyPath, &bio);

    if (status == DC_OK)
        key = s_api.PEM_read_bio_PrivateKey(bio, 0, 0, 0);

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

        if (s_api.SSL_CTX_use_certificate(ctx, x509) == 1 && s_api.SSL_CTX_use_PrivateKey(ctx, key) == 1 &&
            s_api.SSL_CTX_check_private_key(ctx) == 1)
        {
            out->ctx = ctx;
            status = DC_OK;
        }
        else
        {
            s_api.SSL_CTX_free(ctx);
        }
    }

    /* the context holds its own references */
    if (x509)
        s_api.X509_free(x509);

    if (key)
        s_api.EVP_PKEY_free(key);

    return status;
}

DcStatus Tls_ClientContext(TlsContext *out, const char *trustedPath)
{
    void *bio = 0;
    void *x509;
    void *ctx = 0;
    void *store;
    uint32_t trusted = 0;
    DcStatus status;

    out->ctx = 0;
    out->isServer = 0;

    if (!s_isLoaded)
        return DC_ERR_STATE;

    s_api.ERR_clear_error();
    status = tlsReadPem(trustedPath, &bio);

    if (status == DC_OK)
    {
        ctx = tlsNewCtx(0);
        status = DC_ERR_NO_SPACE;
    }

    if (ctx)
    {
        status = DC_OK;
        store = s_api.SSL_CTX_get_cert_store(ctx);

        for (x509 = s_api.PEM_read_bio_X509(bio, 0, 0, 0); x509; x509 = s_api.PEM_read_bio_X509(bio, 0, 0, 0))
        {
            if (s_api.X509_STORE_add_cert(store, x509) == 1)
                trusted++;

            s_api.X509_free(x509);
        }

        /* the end of the file is an error in the queue too, not one of ours */
        s_api.ERR_clear_error();

        if (trusted == 0)
        {
            s_api.SSL_CTX_free(ctx);
            status = DC_ERR_INVALID;
        }
        else
        {
            s_api.SSL_CTX_set_verify(ctx, TLS_SSL_VERIFY_PEER, 0);
            out->ctx = ctx;
        }
    }

    tlsForgetPem(bio);
    return status;
}

void Tls_ContextClose(TlsContext *context)
{
    if (context->ctx && s_isLoaded)
        s_api.SSL_CTX_free(context->ctx);

    context->ctx = 0;
}

static DcStatus tlsSession(TlsContext *context, TlsSession *out)
{
    void *ssl;

    Dc_memset(out, 0, sizeof(*out));

    if (!s_isLoaded || !context->ctx)
        return DC_ERR_STATE;

    ssl = s_api.SSL_new(context->ctx);
    out->received = s_api.BIO_new(s_api.BIO_s_mem());
    out->outgoing = s_api.BIO_new(s_api.BIO_s_mem());

    if (!ssl || !out->received || !out->outgoing)
    {
        if (ssl)
            s_api.SSL_free(ssl);

        if (out->received)
            s_api.BIO_free(out->received);

        if (out->outgoing)
            s_api.BIO_free(out->outgoing);

        Dc_memset(out, 0, sizeof(*out));
        return DC_ERR_NO_SPACE;
    }

    /* the session owns both from here: SSL_free frees them */
    s_api.SSL_set_bio(ssl, out->received, out->outgoing);
    out->ssl = ssl;
    out->isOpen = 1;
    return DC_OK;
}

DcStatus Tls_ServerSession(TlsContext *context, TlsSession *out)
{
    DcStatus status;

    Dc_memset(out, 0, sizeof(*out));

    if (!context->isServer)
        return DC_ERR_INVALID;

    status = tlsSession(context, out);

    if (status == DC_OK)
        s_api.SSL_set_accept_state(out->ssl);

    return status;
}

DcStatus Tls_ClientSession(TlsContext *context, const char *host, TlsSession *out)
{
    DcStatus status;

    Dc_memset(out, 0, sizeof(*out));

    if (context->isServer || !host || host[0] == '\0')
        return DC_ERR_INVALID;

    status = tlsSession(context, out);

    if (status != DC_OK)
        return status;

    /* SNI, and the name the certificate must carry */
    if (s_api.SSL_ctrl(out->ssl, TLS_SSL_CTRL_SET_TLSEXT_HOSTNAME, TLS_TLSEXT_NAMETYPE_HOST_NAME, (void *)host) != 1 ||
        s_api.SSL_set1_host(out->ssl, host) != 1)
    {
        Tls_SessionClose(out);
        return DC_ERR_NO_SPACE;
    }

    s_api.SSL_set_connect_state(out->ssl);
    return DC_OK;
}

DcStatus Tls_PutReceived(TlsSession *session, const uint8_t *data, uint32_t length)
{
    if (!session->isOpen)
        return DC_ERR_STATE;

    if (length == 0)
        return DC_OK;

    if (length > 0x7fffffffu || s_api.BIO_write(session->received, data, (int)length) != (int)length)
        return DC_ERR_NO_SPACE;

    return DC_OK;
}

/* What a call that returned result <= 0 means */
static DcStatus tlsOutcome(TlsSession *session, int result)
{
    int error = s_api.SSL_get_error(session->ssl, result);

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
    int result;

    if (!session->isOpen)
        return DC_ERR_STATE;

    if (session->isEstablished)
        return DC_OK;

    s_api.ERR_clear_error();
    result = s_api.SSL_do_handshake(session->ssl);

    if (result == 1 && s_api.SSL_is_init_finished(session->ssl) == 1)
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

    s_api.ERR_clear_error();
    result = s_api.SSL_read(session->ssl, out, (int)cap);

    if (result > 0)
    {
        *got = (uint32_t)result;
        return DC_OK;
    }

    return tlsOutcome(session, result);
}

DcStatus Tls_Write(TlsSession *session, const uint8_t *data, uint32_t length)
{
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
    s_api.ERR_clear_error();
    result = s_api.SSL_write(session->ssl, data, (int)length);

    if (result == (int)length)
        return DC_OK;

    return DC_ERR_IO;
}

uint32_t Tls_Outgoing(const TlsSession *session)
{
    unsigned long pending;

    if (!session->isOpen)
        return 0;

    pending = s_api.BIO_ctrl_pending(session->outgoing);

    if (pending > 0xffffffffu)
        return 0xffffffffu;

    return (uint32_t)pending;
}

DcStatus Tls_TakeOutgoing(TlsSession *session, uint8_t *out, uint32_t cap, uint32_t *got)
{
    int n;

    *got = 0;

    if (!session->isOpen)
        return DC_ERR_STATE;

    if (cap == 0)
        return DC_ERR_INVALID;

    if (s_api.BIO_ctrl_pending(session->outgoing) == 0)
        return DC_ERR_WOULD_BLOCK;

    if (cap > 0x7fffffffu)
        cap = 0x7fffffffu;

    n = s_api.BIO_read(session->outgoing, out, (int)cap);

    if (n <= 0)
        return DC_ERR_WOULD_BLOCK;

    *got = (uint32_t)n;
    return DC_OK;
}

DcStatus Tls_Shutdown(TlsSession *session)
{
    if (!session->isOpen)
        return DC_ERR_STATE;

    s_api.ERR_clear_error();

    /* 0: sent, the peer's own close_notify not had yet, which is all a server waits for */
    if (s_api.SSL_shutdown(session->ssl) < 0)
        return DC_ERR_IO;

    return DC_OK;
}

void Tls_SessionClose(TlsSession *session)
{
    if (session->isOpen && s_isLoaded)
        s_api.SSL_free(session->ssl);

    Dc_memset(session, 0, sizeof(*session));
}

DcStatus Tls_Scrypt(DcStr password, DcStr salt, uint32_t n, uint32_t r, uint32_t p, uint8_t *out, uint32_t length)
{
    if (!s_isLoaded || !s_api.EVP_PBE_scrypt)
        return DC_ERR_UNSUPPORTED;

    /* maxMemory 0: OpenSSL's own bound, 32 MiB, past the 1 MiB deCONZ v2's parameters take */
    if (s_api.EVP_PBE_scrypt(password.text, password.length, (const unsigned char *)salt.text, salt.length, n, r, p,
                             0, out, length) != 1)
    {
        s_api.ERR_clear_error();
        return DC_ERR_INVALID;
    }

    return DC_OK;
}
