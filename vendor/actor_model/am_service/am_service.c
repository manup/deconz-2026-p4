#include <string.h> /* memcpy */
#include <actor/service.h>
#include <actor/message_rw.h>
#include <u_threads.h>

#define ACTOR_ID_EMPTY      0
#define MAX_ACTORS          64
#define MAX_SUBSCRIPERS     8
#define MAX_RESPONSE_TRACKERS (MAX_ACTORS * 4)
#define MIN_VALID_MESSAGE_SIZE 3 /* must contain at least a u16 type tag */

#define AM_ARRAY_SIZE(x) (sizeof(x) / sizeof(x[0]))

#define AM_FAST

typedef struct
{
    am_actor_id src;
    am_actor_id dst;
} AM_Subscriptions;

typedef struct
{
    am_actor_id src;
    am_actor_id dst;
    am_msg_id rsp_msg_id;
    unsigned short timeout;
    unsigned char tag[2]; /* msg.data 1..2 */
} AM_ResponseTracker;

struct am_message_queue
{
    struct am_message_queue *next; /* pointer to next queue */
    unsigned short id;
    unsigned msg_buf_size;
    unsigned msg_data_size;
    unsigned out_data_size;

    struct am_message *msg_buf;
    unsigned char *msg_data;
    unsigned char out_data[AM_MAX_MESSAGE_SIZE];

    U_Mutex mutex;
    U_Semaphore sema;
    unsigned long counter;

    unsigned msg_rp;
    unsigned msg_wp;
    unsigned msg_data_rp;
    unsigned msg_data_wp;
};

static struct am_api_functions api;
static struct am_message_queue *am_msg_queues = 0;

static U_Thread am_thread;
static int am_shutdown;
static U_Mutex actors_mutex;
static unsigned n_actors;
static am_actor_id actor_ids[MAX_ACTORS];
static struct am_actor *actors[MAX_ACTORS];
static unsigned n_subscriptions;
static AM_Subscriptions actor_subscriptions[MAX_ACTORS * MAX_SUBSCRIPERS];
static unsigned n_response_trackers;
static AM_ResponseTracker response_trackers[MAX_RESPONSE_TRACKERS];

/*
 * api.msg_alloc() returns a message from the free list or allocates
 * a new memory. In both cases the message is put in the msg_alloc_list.
 *
 * api.send_message() removes the message from msg_alloc_list and puts it
 * back in the free list.
 */
struct am_message_alloc
{
    struct am_message_alloc *next;
    struct am_message msg;
    unsigned char data[AM_MAX_MESSAGE_SIZE];
};

static unsigned msg_alloc_count;
static struct am_message_alloc *msg_free_list;
static struct am_message_alloc *msg_alloc_list;

static int AM_SendMessage(struct am_message *msg);
static struct am_message_queue *GetMessageQueueById(unsigned short mq_id);

struct am_api_functions *AM_ApiFunctions(void)
{
    return &api;
}

void AM_ErrorHandler(int error)
{
#if 0

#ifndef NDEBUG
#if _MSC_VER
    __debugbreak();
#elif __GNUC__
    __builtin_trap();
#else
#endif
#endif

#endif /* if 0 */
  (void)error; /* todo application callback */
}

static void AM_Lock(void)
{
    if (U_thread_mutex_lock(&actors_mutex) == 0)
    {
    }
}

static void AM_Unlock(void)
{
    if (U_thread_mutex_unlock(&actors_mutex) == 0)
    {
    }
}

static void AM_LockMessageQueue(struct am_message_queue *mq)
{
    if (U_thread_mutex_lock(&mq->mutex) == 0)
    {
    }
}

static void AM_UnlockMessageQueue(struct am_message_queue *mq)
{
    if (U_thread_mutex_unlock(&mq->mutex) == 0)
    {
    }
}

static void AM_PostMessageQueue(struct am_message_queue *mq)
{
    if (U_thread_semaphore_post(&mq->sema) == 0)
    {
    }
}

static struct am_message *AM_MessageAlloc(void)
{
    struct am_message_alloc *m;

