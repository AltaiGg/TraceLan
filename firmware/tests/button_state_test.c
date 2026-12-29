#include "button_state.h"
#include <assert.h>
#include <stdio.h>
static bool edge(struct button_state *s, bool down, uint32_t now) {
    assert(!button_state_update(s, down, now));
    assert(!button_state_update(s, down, now + 29));
    return button_state_update(s, down, now + 30);
}
int main(void) {
    struct button_state s;
    button_state_init(&s, false, 0);
    assert(!edge(&s, true, 100));
    assert(edge(&s, false, 200));
    assert(!button_state_update(&s, false, 1000));
    // A held BOOT at application start must not switch the hotspot on release.
    button_state_init(&s, true, 0);
    assert(!edge(&s, false, 200));
    assert(!edge(&s, true, 500)); assert(edge(&s, false, 600));
    // Long holds, contact bounce, and very brief accidental presses do nothing.
    assert(!edge(&s, true, 1000)); assert(!edge(&s, false, 3000));
    assert(!button_state_update(&s, true, 3500));
    assert(!button_state_update(&s, false, 3510));
    assert(!button_state_update(&s, false, 3600));
    assert(!edge(&s, true, 4000)); assert(!edge(&s, false, 4040));
    // Millisecond rollover uses unsigned elapsed time.
    button_state_init(&s, false, UINT32_MAX - 200);
    assert(!edge(&s, true, UINT32_MAX - 100));
    assert(edge(&s, false, 20));
    puts("PASS: short press once, startup hold ignored, debounce, long/brief press ignored, millisecond rollover");
}
