#ifndef AM_ACTOR_SERVICE_H
#define AM_ACTOR_SERVICE_H

#include <actor/plugin.h>

struct am_message_queue;

typedef enum
{
    AM_ERROR_INVALID_MESSAGE_DATA_READ = 40,
    AM_ERROR_MESSAGE_DATA_FULL = 41,
    AM_ERROR_MESSAGE_QUEUE_FULL = 42,
    AM_ERROR_MESSAGE_QUEUE_ALREADY_REGISTERED = 43,
    AM_ERROR_MESSAGE_TOO_LARGE = 44,
    AM_ERROR_MESSAGE_QUEUE_UNKNOWN = 45,
    AM_ERROR_MESSAGE_INVALID = 46,
    AM_ERROR_SEND_UNKNOWN_SRC_ACTOR = 47,
    AM_ERROR_SEND_UNKNOWN_DST_ACTOR = 48,
    AM_ERROR_MESSAGE_ALLOC = 49,
    AM_ERROR_MESSAGE_RELEASE = 50,
    AM_ERROR_RESPONSE_TRACKER_OVERFLOW = 51,
    AM_ERROR_RESPONSE_TRACKER_NOT_FOUND = 52
} AM_StatusCode;

#ifndef AM_MAX_MESSAGE_SIZE
  #define AM_MAX_MESSAGE_SIZE    4096
#endif

#ifndef AM_DEFAULT_RESPONSE_TIMEOUT
  #define AM_DEFAULT_RESPONSE_TIMEOUT 400
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * AM_Alloc and AM_Free must be defined by the application.
 */
void *AM_Alloc(unsigned long);
void AM_Free(void*);

void AM_Init(void);
void AM_Shutdown(void);
void AM_Destroy(void);
void AM_ErrorHandler(int error);
int AM_RegisterActor(struct am_actor *actor);
int AM_UnregisterActor(struct am_actor *actor);
int AM_Subscribe(am_actor_id src, am_actor_id dst);
int AM_Unsubscribe(am_actor_id src, am_actor_id dst);
int AM_Tick(struct am_message_queue *mq);
void AM_WaitMessageQueue(struct am_message_queue *mq);
struct am_message_queue *AM_CreateMessageQueue(unsigned short id, unsigned size);

struct am_api_functions *AM_ApiFunctions(void);

#ifdef __cplusplus
}
#endif

#endif /* AM_ACTOR_SERVICE_H */
