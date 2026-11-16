#ifndef AM_ACTOR_PLUGIN_H
#define AM_ACTOR_PLUGIN_H

#define AM_PLUGIN_API_VERSION_MAJOR 1
#define AM_PLUGIN_API_VERSION_MINOR 1
#define AM_PLUGIN_API_VERSION_PATCH 0

/* Actor model with message passing.

    Dynamic loadable actors are compiled as shared libraries and
    need to define following function:

    struct am_api_functions *am_api = 0;

    #ifdef _WIN32
    __declspec(dllexport)
    #endif
    int am_plugin_init(struct am_api_functions *api)
    {
        am_api = api;
    }

    A plugin can register one or multiple actors.

 */

/* 32-bit actor id
 * The id is unique to a plugin and somewhat human readable.
 */

/* am_actor_id my_id = AM_ACTOR_ID('C', 'O', 'R', 'E') */
#define AM_ACTOR_ID(a,b,c,d) (d << 24 | c << 16 | b << 8 | a)
#define AM_ACTOR_ID_SUBSCRIBERS AM_ACTOR_ID(255U,255U,255U,254U)

#define AM_MESSAGE_IS_COMMON(msgid)   (((msgid) & 0x8000) == 0)
#define AM_MESSAGE_IS_SPECIFIC(msgid) (((msgid) & 0x8000) == 1)
#define AM_MESSAGE_IS_REQUEST(msgid)  (((msgid) & 0x6000) == 0)
#define AM_MESSAGE_IS_RESPONSE(msgid) (((msgid) & 0x6000) == 0x2000)
#define AM_MESSAGE_IS_NOTIFY(msgid)   (((msgid) & 0x6000) == 0x4000)
#define AM_MESSAGE_IDENTIFIER(msgid)  ( (msgid) & 0x0FFF)
#define AM_MESSAGE_ID_MAKE_RESPONSE(msgid) (((msgid) & 0x8FFF) | 0x2000)

#define AM_MESSAGE_ID_COMMON_REQUEST(msgid)     (msgid)
#define AM_MESSAGE_ID_COMMON_RESPONSE(msgid)   ((msgid) | 0x2000)
#define AM_MESSAGE_ID_COMMON_NOTIFY(msgid)     ((msgid) | 0x4000)
#define AM_MESSAGE_ID_SPECIFIC_REQUEST(msgid)  ((msgid) | 0x8000)
#define AM_MESSAGE_ID_SPECIFIC_RESPONSE(msgid) ((msgid) | 0x2000 | 0x8000)
#define AM_MESSAGE_ID_SPECIFIC_NOTIFY(msgid)   ((msgid) | 0x4000 | 0x8000)

#define AM_DATATYPE_UNKNOWN   0
#define AM_DATATYPE_U8       (0 + 1)
#define AM_DATATYPE_U16      (0 + 2)
#define AM_DATATYPE_U32      (0 + 4)
#define AM_DATATYPE_U64      (0 + 8)
#define AM_DATATYPE_S8       (16 + 1)
#define AM_DATATYPE_S16      (16 + 2)
#define AM_DATATYPE_S32      (16 + 4)
#define AM_DATATYPE_S64      (16 + 8)
#define AM_DATATYPE_F32      (32 + 4)
#define AM_DATATYPE_F64      (32 + 8)
#define AM_DATATYPE_BLOB     (48 + 1)
#define AM_DATATYPE_STRING   (48 + 2)

enum am_message_callback_status
{
    AM_CB_STATUS_OK = 0,
    AM_CB_STATUS_UNSUPPORTED = 1,
    AM_CB_STATUS_INVALID = 2,
    AM_CB_STATUS_MESSAGE_ALLOC_FAILED = 3,

    AM_CB_STATUS_MAX = 4
};

/* am_actor_id: 32-bit */

#ifdef _MSC_VER
  typedef unsigned __int32 am_u32;
  typedef signed __int32 am_s32;
  typedef unsigned __int64 am_u64;
  typedef signed __int64 am_s64;
#else /* non MSVC */
#ifdef __LP64__
  typedef unsigned int am_u32;
  typedef signed int am_s32;
#else
  typedef unsigned long am_u32;
  typedef signed long am_s32;
#endif
  typedef unsigned long long am_u64;
  typedef signed long long am_s64;
#endif


typedef struct
{
    am_u32 size;
    unsigned char *data;
} am_blob;

typedef struct
{
    am_u32 size;
    unsigned char *data;
} am_string;

typedef am_u32 am_actor_id;

