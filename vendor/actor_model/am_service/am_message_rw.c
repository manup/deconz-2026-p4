#include "actor/message_rw.h"

#define MSG_DT_U8      0xcc
#define MSG_DT_U16     0xcd
#define MSG_DT_U32     0xce
#define MSG_DT_U64     0xcf
#define MSG_DT_BLOB    0xc5
#define MSG_DT_S8      0xd0
#define MSG_DT_S16     0xd1
#define MSG_DT_S32     0xd2
#define MSG_DT_S64     0xd3
#define MSG_DT_STR8    0xd9
#define MSG_DT_STR16   0xda
#define MSG_DT_STR32   0xdb

static int AM_MessageVerifyWrite(struct am_message *msg, unsigned size)
{
    if (msg->status != AM_MSG_STATUS_OK)
        return 0;

    if (!msg->data)
    {
        msg->status = AM_MSG_STATUS_ERROR;
        return 0;
    }

    if ((msg->pos + size) > msg->size)
    {
        msg->status = AM_MSG_STATUS_ERROR;
        return 0;
    }

    return 1;
}

static int AM_MessageVerifyRead(struct am_message *msg, unsigned size)
{
    if (msg->status != AM_MSG_STATUS_OK)
        return 0;

    if (!msg->data)
    {
        msg->status = AM_MSG_STATUS_NOT_INITIALISED;
        return 0;
    }

    if (msg->size <= msg->pos)
    {
        msg->status = AM_MSG_STATUS_READ_PAST_END;
        return 0;
    }

    if ((msg->size - msg->pos) < size)
    {
        msg->status = AM_MSG_STATUS_READ_PAST_END;
        return 0;
    }

    return 1;
}

void AM_MessageInit(struct am_message *msg, am_u32 size, unsigned char *buf)
{
    msg->pos = 0;
    msg->src = 0;
    msg->dst = 0;
    msg->id = 0;

    if (size == 0 || buf == 0 || size > 0xFFFF)
    {
        msg->status = AM_MSG_STATUS_ERROR;
        msg->data = 0;
        msg->size = 0;
    }
    else
    {
        msg->status = AM_MSG_STATUS_OK;
        msg->data = buf;
        msg->size = (unsigned short)size;
    }
}

void AM_MessagePutU8(struct am_message *msg, unsigned char value)
{
    if (AM_MessageVerifyWrite(msg, 2))
    {
        msg->data[msg->pos++] = MSG_DT_U8;
        msg->data[msg->pos++] = value;
    }
}

void AM_MessagePutU16(struct am_message *msg, unsigned short value)
{
    if (AM_MessageVerifyWrite(msg, 3))
    {
        msg->data[msg->pos++] = MSG_DT_U16;
        msg->data[msg->pos++] = (unsigned char)(value >> 0);
        msg->data[msg->pos++] = (unsigned char)(value >> 8);
    }
}

void AM_MessagePutU32(struct am_message *msg, am_u32 value)
{
    if (AM_MessageVerifyWrite(msg, 5))
    {
        msg->data[msg->pos++] = MSG_DT_U32;
        msg->data[msg->pos++] = (unsigned char)(value >> 0);
        msg->data[msg->pos++] = (unsigned char)(value >> 8);
        msg->data[msg->pos++] = (unsigned char)(value >> 16);
        msg->data[msg->pos++] = (unsigned char)(value >> 24);
    }
}

void AM_MessagePutU64(struct am_message *msg, am_u64 value)
{
    if (AM_MessageVerifyWrite(msg, 9))
    {
        msg->data[msg->pos++] = MSG_DT_U64;
        msg->data[msg->pos++] = (unsigned char)(value >> 0);
        msg->data[msg->pos++] = (unsigned char)(value >> 8);
        msg->data[msg->pos++] = (unsigned char)(value >> 16);
        msg->data[msg->pos++] = (unsigned char)(value >> 24);
        msg->data[msg->pos++] = (unsigned char)(value >> 32);
        msg->data[msg->pos++] = (unsigned char)(value >> 40);
        msg->data[msg->pos++] = (unsigned char)(value >> 48);
        msg->data[msg->pos++] = (unsigned char)(value >> 56);
    }
}

void AM_MessagePutS8(struct am_message *msg, signed char value)
{
    if (AM_MessageVerifyWrite(msg, 2))
    {
        msg->data[msg->pos++] = MSG_DT_S8;
        msg->data[msg->pos++] = (unsigned char)value;
    }
}

void AM_MessagePutS16(struct am_message *msg, signed short value)
{
    unsigned short uval;

    if (AM_MessageVerifyWrite(msg, 3))
    {
        uval = (unsigned short)value; /* two's complement */
        msg->data[msg->pos++] = MSG_DT_S16;
        msg->data[msg->pos++] = (unsigned char)(uval >> 0);
        msg->data[msg->pos++] = (unsigned char)(uval >> 8);
    }
}

