/*
 * Copyright (c) 2026 Manuel Pietschmann.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef U_BASE64_H
#define U_BASE64_H

#ifndef U_LIBAPI
#ifdef _WIN32
  #ifdef USE_ULIB_SHARED
    #define U_LIBAPI  __declspec(dllimport)
  #endif
  #ifdef BUILD_ULIB_SHARED
    #define U_LIBAPI  __declspec(dllexport)
  #endif
#elif defined(__GNUC__) /* Unix */
  #if defined(BUILD_ULIB_SHARED) || defined(USE_ULIB_SHARED)
    #define U_LIBAPI  __attribute__ ((visibility("default")))
  #endif
#endif
#endif /* ! defined(U_LIBAPI) */

#ifndef U_LIBAPI
#define U_LIBAPI
#endif

#define U_B64_FLAG_URL_ENC    1
#define U_B64_FLAG_NO_EQUALS  2

#ifdef __cplusplus
extern "C" {
#endif

U_LIBAPI int U_base64_decode(const char *in, unsigned inlen, void *out, unsigned outlen);
U_LIBAPI int U_base64_encode(const void *in, unsigned inlen, unsigned char *out, unsigned outlen, int flags);

#ifdef __cplusplus
}
#endif

#endif /* U_BASE64_H */
