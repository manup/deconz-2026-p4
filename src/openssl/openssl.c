/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "openssl.h"
#include "dc_mem.h"
#include "pl.h"

#define OPENSSL_VERSION 0                   /* OpenSSL_version's type of the version's text, OpenSSL's own name */
#define OPENSSL_VERSION_3 0x30000000ul
#define OPENSSL_VERSION_5 0x50000000ul

/* Where an OpenSSL 4 or 3 is looked for, libssl and its libcrypto beside it, in order: of
   two in one place, the newer */
typedef struct OpensslPlace
{
    const char *ssl;
    const char *crypto;
} OpensslPlace;

static const OpensslPlace s_places[] = {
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

static struct
{
    OpensslApi api;
    PlLibrary ssl;
    PlLibrary crypto;
    int isLoaded;
} s_openssl;

static int opensslLoad(const PlLibrary *library, const char *name, void *member, uint32_t size)
{
    PlFunction function = Pl_LibraryFunction(library, name);

    if (!function || size != sizeof(function))
        return 0;

    Dc_memcpy(member, &function, size);
    return 1;
}

#define OPENSSL_LOAD(library, member) \
    opensslLoad(library, #member, &s_openssl.api.member, (uint32_t)sizeof(s_openssl.api.member))

static int opensslLoadCrypto(const PlLibrary *c)
{
    return OPENSSL_LOAD(c, OpenSSL_version_num) && OPENSSL_LOAD(c, OpenSSL_version) &&
           OPENSSL_LOAD(c, ERR_get_error) && OPENSSL_LOAD(c, ERR_clear_error) && OPENSSL_LOAD(c, ERR_error_string_n) &&
           OPENSSL_LOAD(c, BIO_s_mem) && OPENSSL_LOAD(c, BIO_new) && OPENSSL_LOAD(c, BIO_new_mem_buf) &&
           OPENSSL_LOAD(c, BIO_free) && OPENSSL_LOAD(c, BIO_read) && OPENSSL_LOAD(c, BIO_write) &&
           OPENSSL_LOAD(c, BIO_ctrl_pending) && OPENSSL_LOAD(c, EVP_PKEY_CTX_new_id) &&
           OPENSSL_LOAD(c, EVP_PKEY_keygen_init) && OPENSSL_LOAD(c, EVP_PKEY_CTX_set_rsa_keygen_bits) &&
           OPENSSL_LOAD(c, EVP_PKEY_keygen) && OPENSSL_LOAD(c, EVP_PKEY_CTX_free) && OPENSSL_LOAD(c, EVP_PKEY_free) &&
           OPENSSL_LOAD(c, EVP_sha256) && OPENSSL_LOAD(c, X509_new) && OPENSSL_LOAD(c, X509_free) &&
           OPENSSL_LOAD(c, X509_set_version) && OPENSSL_LOAD(c, X509_get_serialNumber) &&
           OPENSSL_LOAD(c, ASN1_INTEGER_set_uint64) && OPENSSL_LOAD(c, X509_gmtime_adj) &&
           OPENSSL_LOAD(c, X509_getm_notBefore) && OPENSSL_LOAD(c, X509_getm_notAfter) &&
           OPENSSL_LOAD(c, X509_set_pubkey) && OPENSSL_LOAD(c, X509_NAME_new) && OPENSSL_LOAD(c, X509_NAME_free) &&
           OPENSSL_LOAD(c, X509_NAME_add_entry_by_txt) && OPENSSL_LOAD(c, X509_set_subject_name) &&
           OPENSSL_LOAD(c, X509_set_issuer_name) && OPENSSL_LOAD(c, X509V3_EXT_conf_nid) &&
           OPENSSL_LOAD(c, X509_add_ext) && OPENSSL_LOAD(c, X509_EXTENSION_free) && OPENSSL_LOAD(c, X509_sign) &&
           OPENSSL_LOAD(c, X509_STORE_add_cert) && OPENSSL_LOAD(c, PEM_write_bio_X509) &&
           OPENSSL_LOAD(c, PEM_write_bio_PrivateKey) && OPENSSL_LOAD(c, PEM_read_bio_X509) &&
           OPENSSL_LOAD(c, PEM_read_bio_PrivateKey);
}

static int opensslLoadSsl(const PlLibrary *s)
{
    return OPENSSL_LOAD(s, TLS_server_method) && OPENSSL_LOAD(s, TLS_client_method) && OPENSSL_LOAD(s, SSL_CTX_new) &&
           OPENSSL_LOAD(s, SSL_CTX_free) && OPENSSL_LOAD(s, SSL_CTX_ctrl) &&
           OPENSSL_LOAD(s, SSL_CTX_use_certificate) && OPENSSL_LOAD(s, SSL_CTX_use_PrivateKey) &&
           OPENSSL_LOAD(s, SSL_CTX_check_private_key) && OPENSSL_LOAD(s, SSL_CTX_set_verify) &&
           OPENSSL_LOAD(s, SSL_CTX_get_cert_store) && OPENSSL_LOAD(s, SSL_new) && OPENSSL_LOAD(s, SSL_free) &&
           OPENSSL_LOAD(s, SSL_set_bio) && OPENSSL_LOAD(s, SSL_set_accept_state) &&
           OPENSSL_LOAD(s, SSL_set_connect_state) && OPENSSL_LOAD(s, SSL_ctrl) && OPENSSL_LOAD(s, SSL_set1_host) &&
           OPENSSL_LOAD(s, SSL_do_handshake) && OPENSSL_LOAD(s, SSL_is_init_finished) && OPENSSL_LOAD(s, SSL_read) &&
           OPENSSL_LOAD(s, SSL_write) && OPENSSL_LOAD(s, SSL_get_error) && OPENSSL_LOAD(s, SSL_shutdown);
}

DcStatus Openssl_InitFrom(const char *sslPath, const char *cryptoPath)
{
    unsigned long version;

    if (s_openssl.isLoaded)
        return DC_OK;

    if (Pl_LibraryOpen(&s_openssl.crypto, cryptoPath) != DC_OK)
        return DC_ERR_UNSUPPORTED;

    if (Pl_LibraryOpen(&s_openssl.ssl, sslPath) != DC_OK)
    {
        Pl_LibraryClose(&s_openssl.crypto);
        return DC_ERR_UNSUPPORTED;
    }

    if (opensslLoadCrypto(&s_openssl.crypto) && opensslLoadSsl(&s_openssl.ssl))
    {
        version = s_openssl.api.OpenSSL_version_num();

        if (version >= OPENSSL_VERSION_3 && version < OPENSSL_VERSION_5)
        {
            (void)OPENSSL_LOAD(&s_openssl.crypto, EVP_PBE_scrypt);
            s_openssl.isLoaded = 1;
            return DC_OK;
        }
    }

    Dc_memset(&s_openssl.api, 0, sizeof(s_openssl.api));
    Pl_LibraryClose(&s_openssl.ssl);
    Pl_LibraryClose(&s_openssl.crypto);
    return DC_ERR_UNSUPPORTED;
}

DcStatus Openssl_Init(void)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_places) / sizeof(s_places[0]); i++)
    {
        if (Openssl_InitFrom(s_places[i].ssl, s_places[i].crypto) == DC_OK)
            return DC_OK;
    }

    return DC_ERR_UNSUPPORTED;
}

const OpensslApi *Openssl_Api(void)
{
    if (!s_openssl.isLoaded)
        return 0;

    return &s_openssl.api;
}

const char *Openssl_Version(void)
{
    if (!s_openssl.isLoaded)
        return "none";

    return s_openssl.api.OpenSSL_version(OPENSSL_VERSION);
}