void AM_MessagePutS32(struct am_message *msg, am_s32 value)
{
    am_u32 uval;

    if (AM_MessageVerifyWrite(msg, 5))
    {
        uval = (am_u32)value; /* two's complement */
        msg->data[msg->pos++] = MSG_DT_S32;
        msg->data[msg->pos++] = (unsigned char)(uval >> 0);
        msg->data[msg->pos++] = (unsigned char)(uval >> 8);
        msg->data[msg->pos++] = (unsigned char)(uval >> 16);
        msg->data[msg->pos++] = (unsigned char)(uval >> 24);
    }
}

void AM_MessagePutS64(struct am_message *msg, am_s64 value)
{
    am_u64 uval;

    if (AM_MessageVerifyWrite(msg, 9))
    {
        uval = (am_u64)value; /* two's complement */
        msg->data[msg->pos++] = MSG_DT_S64;
        msg->data[msg->pos++] = (unsigned char)(uval >> 0);
        msg->data[msg->pos++] = (unsigned char)(uval >> 8);
        msg->data[msg->pos++] = (unsigned char)(uval >> 16);
        msg->data[msg->pos++] = (unsigned char)(uval >> 24);
        msg->data[msg->pos++] = (unsigned char)(uval >> 32);
        msg->data[msg->pos++] = (unsigned char)(uval >> 40);
        msg->data[msg->pos++] = (unsigned char)(uval >> 48);
        msg->data[msg->pos++] = (unsigned char)(uval >> 56);
    }
}

/* Unsigned LEB128 encode value.
   \returns number of bytes encoded, or 0 if not enough memory.
 */
unsigned AM_Put_ULEB128(am_u64 value, unsigned char *out, unsigned outsize)
{
    unsigned result;
    unsigned char byte;

    result = 0;
    do {
        if (outsize == 0)
            return 0;

        byte = value & 0x7F; /* low-order 7 bits of value */
        value >>= 7;

        if (value != 0) /* more bytes to come */
            byte |= 0x80;

        out[result++] = byte;
        outsize -= 1;
    } while (value != 0);

    /* assert(result > 0) */
    if (value != 0)
        return 0; /* not enough memory */

    return result;
}

unsigned AM_Get_ULEB128(am_u64 *value, unsigned char *in, unsigned insize)
{
    unsigned result;
    am_u64 byte;
    am_u32 shift;

    *value = 0;
    shift = 0;
    result = 0;
    byte = 0;

    for (;insize; insize--, result++)
    {
        byte = *in++;
        *value |= (byte & 0x7F) << shift;
        if ((byte & 0x80) == 0)
            break;
        shift += 7;
    }

    if (byte & 0x80)
        return 0; /* incomplete value */

    return result;
}

void AM_MessagePutBlob(struct am_message *msg, am_u32 size, unsigned char *blob)
{
    if (size <= 0xFFFF)
    {
        if (AM_MessageVerifyWrite(msg, 1 + 2 + size))
        {
            msg->data[msg->pos++] = MSG_DT_BLOB;
            msg->data[msg->pos++] = (size >> 0) & 0xFF;
            msg->data[msg->pos++] = (size >> 8) & 0xFF;

            for (;size; size--)
                msg->data[msg->pos++] = *blob++;
        }
    }
    else
    {
        if (msg->status == AM_MSG_STATUS_OK)
            msg->status = AM_MSG_STATUS_ERROR;
    }
}

void AM_MessagePutString(struct am_message *msg, const void *str, am_u32 len)
{
    const unsigned char *p;

    if (!str)
    {
        if (msg->status == AM_MSG_STATUS_OK)
            msg->status = AM_MSG_STATUS_ERROR;

        return;
    }

    p = str;

    /* fixstr 0xa0 - 0xbf */
    if (len <= 31)
    {
        if (AM_MessageVerifyWrite(msg, 1 + len))
        {
            msg->data[msg->pos++] = 0xa0 + (unsigned char)len;
            for (;len; len--)
                msg->data[msg->pos++] = *p++;
        }

        return;
    }
    else if (len <= 255)
    {
        if (AM_MessageVerifyWrite(msg, 1 + 1 + len))
        {
            msg->data[msg->pos++] = MSG_DT_STR8;
            msg->data[msg->pos++] = (unsigned char)len;

            for (;len; len--)
                msg->data[msg->pos++] = *p++;
        }

        return;
    }
    else if (len <= 0xFFFF)
    {
        if (AM_MessageVerifyWrite(msg, 1 + 2 + len))
        {
            msg->data[msg->pos++] = MSG_DT_STR16;
            msg->data[msg->pos++] = (unsigned char)(len >> 0);
            msg->data[msg->pos++] = (unsigned char)(len >> 8);

            for (;len; len--)
                msg->data[msg->pos++] = *p++;
        }

        return;
    }
    else if (len <= 0xFFFFFFFF)
    {
        if (AM_MessageVerifyWrite(msg, 1 + 4 + len))
        {
            msg->data[msg->pos++] = MSG_DT_STR32;
            msg->data[msg->pos++] = (unsigned char)(len >> 0);
            msg->data[msg->pos++] = (unsigned char)(len >> 8);
            msg->data[msg->pos++] = (unsigned char)(len >> 16);
            msg->data[msg->pos++] = (unsigned char)(len >> 24);

            for (;len; len--)
                msg->data[msg->pos++] = *p++;
        }

        return;
    }
}

