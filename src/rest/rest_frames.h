/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_FRAMES_H
#define REST_FRAMES_H

/* The APS frame events of legacy's stream, p4's own and a draft for comment
   (docs/internal/network-map-plan.md): a socket asks for them with {"aps": true}, and
   only it gets them, at most REST_FRAMES_PER_S a second, the rest dropped and counted.
   Pure; the caller's struct. */

#include <stdint.h>
#include "core_frames.h"
#include "dc_str.h"
#include "json_out.h"

#define REST_KIND_FRAMES 0x01u          /* a socket's kind of event: the frames (http_msg.h) */
#define REST_FRAMES_MAX 16u             /* waiting for the next event's place */
#define REST_FRAMES_PER_S 20u
#define REST_FRAMES_STALE_MS 2000u      /* one waiting longer is dropped: a map shows what goes on now */
#define REST_FRAMES_TEXT_MAX 256u       /* one event's JSON */

typedef struct RestFrames
{
    uint32_t head;
    uint32_t count;
    CoreFrame frames[REST_FRAMES_MAX];
    uint32_t keptMs[REST_FRAMES_MAX];   /* when each was kept: a frame sent is told at its confirm, long after */
    uint32_t windowMs;                  /* the second the rate is counted in began */
    uint32_t inWindow;
    uint32_t dropped;                   /* past the rate, the room, or stale */
} RestFrames;

void RestFrames_Init(RestFrames *frames);

/* frame kept for its event at nowMs; 0 when dropped: past the rate, or no room. */
int RestFrames_Add(RestFrames *frames, const CoreFrame *frame, uint32_t nowMs);

/* The oldest kept no longer than REST_FRAMES_STALE_MS before nowMs, the stale ones
   dropped; 0 when none waits. */
const CoreFrame *RestFrames_Oldest(RestFrames *frames, uint32_t nowMs);
void RestFrames_Pop(RestFrames *frames);

/* frame's event: {"at": ms since startMs, "cluster", "dst", "e": "aps_ind" (received) or
   "aps_req" (sent), "group", "lqi" or "ok", "profile", "src", "t": "event"}, addresses and
   ids in hex; group only when it is one's. */
void RestFrames_Event(const CoreFrame *frame, uint32_t startMs, JsonOut *out);

/* A socket's command, {"aps": true} or {"aps": false}: 1 and the socket's kinds; 0 for
   any other text. */
int RestFrames_Command(DcStr text, uint8_t *kinds);

#endif /* REST_FRAMES_H */