    AM_Lock();

    if (am_shutdown)
    {
        AM_Unlock();
        return 0;
    }

    m = msg_free_list;
    if (m)
    {
        msg_free_list = m->next;

        m->next = msg_alloc_list;
        msg_alloc_list = m;
        AM_MessageInit(&m->msg, sizeof(m->data), &m->data[0]);

        AM_Unlock();
        return &m->msg;
    }

    m = AM_Alloc(sizeof(*m));

    if (m)
    {
        msg_alloc_count++;
        AM_MessageInit(&m->msg, sizeof(m->data), &m->data[0]);
        m->next = msg_alloc_list;
        msg_alloc_list = m;
        AM_Unlock();
        return &m->msg;
    }

    AM_Unlock();
    AM_ErrorHandler(AM_ERROR_MESSAGE_ALLOC);
    return 0;
}

static void AM_MessageRelease(struct am_message *msg)
{
    struct am_message_alloc *m;
    struct am_message_alloc *prev;

    m = msg_alloc_list;
    prev = 0;

    for (;m; m = m->next)
    {
        if (&m->msg == msg)
            break;

        prev = m;
    }

    if (m)
    {
        if (prev)
            prev->next = m->next;
        else
            msg_alloc_list = m->next;

        m->next = msg_free_list;
        msg_free_list = m;
    }
    else
    {
        AM_ErrorHandler(AM_ERROR_MESSAGE_RELEASE);
    }
}

static void AM_MessageRelease1(struct am_message *msg)
{
    AM_Lock();
    AM_MessageRelease(msg);
    AM_Unlock();
}

static unsigned GetActorIndexById(am_actor_id id)
{
    unsigned i;
    unsigned n;

    i = id % MAX_ACTORS;
    for (n = 0; n < MAX_ACTORS; n++)
    {
        if (actor_ids[i] == id)
            return i;

        i = (i + 1) % MAX_ACTORS;
    }

    return MAX_ACTORS;
}

static struct am_message_queue *GetMessageQueueById(unsigned short mq_id)
{
    struct am_message_queue *mq;

    mq = am_msg_queues;

    for (;mq; mq = mq->next)
    {
        if (mq->id == mq_id)
            return mq;
    }

    return 0;
}

static void AM_TrackRequest(const struct am_message *msg)
{
    AM_ResponseTracker *track;

    if (n_response_trackers == MAX_RESPONSE_TRACKERS)
    {
        AM_ErrorHandler(AM_ERROR_RESPONSE_TRACKER_OVERFLOW);
        return;
    }

    track = &response_trackers[n_response_trackers];
    n_response_trackers++;

    track->src = msg->src;
    track->dst = msg->dst;
    track->rsp_msg_id = AM_MESSAGE_ID_MAKE_RESPONSE(msg->id);
    track->tag[0] = msg->data[1];
    track->tag[1] = msg->data[2];
    track->timeout = AM_DEFAULT_RESPONSE_TIMEOUT;
}

static void AM_TrackResponse(const struct am_message *msg)
{

    unsigned i;
    AM_ResponseTracker *track;

    track = 0;
    for (i = 0; i < n_response_trackers; i++)
    {
        track = &response_trackers[i];

        if (track->rsp_msg_id != msg->id)
            continue;
        if (track->src != msg->dst)
            continue;
        if (track->dst != msg->src)
            continue;
        if (track->tag[0] != msg->data[1] || track->tag[1] != msg->data[2])
            continue;

        break;
    }

    if (!track || i == n_response_trackers)
    {
        AM_ErrorHandler(AM_ERROR_RESPONSE_TRACKER_NOT_FOUND);
        return;
    }

    *track = response_trackers[n_response_trackers - 1];
    n_response_trackers--;
}

