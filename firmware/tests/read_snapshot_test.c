#include "read_snapshot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    struct read_snapshot_pool pool = {0};
    assert(!read_snapshot_get(&pool, 1, 10, false));
    struct read_snapshot_slot *first = read_snapshot_get(&pool, 1, 10, true);
    strcpy(first->value, "connection one");
    struct read_snapshot_slot *other = read_snapshot_get(&pool, 2, 10, true);
    strcpy(other->value, "connection two");
    struct read_snapshot_slot *second = read_snapshot_get(&pool, 1, 11, true);
    strcpy(second->value, "different attribute");
    assert(read_snapshot_get(&pool, 1, 10, false) == first);
    assert(!strcmp(first->value, "connection one"));
    assert(!read_snapshot_get(&pool, 2, 11, false));

    for (unsigned i = 3; i < READ_SNAPSHOT_SLOTS; i++) {
        assert(read_snapshot_get(&pool, 3, i, true));
    }
    assert(read_snapshot_get(&pool, 3, 99, true) == other);
    assert(!read_snapshot_get(&pool, 2, 10, false));
    assert(!strcmp(read_snapshot_get(&pool, 1, 10, false)->value, "connection one"));
    assert(read_snapshot_get(&pool, 1, 10, true) == first && !first->value[0]);
    read_snapshot_release(&pool, 1);
    assert(!read_snapshot_get(&pool, 1, 10, false));
    assert(!read_snapshot_get(&pool, 1, 11, false));
    assert(read_snapshot_get(&pool, 3, 99, false));
    assert(read_snapshot_get(&pool, 1, 10, true)->value[0] == 0);

    puts("PASS: long-read cache isolates connections and attributes, rejects evicted continuations and clears disconnect slots");
}
