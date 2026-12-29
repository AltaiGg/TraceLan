#pragma once
#include <stdbool.h>
struct mtu_search { unsigned passed,failed,current,retries; bool done,inconclusive,capped,inconsistent; };
void mtu_search_init(struct mtu_search *state);
/* verdict: 1 exact Echo, 2 explicit fragmentation-needed, 0 timeout, other = inconclusive error. */
void mtu_search_result(struct mtu_search *state,unsigned verdict);