void AM_MessagePutCString(struct am_message *msg, const void *str)
{
    am_u32 len;
    const unsigned char *p;

    if (!str)
    {
        if (msg->status == AM_MSG_STATUS_OK)
            msg->status = AM_MSG_STATUS_ERROR;

        return;
    }

    len = 0;
    p = str;

    for (;p[len]; len++)
    {}

    AM_MessagePutString(msg, str, len);
}

unsigned char AM_MessageGetU8(struct am_message *msg)
{
    unsigned char result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 2))
    {
        if (msg->data[msg->pos] != MSG_DT_U8)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = msg->data[msg->pos];
        msg->pos += 1;
    }

    return result;
}

unsigned short AM_MessageGetU16(struct am_message *msg)
{
    unsigned short result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 3))
    {
        if (msg->data[msg->pos] != MSG_DT_U16)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = msg->data[msg->pos + 1];
        result <<= 8;
        result |= msg->data[msg->pos];
        msg->pos += 2;
    }

    return result;
}

am_u32 AM_MessageGetU32(struct am_message *msg)
{
    am_u32 result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 5))
    {
        if (msg->data[msg->pos] != MSG_DT_U32)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = msg->data[msg->pos + 3];
        result <<= 8;
        result |= msg->data[msg->pos + 2];
        result <<= 8;
        result |= msg->data[msg->pos + 1];
        result <<= 8;
        result |= msg->data[msg->pos + 0];
        msg->pos += 4;
    }

    return result;
}

am_u64 AM_MessageGetU64(struct am_message *msg)
{
    am_u64 result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 9))
    {
        if (msg->data[msg->pos] != MSG_DT_U64)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = msg->data[msg->pos + 7];
        result <<= 8;
        result |= msg->data[msg->pos + 6];
        result <<= 8;
        result |= msg->data[msg->pos + 5];
        result <<= 8;
        result |= msg->data[msg->pos + 4];
        result <<= 8;
        result |= msg->data[msg->pos + 3];
        result <<= 8;
        result |= msg->data[msg->pos + 2];
        result <<= 8;
        result |= msg->data[msg->pos + 1];
        result <<= 8;
        result |= msg->data[msg->pos + 0];
        msg->pos += 8;
    }

    return result;
}

signed char AM_MessageGetS8(struct am_message *msg)
{
    signed char result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 2))
    {
        if (msg->data[msg->pos] != MSG_DT_S8)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = (signed char)msg->data[msg->pos];
        msg->pos += 1;
    }

    return result;
}

signed short AM_MessageGetS16(struct am_message *msg)
{
    signed short result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 3))
    {
        if (msg->data[msg->pos] != MSG_DT_S16)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = msg->data[msg->pos + 1];
        result <<= 8;
        result |= msg->data[msg->pos];
        msg->pos += 2;
    }

    return result;
}

am_s32 AM_MessageGetS32(struct am_message *msg)
{
    am_s32 result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 5))
    {
        if (msg->data[msg->pos] != MSG_DT_S32)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = msg->data[msg->pos + 3];
        result <<= 8;
        result |= msg->data[msg->pos + 2];
        result <<= 8;
        result |= msg->data[msg->pos + 1];
        result <<= 8;
        result |= msg->data[msg->pos + 0];
        msg->pos += 4;
    }

    return result;
}

am_s64 AM_MessageGetS64(struct am_message *msg)
{
    am_s64 result;
    result = 0;

    if (AM_MessageVerifyRead(msg, 9))
    {
        if (msg->data[msg->pos] != MSG_DT_S64)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;
        result = msg->data[msg->pos + 7];
        result <<= 8;
        result |= msg->data[msg->pos + 6];
        result <<= 8;
        result |= msg->data[msg->pos + 5];
        result <<= 8;
        result |= msg->data[msg->pos + 4];
        result <<= 8;
        result |= msg->data[msg->pos + 3];
        result <<= 8;
        result |= msg->data[msg->pos + 2];
        result <<= 8;
        result |= msg->data[msg->pos + 1];
        result <<= 8;
        result |= msg->data[msg->pos + 0];
        msg->pos += 8;
    }

    return result;
}

