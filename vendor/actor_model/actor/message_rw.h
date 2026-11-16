#ifndef AM_MESSAGE_RW_H
#define AM_MESSAGE_RW_H

#include <actor/plugin.h>

#ifdef __cplusplus
extern "C" {
#endif

void AM_MessageInit(struct am_message *msg, am_u32 size, unsigned char *buf);
void AM_MessagePutU8(struct am_message *msg, unsigned char value);
void AM_MessagePutU16(struct am_message *msg, unsigned short value);
void AM_MessagePutU32(struct am_message *msg, am_u32 value);
void AM_MessagePutU64(struct am_message *msg, am_u64 value);
void AM_MessagePutS8(struct am_message *msg, signed char value);
void AM_MessagePutS16(struct am_message *msg, signed short value);
void AM_MessagePutS32(struct am_message *msg, am_s32 value);
void AM_MessagePutS64(struct am_message *msg, am_s64 value);
void AM_MessagePutBlob(struct am_message *msg, am_u32 size, unsigned char *blob);
void AM_MessagePutString(struct am_message*, const void *str, am_u32 len);
void AM_MessagePutCString(struct am_message *msg, const void *str);

unsigned char AM_MessageGetU8(struct am_message *msg);
unsigned short AM_MessageGetU16(struct am_message *msg);
am_u32 AM_MessageGetU32(struct am_message *msg);
am_u64 AM_MessageGetU64(struct am_message *msg);
signed char AM_MessageGetS8(struct am_message *msg);
signed short AM_MessageGetS16(struct am_message *msg);
am_s32 AM_MessageGetS32(struct am_message *msg);
am_s64 AM_MessageGetS64(struct am_message *msg);
am_blob AM_MessageGetBlob(struct am_message *msg);
am_string AM_MessageGetString(struct am_message *msg);
int AM_MessagePeekType(const struct am_message *msg);

#ifdef __cplusplus
}
#endif

#endif /* AM_MESSAGE_RW_H */
