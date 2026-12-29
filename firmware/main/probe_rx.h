#pragma once
#include "probe_frame.h"
struct probe_rx { uint8_t data[PROBE_PAYLOAD_MAX+5]; size_t used,expected; uint64_t started_ms; bool ready; };
void probe_rx_reset(struct probe_rx *state);
/* 1 complete frame, 0 need more, -1 invalid, -2 timed out/clock changed.
 * View lives until next feed/reset. Caller must dispatch before feeding again.
 * consumed allows caller to process several frames in one transport write. */
int probe_rx_feed(struct probe_rx *state,const uint8_t *data,size_t length,uint64_t now_ms,size_t *consumed,struct probe_frame *out);
