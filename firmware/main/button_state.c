#include "button_state.h"
void button_state_init(struct button_state *s, bool down, uint32_t now) {
    *s = (struct button_state){ .raw = down, .stable = down, .armed = !down, .changed = now, .pressed = now };
}
bool button_state_update(struct button_state *s, bool down, uint32_t now) {
    if (down != s->raw) { s->raw = down; s->changed = now; }
    if (s->stable == s->raw || (uint32_t)(now - s->changed) < 30) return false;
    s->stable = s->raw;
    if (s->stable) { s->pressed = now; return false; }
    uint32_t duration = now - s->pressed;
    bool short_press = s->armed && duration >= 80 && duration <= 1500;
    s->armed = true;
    return short_press;
}