static int AM_TrackResponseTimeout(unsigned i, unsigned short timeout)
{
    struct am_message *msg;
    AM_ResponseTracker *track;
    AM_ResponseTracker track_copy;

    if (i < n_response_trackers)
    {
        track = &response_trackers[i];

        if (track->timeout > timeout)
        {
            track->timeout -= timeout;
            return 0;
        }

        track_copy = *track; /* prevent race condition */

        AM_Unlock();

        /* emit a artificial timeout message */
        msg = AM_MessageAlloc();

        if (msg)
        {
            msg->dst = track_copy.src;
            msg->src = track_copy.dst;
            msg->id = track_copy.rsp_msg_id;

            AM_MessagePutU16(msg, (am_msg_id)(track_copy.tag[1] << 8 | track_copy.tag[0])); /* tag */
            AM_MessagePutU8(msg, AM_RESPONSE_STATUS_TIMEOUT);

            AM_SendMessage(msg); /* AM_TrackResponse() will do the cleanup */
        }

        AM_Lock();
    }

    return 1;
}

int AM_Subscribe(am_actor_id src, am_actor_id dst)
{
    unsigned i;
    int result;

    result = 0;
    AM_Lock();

    for (i = 0; i < n_subscriptions; i++)
    {
        if (actor_subscriptions[i].src != src)
            continue;

        if (actor_subscriptions[i].dst != dst)
            continue;

        result = 1; /* already subscribed */
        break;
    }

    if (result == 0)
    {
        if (n_subscriptions < AM_ARRAY_SIZE(actor_subscriptions))
        {
            actor_subscriptions[n_subscriptions].src = src;
            actor_subscriptions[n_subscriptions].dst = dst;
            n_subscriptions += 1;
            result = 1;
        }
    }

    AM_Unlock();

    return result;
}

int AM_Unsubscribe(am_actor_id src, am_actor_id dst)
{
    unsigned i;
    int result;

    result = 0;
    AM_Lock();

    for (i = 0; i < n_subscriptions; i++)
    {
        if (actor_subscriptions[i].src != src)
            continue;

        if (actor_subscriptions[i].dst != dst)
            continue;

        actor_subscriptions[i] = actor_subscriptions[n_subscriptions - 1];
        n_subscriptions -= 1;
        result = 1; /* already subscribed */
        break;
    }

    AM_Unlock();

    return result;
}

