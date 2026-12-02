#ifndef GYROSTICK_SAFETY_H
#define GYROSTICK_SAFETY_H

#include <stdbool.h>
#include <stdint.h>

// All time values come from a monotonic clock, not the wall clock.
// First tick starts a non-resettable ten-minute test window.
// Activate: ZL+ZR+L+R+MINUS held >=1.5 s.
// Kill (latched): ZL+ZR+L+R+PLUS held >=0.8 s.
// Once killed or expired, reactivation is impossible during this boot.
#define GS_MAX_TEST_MS UINT64_C(600000)
#define GS_ENABLE_HOLD_MS UINT64_C(1500)
#define GS_KILL_HOLD_MS UINT64_C(800)

typedef struct {
    bool started;
    bool active;
    bool expired;
    bool killed;
    uint64_t deadline_ms;
    uint64_t enable_hold_since;
    uint64_t kill_hold_since;
    bool enabling;
    bool killing;
} GyroStickSafety;

// buttons are UNMODIFIED real physical HID buttons, not the intercepted view.
void gyrostick_safety_tick(GyroStickSafety *state, uint64_t now_ms,
                           bool enable_combo, bool kill_combo);
bool gyrostick_safety_allowed(const GyroStickSafety *state);

#endif
