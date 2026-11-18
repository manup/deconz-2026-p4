# u_base64

ANSI C module for encoding and decoding base64.

Released under BSD license.

## API

```c
int U_base64_encode(const void *in, unsigned inlen, unsigned char *out, unsigned outlen, int flags);
int U_base64_decode(const char *in, unsigned inlen, void *out, unsigned outlen);
```

### Parameters

| Parameter | Description |
|-----------|-------------|
| `in` / `in_` | Input data |
| `inlen` | Input length in bytes |
| `out` | Output buffer |
| `outlen` | Output buffer size |
| `flags` | Encoding options (encode only) |

### Flags

| Flag | Description |
|------|-------------|
| `U_B64_FLAG_URL_ENC` | Use URL-safe alphabet (`-_` instead of `+/`) |
| `U_B64_FLAG_NO_EQUALS` | Omit padding (`=`) |

### Return Values

- **Encode:** `1` on success, `0` on failure
- **Decode:** Bytes written on success, `0` on failure, leaving no decoded byte in `out`

## Usage Examples

### Basic Encode/Decode

```c
#include <stdio.h>
#include <string.h>
#include "u_base64.h"

int main(void)
{
    const unsigned char data[] = "Hello, World!";
    unsigned char encoded[64];
    unsigned char decoded[64];
    int len;

    /* Encode */
    len = U_base64_encode(data, strlen((const char*)data), encoded, sizeof(encoded), 0);
    printf("Encoded: %s\n", encoded);  /* Output: SGVsbG8sIFdvcmxkIQ== */

    /* Decode */
    len = U_base64_decode((const char*)encoded, strlen((const char*)encoded), decoded, sizeof(decoded));
    decoded[len] = '\0';
    printf("Decoded: %s\n", decoded);  /* Output: Hello, World! */

    return 0;
}
```

### URL-Safe Encoding

```c
unsigned char encoded[64];
U_base64_encode(data, datalen, encoded, sizeof(encoded), U_B64_FLAG_URL_ENC);
/* Uses -_ instead of +/ */
```

### No Padding

```c
unsigned char encoded[64];
U_base64_encode(data, datalen, encoded, sizeof(encoded), U_B64_FLAG_NO_EQUALS);
/* Output without = padding */
```

### Combined Flags

```c
U_base64_encode(data, datalen, encoded, sizeof(encoded), 
                U_B64_FLAG_URL_ENC | U_B64_FLAG_NO_EQUALS);
```

## Build

```bash
mkdir build && cd build
cmake ..
make
```

Run tests:
```bash
ctest
```