static int AM_SendMessage(struct am_message *msg)
{
    unsigned i;
    unsigned j;
    unsigned wp_next;
    unsigned wp_data_next;
    unsigned n_dest;
    unsigned n_delivered;
    unsigned src_actor_idx;
    unsigned dst_actor_idx;
    struct am_message_queue *mq;
    struct am_message *mb;
    am_actor_id destinations[MAX_SUBSCRIPERS];

    if (!msg || !msg->data)
    {
        AM_ErrorHandler(AM_ERROR_MESSAGE_INVALID);
        return 0;
    }

    if (msg->status != AM_MSG_STATUS_OK || msg->pos > msg->size || msg->pos < MIN_VALID_MESSAGE_SIZE)
    {
        AM_Lock();
        AM_MessageRelease(msg);
        AM_Unlock();

        AM_ErrorHandler(AM_ERROR_MESSAGE_INVALID);
        return 0;
    }

    if (msg->pos > AM_MAX_MESSAGE_SIZE)
    {
        AM_Lock();
        AM_MessageRelease(msg);
        AM_Unlock();
        AM_ErrorHandler(AM_ERROR_MESSAGE_TOO_LARGE);
        return 0;
    }

    AM_Lock();

    if (am_shutdown)
    {
        AM_MessageRelease(msg);
        AM_Unlock();
        return 0;
    }

    if (AM_MESSAGE_IS_NOTIFY(msg->id) && msg->dst == AM_ACTOR_ID_SUBSCRIBERS)
    {
        src_actor_idx = GetActorIndexById(msg->src);

        if (src_actor_idx == MAX_ACTORS)
        {
            AM_ErrorHandler(AM_ERROR_SEND_UNKNOWN_SRC_ACTOR);
            goto err_unlock;
        }

        n_dest = 0;
        for (i = 0; i < n_subscriptions; i++)
        {
            if (actor_subscriptions[i].src == msg->src)
            {
                destinations[n_dest] = actor_subscriptions[i].dst;
                n_dest += 1;

                if (n_dest == AM_ARRAY_SIZE(destinations))
                    break;
            }
        }
    }
    else
    {
        n_dest = 1;
        destinations[0] = msg->dst;

        if (AM_MESSAGE_IS_REQUEST(msg->id))
        {
            AM_TrackRequest(msg);
        }
        else if (AM_MESSAGE_IS_RESPONSE(msg->id))
        {
            AM_TrackResponse(msg);
        }
    }

    n_delivered = 0;
    for (j = 0; j < n_dest; j++)
    {
        dst_actor_idx = GetActorIndexById(destinations[j]);

        if (dst_actor_idx == MAX_ACTORS)
        {
            AM_ErrorHandler(AM_ERROR_SEND_UNKNOWN_DST_ACTOR);
            continue;
        }

        mq = GetMessageQueueById(actors[dst_actor_idx]->msg_queue_id);
        if (!mq)
        {
            AM_ErrorHandler(AM_ERROR_MESSAGE_QUEUE_UNKNOWN);
            continue;
        }

        AM_LockMessageQueue(mq);
        wp_next = (mq->msg_wp + 1) % mq->msg_buf_size;

        if (mq->msg_rp == wp_next)
        {
            AM_UnlockMessageQueue(mq);
            AM_ErrorHandler(AM_ERROR_MESSAGE_QUEUE_FULL);
            continue; /* queue full */
        }

        wp_data_next = mq->msg_data_wp;
#ifdef AM_FAST
        if ((wp_data_next + msg->pos) % mq->msg_data_size > mq->msg_data_rp)
        {
            memcpy(&mq->msg_data[wp_data_next], &msg->data[0], msg->pos);
            wp_data_next = (wp_data_next + msg->pos) % mq->msg_data_size;
        }
        else
#endif
        {
            for (i = 0; i < msg->pos; i++)
            {
                mq->msg_data[wp_data_next] = msg->data[i];
                wp_data_next = (wp_data_next + 1) % mq->msg_data_size;
                if (wp_data_next == mq->msg_data_rp)
                {
                    AM_UnlockMessageQueue(mq);
                    AM_ErrorHandler(AM_ERROR_MESSAGE_DATA_FULL);
                    break;
                }
            }

            if (i < msg->pos)
                continue; /* there was an error */
        }

        mq->msg_data_wp = wp_data_next;

        mb = &mq->msg_buf[mq->msg_wp];
        mq->msg_wp = wp_next;

        mb->src = msg->src;
        mb->dst = destinations[j];
        mb->id = msg->id;
        mb->size = msg->pos;
        mb->pos = 0;
        mb->data = 0; /* read from circular buffer */
        AM_UnlockMessageQueue(mq);
        AM_PostMessageQueue(mq);
        n_delivered++;
    }

    AM_MessageRelease(msg);
    AM_Unlock();
    /* 0 when a destination's queue was full or unknown, so the sender can hold back and retry */
    return n_delivered == n_dest ? 1 : 0;

err_unlock:
    AM_MessageRelease(msg);
    AM_Unlock();
    return 0;
}

static void am_thread_fn(void *arg)
{
    int run;
    unsigned i;

    (void)arg;

    run = 1;
    for (;;)
    {
        AM_Lock();
        if (am_shutdown)
        {
            run = 0;
        }
        else if (n_response_trackers)
        {
            for (i = 0; i < n_response_trackers; i++)
            {
                /* must break here after a timeout message is sent, since trackers can be changed */
                if (AM_TrackResponseTimeout(i, 100))
                    break;
            }
        }
        AM_Unlock();

        if (run == 0)
            break;

        U_thread_msleep(100);
    }
}

