#pragma once
#include <stdbool.h>
#include <stdint.h>

#define READ_SNAPSHOT_SLOTS 12
#define READ_SNAPSHOT_CAPACITY 513

struct read_snapshot_slot {
    uint64_t used_at;
    uint16_t connection;
    uint16_t attribute;
    int length;
    char value[READ_SNAPSHOT_CAPACITY];
};

struct read_snapshot_pool {
    uint64_t clock;
    struct read_snapshot_slot slots[READ_SNAPSHOT_SLOTS];
};

/* Host event queue only. An evicted continuation must restart from offset zero. */
struct read_snapshot_slot *read_snapshot_get(struct read_snapshot_pool *pool, uint16_t connection,
                                             uint16_t attribute, bool fresh);
void read_snapshot_release(struct read_snapshot_pool *pool, uint16_t connection);