am_blob AM_MessageGetBlob(struct am_message *msg)
{
    am_blob result;
    am_u32 size;

    result.size = 0;
    result.data = 0;

    if (AM_MessageVerifyRead(msg, 3))
    {
        if (msg->data[msg->pos] != MSG_DT_BLOB)
        {
            msg->status = AM_MSG_STATUS_WRONG_TYPE;
            return result;
        }

        msg->pos += 1;

        size = msg->data[msg->pos + 1];
        size <<= 8;
        size |= msg->data[msg->pos];
        msg->pos += 2;

        if (AM_MessageVerifyRead(msg, size))
        {
            result.size = size;
            if (result.size)
            {
                result.data = &msg->data[msg->pos];
                msg->pos += (unsigned short)size;
            }
        }
    }

    return result;
}

am_string AM_MessageGetString(struct am_message *msg)
{
    am_u32 size;
    am_string result;

    result.size = 0;
    result.data = 0;

    /* TODO a small state machine would be better here */

    if (AM_MessageVerifyRead(msg, 1))
    {
        size = msg->data[msg->pos++];

        if (size >= 0xa0 && size <= 0xbf)
        {
            size -= 0xa0;

            if (AM_MessageVerifyRead(msg, size))
            {
                result.size = size;
                result.data = &msg->data[msg->pos];
                msg->pos += (unsigned short)size;
            }
            return result;
        }
        else if (size == MSG_DT_STR8)
        {
            if (AM_MessageVerifyRead(msg, 1))
            {
                size = msg->data[msg->pos++];

                if (AM_MessageVerifyRead(msg, size))
                {
                    result.size = size;
                    result.data = &msg->data[msg->pos];
                    msg->pos += (unsigned short)size;
                }
            }
            return result;
        }
        else if (size == MSG_DT_STR16)
        {
            if (AM_MessageVerifyRead(msg, 2))
            {
                size = msg->data[msg->pos + 1];
                size <<= 8;
                size |= msg->data[msg->pos + 0];
                msg->pos += 2;

                if (AM_MessageVerifyRead(msg, size))
                {
                    result.size = size;
                    result.data = &msg->data[msg->pos];
                    msg->pos += (unsigned short)size;
                }
            }
            return result;
        }
        else if (size == MSG_DT_STR32)
        {
            if (AM_MessageVerifyRead(msg, 4))
            {
                size = msg->data[msg->pos + 3];
                size <<= 8;
                size |= msg->data[msg->pos + 2];
                size <<= 8;
                size |= msg->data[msg->pos + 1];
                size <<= 8;
                size |= msg->data[msg->pos + 0];
                msg->pos += 4;

                if (AM_MessageVerifyRead(msg, size))
                {
                    result.size = size;
                    result.data = &msg->data[msg->pos];
                    msg->pos += (unsigned short)size;
                }
            }
            return result;
        }
    }

    if (msg->status == AM_MSG_STATUS_OK)
        msg->status = AM_MSG_STATUS_WRONG_TYPE;

    return result;
}

/* Maps internal to external representation */
int AM_MessagePeekType(const struct am_message *msg)
{
    unsigned char mtype;
    unsigned char type;

    type = AM_DATATYPE_UNKNOWN;

    if (msg->pos < msg->size)
    {
        mtype = msg->data[msg->pos];
        switch (mtype)
        {
            case MSG_DT_U8:    type = AM_DATATYPE_U8; break;
            case MSG_DT_U16:   type = AM_DATATYPE_U16; break;
            case MSG_DT_U32:   type = AM_DATATYPE_U32; break;
            case MSG_DT_U64:   type = AM_DATATYPE_U64; break;
            case MSG_DT_S8:    type = AM_DATATYPE_S8; break;
            case MSG_DT_S16:   type = AM_DATATYPE_S16; break;
            case MSG_DT_S32:   type = AM_DATATYPE_S32; break;
            case MSG_DT_S64:   type = AM_DATATYPE_S64; break;
            case MSG_DT_STR8:  /* fall through */
            case MSG_DT_STR16: /* fall through */
            case MSG_DT_STR32: type = AM_DATATYPE_STRING; break;
            case MSG_DT_BLOB:  type = AM_DATATYPE_BLOB; break;
            default:
            {
                if (mtype >= 0xa0 && mtype <= 0xbf) /* inline small string */
                    type = AM_DATATYPE_STRING;
            }
                break;
        }
    }

    return type;
}