int AM_RegisterActor(struct am_actor *actor)
{
    unsigned i;
    unsigned n;

    AM_Lock();
    i = actor->actor_id % MAX_ACTORS;

    for (n = 0; n < MAX_ACTORS; n++)
    {
        if (actor_ids[i] == actor->actor_id)
        {
            AM_Unlock();
            return 1; /* already registered? */
        }

        if (actor_ids[i] == ACTOR_ID_EMPTY)
        {
            actor_ids[i] = actor->actor_id;
            actors[i] = actor;
            n_actors++;
            AM_Unlock();
            return 1;
        }

        i = (i + 1) % MAX_ACTORS;
    }

    AM_Unlock();
    return 0;
}

int AM_UnregisterActor(struct am_actor *actor)
{
    unsigned i;
    unsigned j;
    unsigned n;

    AM_Lock();
    i = actor->actor_id % MAX_ACTORS;

    for (n = 0; n < MAX_ACTORS; n++)
    {
        if (actor_ids[i] == actor->actor_id)
        {
            actor_ids[i] = ACTOR_ID_EMPTY;
            actors[i] = 0;

            do
            {
                for (j = 0; j < n_subscriptions; j++)
                {
                    if (actor_subscriptions[j].src == actor->actor_id || actor_subscriptions[j].dst == actor->actor_id)
                    {
                        actor_subscriptions[j] = actor_subscriptions[n_subscriptions - 1];
                        n_subscriptions -= 1;
                        j = 0;
                        break;
                    }
                }
            } while (j < n_subscriptions);

            if (n_actors)
                n_actors--;

            AM_Unlock();
            return 1;
        }

        i = (i + 1) % MAX_ACTORS;
    }

    AM_Unlock();
    return 0;
}

int AM_UseMessageQueue(struct am_actor *actor, unsigned short mq_id)
{
    AM_Lock();

    if (GetMessageQueueById(mq_id))
    {
        actor->msg_queue_id = mq_id;
        AM_Unlock();
        return 1;
    }

    AM_Unlock();

    AM_ErrorHandler(AM_ERROR_MESSAGE_QUEUE_UNKNOWN);
    return 0;
}

/* TODO do something useful */
static void AM_HandleMessageCallbackError(struct am_message *msg, enum am_message_callback_status status)
{
    (void)msg;
    (void)status;
}

int AM_Tick(struct am_message_queue *mq)
{
    int result;
    unsigned i;
    struct am_message mb;
    struct am_message out_msg;
    unsigned dst_actor_idx;
    am_message_callback msg_cb;
    int cb_status; /* enum am_message_callback_status */
    unsigned msg_count;
    unsigned tmp_rp;
    unsigned tmp_wp;
    unsigned tmp_msg_buf_size;

    AM_Lock();

    if (am_shutdown)
    {
        AM_Unlock();
        return 0;
    }

    AM_Unlock();

    /* only process as much messages we currently have in the queue */
    msg_count = 0;

    AM_LockMessageQueue(mq);
    tmp_rp = mq->msg_rp;
    tmp_wp = mq->msg_wp;
    tmp_msg_buf_size = mq->msg_buf_size;
    AM_UnlockMessageQueue(mq);

    for (;tmp_rp != tmp_wp;)
    {
        tmp_rp = (tmp_rp + 1) % tmp_msg_buf_size;
        msg_count += 1;
    }

    result = 1;
next:
    if (msg_count == 0)
        return result;

    AM_Lock();
    AM_LockMessageQueue(mq);

    for (;mq->msg_rp != mq->msg_wp && msg_count;)
    {
        msg_count--;
        mb = mq->msg_buf[mq->msg_rp];
        mq->msg_rp = (mq->msg_rp + 1) % tmp_msg_buf_size;

#ifdef AM_FAST
        tmp_rp = (mq->msg_data_rp + mb.size) % mq->msg_data_size;
        if (mq->msg_data_rp < tmp_rp)
        {
            memcpy(&mq->out_data[0], &mq->msg_data[mq->msg_data_rp], mb.size);
            mq->msg_data_rp = tmp_rp;
        }
        else
#endif
        {
            for (i = 0; i < mb.size; i++)
            {
                if (mq->msg_data_rp == mq->msg_data_wp)
                {
                    AM_Unlock();
                    AM_UnlockMessageQueue(mq);
                    AM_ErrorHandler(AM_ERROR_INVALID_MESSAGE_DATA_READ);
                    return 0;
                }

                mq->out_data[i] = mq->msg_data[mq->msg_data_rp];
                mq->msg_data_rp = (mq->msg_data_rp + 1) % mq->msg_data_size;
            }
        }

        AM_MessageInit(&out_msg, mb.size, &mq->out_data[0]);
        dst_actor_idx = GetActorIndexById(mb.dst);
        result++;

        if (dst_actor_idx != MAX_ACTORS)
        {
            mq->counter++;
            msg_cb = actors[dst_actor_idx]->message_callback;
            /* note: if msg_cb is NULL we'd crash but this cannot be. */
            AM_Unlock();
            AM_UnlockMessageQueue(mq);
            out_msg.src = mb.src;
            out_msg.dst = mb.dst;
            out_msg.id = mb.id;
            cb_status = msg_cb(&out_msg);
            if (cb_status > AM_CB_STATUS_OK)
            {
                if (cb_status < AM_CB_STATUS_MAX)
                    AM_HandleMessageCallbackError(&out_msg, (enum am_message_callback_status)cb_status);
            }
            goto next;
        }
        else
        {
            AM_Unlock();
            AM_UnlockMessageQueue(mq);
            AM_ErrorHandler(AM_ERROR_SEND_UNKNOWN_DST_ACTOR);
            goto next;
        }
    }

    AM_Unlock();
    AM_UnlockMessageQueue(mq);

    return result;
}

