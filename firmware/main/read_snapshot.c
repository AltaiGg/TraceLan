#include "read_snapshot.h"
#include <string.h>

struct read_snapshot_slot *read_snapshot_get(struct read_snapshot_pool *pool, uint16_t connection,
                                             uint16_t attribute, bool fresh)
{
    if (!pool) return NULL;
    struct read_snapshot_slot *slot = NULL;
    struct read_snapshot_slot *oldest = &pool->slots[0];
    for (unsigned i = 0; i < READ_SNAPSHOT_SLOTS; i++) {
        struct read_snapshot_slot *candidate = &pool->slots[i];
        if (candidate->used_at && candidate->connection == connection && candidate->attribute == attribute) {
            slot = candidate;
            break;
        }
        if (candidate->used_at < oldest->used_at) oldest = candidate;
    }
    if (!slot && !fresh) return NULL;
    if (!slot) slot = oldest;
    if (fresh) {
        memset(slot, 0, sizeof(*slot));
        slot->connection = connection;
        slot->attribute = attribute;
    }
    slot->used_at = ++pool->clock;
    return slot;
}

void read_snapshot_release(struct read_snapshot_pool *pool, uint16_t connection)
{
    if (!pool) return;
    for (unsigned i = 0; i < READ_SNAPSHOT_SLOTS; i++) {
        struct read_snapshot_slot *slot = &pool->slots[i];
        if (slot->used_at && slot->connection == connection) memset(slot, 0, sizeof(*slot));
    }
}
