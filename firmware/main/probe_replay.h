#pragma once
#include "probe_frame.h"
/* Stop-and-wait replay guard. Cache is scoped to one authenticated connection.
 * Only the most recently completed request is retained; next SEQ must increment
 * modulo 256. Delayed older requests cannot execute as new work.
 * Caller retains its encoded response until another request is committed. */
struct probe_replay { uint8_t data[PROBE_PAYLOAD_MAX+5]; size_t length; bool valid; };
void probe_replay_reset(struct probe_replay *state);
/* 0 new, 1 identical retransmission, -1 same SEQ with changed content/invalid input. */
int probe_replay_check(const struct probe_replay *state,const uint8_t *request,size_t length);
int probe_replay_commit(struct probe_replay *state,const uint8_t *request,size_t length);