struct am_message_queue *AM_CreateMessageQueue(unsigned short mq_id, unsigned size)
{
    struct am_message_queue *mq;
    struct am_message_queue **p;

    mq = 0;

    if (size == 0)
        return 0;

    if ((0xFFFFFFFFU / sizeof(struct am_message)) < size)
        return 0; /* unlikely large size, but guard against overflow */

    if ((0xFFFFFFFFU / AM_MAX_MESSAGE_SIZE) < size)
        return 0; /* unlikely large size, but guard against overflow */

    mq = AM_Alloc(sizeof(*mq));
    if (!mq)
        return 0;

    mq->id = mq_id;
    mq->msg_buf_size = size;
    mq->msg_buf = AM_Alloc(mq->msg_buf_size * sizeof(*mq->msg_buf));

    if (!mq->msg_buf)
    {
        AM_Free(mq);
        return 0;
    }

    mq->msg_data_size = size * AM_MAX_MESSAGE_SIZE;
    mq->msg_data = AM_Alloc(mq->msg_data_size);

    if (!mq->msg_data)
    {
        AM_Free(mq->msg_buf);
        AM_Free(mq);
        return 0;
    }

    mq->out_data_size = sizeof(mq->out_data);

    AM_Lock();
    p = &am_msg_queues;

    for (;*p;)
    {
        if ((*p)->id == mq_id) /* already registered*/
        {
            AM_Free(mq->msg_buf);
            AM_Free(mq->msg_data);
            AM_Free(mq);

            AM_ErrorHandler(AM_ERROR_MESSAGE_QUEUE_ALREADY_REGISTERED);
            AM_Unlock();
            return 0;
        }

        p = &(*p)->next;
    }

    *p = mq;
    mq->next = 0;
    mq->msg_rp = 0;
    mq->msg_wp = 0;
    mq->msg_data_rp = 0;
    mq->msg_data_wp = 0;
    mq->counter = 0;
    U_thread_mutex_init(&mq->mutex);
    U_thread_semaphore_init(&mq->sema, 0);

    AM_Unlock();

    return mq;
}

static void AM_FreeMessageQueue(struct am_message_queue *mq)
{
    AM_Free(mq->msg_data);
    AM_Free(mq->msg_buf);
    mq->msg_buf = 0;
    mq->msg_data = 0;
    AM_Free(mq);
}

void AM_WaitMessageQueue(struct am_message_queue *mq)
{
    U_thread_semaphore_wait(&mq->sema);
}

