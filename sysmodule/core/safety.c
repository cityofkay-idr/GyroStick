#include "safety.h"
#include <stddef.h>

void gyrostick_safety_tick(GyroStickSafety *s, uint64_t now,
                           bool enable_combo, bool kill_combo) {
    if (!s) return;
    if (!s->started) {
        s->started=true;
        s->deadline_ms=now > UINT64_MAX-GS_MAX_TEST_MS ? UINT64_MAX : now+GS_MAX_TEST_MS;
    }
    // Timer is sticky. Neither changing game nor holding enable can reset it.
    if (now>=s->deadline_ms) {
        s->expired=true;
        s->active=false;
    }
    if (s->expired || s->killed) return;
    // Prioritize kill over enable. Treat a broken/overlapping combination as kill.
    if (kill_combo) {
        if (!s->killing) {s->killing=true;s->kill_hold_since=now;}
        if (now>=s->kill_hold_since && now-s->kill_hold_since>=GS_KILL_HOLD_MS) {
            s->killed=true;
            s->active=false;
        }
        s->enabling=false;
        return;
    }
    s->killing=false;
    if (enable_combo) {
        if (!s->enabling) {s->enabling=true;s->enable_hold_since=now;}
        if (now>=s->enable_hold_since && now-s->enable_hold_since>=GS_ENABLE_HOLD_MS)
            s->active=true;
    } else s->enabling=false;
}

bool gyrostick_safety_allowed(const GyroStickSafety *s) {
    return s && s->started && s->active && !s->killed && !s->expired;
}