/* am_msg_id: 16-bit

MESSAGE_ID {
  bit  15     0 common message, 1 actor specific message
  bit  13-14  type: 0 request, 1 response, 2 notification, 3 reserved
  bit  12     reserved
  bits 0-11   message_id: 0 - 4095 (0xFFF)
}

*/
typedef unsigned short am_msg_id;

enum am_message_status
{
    AM_MSG_STATUS_OK = 0,
    AM_MSG_STATUS_ERROR = 1,
    AM_MSG_STATUS_READ_PAST_END = 2,
    AM_MSG_STATUS_NOT_INITIALISED = 3,
    AM_MSG_STATUS_WRONG_TYPE = 4
};

enum am_response_status
{
    AM_RESPONSE_STATUS_OK = 0x00,
    AM_RESPONSE_STATUS_FAIL = 0x01,
    AM_RESPONSE_STATUS_UNSUPPORTED = 0x02,
    AM_RESPONSE_STATUS_NOT_FOUND = 0x03,
    AM_RESPONSE_STATUS_TIMEOUT = 0x04
};

struct am_message
{
    am_actor_id src;
    am_actor_id dst;
    am_msg_id id;
    unsigned short status;
    unsigned short size;
    unsigned short pos;
    unsigned char *data;
};

typedef int (*am_message_callback)(struct am_message *msg);

#define AM_INIT_ACTOR(ptr_actor, actorid, msgcb) \
    do { \
        (ptr_actor)->size = sizeof(*ptr_actor); \
        (ptr_actor)->msg_queue_id = 0; \
        (ptr_actor)->flags = 0; \
        (ptr_actor)->version_major = AM_PLUGIN_API_VERSION_MAJOR; \
        (ptr_actor)->version_minor = AM_PLUGIN_API_VERSION_MINOR; \
        (ptr_actor)->version_patch = AM_PLUGIN_API_VERSION_PATCH; \
        (ptr_actor)->actor_id = (actorid); \
        (ptr_actor)->message_callback = msgcb; \
    } while(0)

/* Use AM_INIT_ACTOR macro to init am_actor struct. */
struct am_actor
{
    unsigned short size;
    unsigned short msg_queue_id;
    unsigned short flags;
    unsigned short version_major;
    unsigned short version_minor;
    unsigned short version_patch;
    am_actor_id actor_id;
    am_message_callback message_callback;
};

/* Important: For stable ABI never change the layout of am_api_functions struct!
   Only appending new fields is allowed. */
struct am_api_functions
{
    unsigned short size;
    unsigned short version_major;
    unsigned short version_minor;
    unsigned short version_patch;
    int (*send_message)(struct am_message *msg); /* 1 when queued for every destination, 0 otherwise */
    int (*register_actor)(struct am_actor*);
    int (*unregister_actor)(struct am_actor*);
    int (*use_message_queue)(struct am_actor*, unsigned short);

    int (*subscribe)(am_actor_id src, am_actor_id dst);
    int (*unsubscribe)(am_actor_id src, am_actor_id dst);

    /* message reader / writer */
    struct am_message *(*msg_alloc)(void);
    void (*msg_release)(struct am_message*);
    void (*msg_put_u8)(struct am_message*, unsigned char);
    void (*msg_put_u16)(struct am_message*, unsigned short);
    void (*msg_put_u32)(struct am_message*, am_u32);
    void (*msg_put_u64)(struct am_message*, am_u64);
    void (*msg_put_blob)(struct am_message*, am_u32, unsigned char*);
    void (*msg_put_s8)(struct am_message*, signed char);
    void (*msg_put_s16)(struct am_message*, short);
    void (*msg_put_s32)(struct am_message*, am_s32);
    void (*msg_put_s64)(struct am_message*, am_s64);
    void (*msg_put_string)(struct am_message*, const void *str, am_u32 len);
    void (*msg_put_cstring)(struct am_message*, const void *str);
    unsigned char (*msg_get_u8)(struct am_message*);
    unsigned short (*msg_get_u16)(struct am_message*);
    am_u32 (*msg_get_u32)(struct am_message*);
    am_u64 (*msg_get_u64)(struct am_message*);
    signed char (*msg_get_s8)(struct am_message*);
    signed short (*msg_get_s16)(struct am_message*);
    am_s32 (*msg_get_s32)(struct am_message*);
    am_s64 (*msg_get_s64)(struct am_message*);
    am_blob (*msg_get_blob)(struct am_message*);
    am_string (*msg_get_string)(struct am_message*);
    int (*msg_peek_type)(const struct am_message*);
};

#endif /* AM_ACTOR_PLUGIN_H */