void AM_Init(void)
{
    unsigned i;

    if (U_thread_mutex_init(&actors_mutex) == 0)
    {

    }

    AM_Lock();

    am_shutdown = 0;
    n_actors = 0;
    n_response_trackers = 0;
    n_subscriptions = 0;

    msg_alloc_count = 0;
    msg_free_list = 0;
    msg_alloc_list = 0;

    for (i = 0; i < MAX_ACTORS; i++)
    {
        actors[i] = 0;
        actor_ids[i] = ACTOR_ID_EMPTY;
    }

    api.size = sizeof(api);
    api.version_major = AM_SERVICE_VERSION_MAJOR;
    api.version_minor = AM_SERVICE_VERSION_MINOR;
    api.version_patch = AM_SERVICE_VERSION_PATCH;
    api.send_message = AM_SendMessage;
    api.register_actor = AM_RegisterActor;
    api.unregister_actor = AM_UnregisterActor;
    api.use_message_queue = AM_UseMessageQueue;
    api.subscribe = AM_Subscribe;
    api.unsubscribe = AM_Unsubscribe;

    /* message read/write */
    api.msg_alloc = AM_MessageAlloc;
    api.msg_release = AM_MessageRelease1;
    api.msg_put_u8 = AM_MessagePutU8;
    api.msg_put_u16 = AM_MessagePutU16;
    api.msg_put_u32 = AM_MessagePutU32;
    api.msg_put_u64 = AM_MessagePutU64;
    api.msg_put_blob = AM_MessagePutBlob;
    api.msg_put_s8 = AM_MessagePutS8;
    api.msg_put_s16 = AM_MessagePutS16;
    api.msg_put_s32 = AM_MessagePutS32;
    api.msg_put_s64 = AM_MessagePutS64;
    api.msg_put_string = AM_MessagePutString;
    api.msg_put_cstring = AM_MessagePutCString;
    api.msg_get_u8 = AM_MessageGetU8;
    api.msg_get_u16 = AM_MessageGetU16;
    api.msg_get_u32 = AM_MessageGetU32;
    api.msg_get_u64 = AM_MessageGetU64;
    api.msg_get_s8 = AM_MessageGetS8;
    api.msg_get_s16 = AM_MessageGetS16;
    api.msg_get_s32 = AM_MessageGetS32;
    api.msg_get_s64 = AM_MessageGetS64;
    api.msg_get_blob = AM_MessageGetBlob;
    api.msg_get_string = AM_MessageGetString;
    api.msg_peek_type = AM_MessagePeekType;

    AM_Unlock();

    U_thread_create(&am_thread, am_thread_fn, 0);
}

void AM_Shutdown(void)
{
    struct am_message_queue *mq;

    AM_Lock();
    am_shutdown = 1;
    AM_Unlock();

    mq = am_msg_queues;
    for (;mq; mq = mq->next)
    {
        /* wakeup every waiting thread so they can stop */
        AM_PostMessageQueue(mq);
    }
}

void AM_Destroy(void)
{
    int retry;
    struct am_message_alloc *m;
    struct am_message_queue *mq;

    U_thread_join(&am_thread);

    retry = 100;

    while (msg_alloc_list)
    {
        retry--;
        if (retry == 0)
            break; /* giveup waiting for alloc list to empty */

        U_thread_msleep(3);
    }

    AM_Lock();

    m = msg_free_list;
    for (;m; m = msg_free_list)
    {
        msg_free_list = m->next;
        AM_Free(m);
        if (msg_alloc_count)
            msg_alloc_count--;
    }

    m = msg_alloc_list;
    for (;m; m = msg_alloc_list)
    {
        msg_alloc_list = m->next;
        AM_Free(m);
        if (msg_alloc_count)
            msg_alloc_count--;
    }


    for (;am_msg_queues;)
    {
        mq = am_msg_queues;
        am_msg_queues = mq->next;
        AM_FreeMessageQueue(mq);
    }

    AM_Unlock();

    if (U_thread_mutex_destroy(&actors_mutex) == 0)
    {

    }
}
