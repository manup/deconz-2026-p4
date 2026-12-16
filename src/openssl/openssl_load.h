/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef OPENSSL_LOAD_H
#define OPENSSL_LOAD_H

/* OpenSSL 4 or 3, opened at run time: libssl and the libcrypto beside it as one pair, so that
   both come from one installation, and the functions this tree calls of them in one table. No
   OpenSSL header is included; its objects are opaque. tls and crypto call through the table. */

#include <stdint.h>
#include "dc_status.h"

typedef struct OpensslApi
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
} OpensslApi;

/* Opens the first OpenSSL 4 or 3 of the places this platform keeps it, once, before the threads
   start; DC_ERR_UNSUPPORTED when none is found or this platform loads no library. Once one is
   open, it stays open and a further call answers DC_OK. */
DcStatus Openssl_Init(void);
/* The same from these two files alone, a libssl and its libcrypto: one a bundle carries, or the
   one a suite names. DC_ERR_UNSUPPORTED too for an OpenSSL other than 3 or 4. */
DcStatus Openssl_InitFrom(const char *sslPath, const char *cryptoPath);

/* The table of the open OpenSSL's functions; 0 before one is open. EVP_PBE_scrypt may be 0 of an
   OpenSSL without it. */
const OpensslApi *Openssl_Api(void);

/* The open OpenSSL's name and version, "OpenSSL 4.1.0 23 Oct 2026", or "none". */
const char *Openssl_Version(void);

#endif /* OPENSSL_LOAD_H */
