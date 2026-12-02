#ifndef GYROSTICK_PULSE_H
#define GYROSTICK_PULSE_H
#include <stdint.h>
#include <stdbool.h>

// Ten *finite* right-stick X pulses per fresh button chord.
// State and time use monotonic milliseconds, not wall-clock time.
// The 10-minute test window starts at the first HID game worker tick.
#define GS_TEST_WINDOW_MS UINT64_C(600000)
#define GS_PULSE_COUNT 10U
#define GS_PULSE_ON_MS UINT64_C(70)
#define GS_PULSE_OFF_MS UINT64_C(70)
#define GS_PULSE_PERIOD_MS (GS_PULSE_ON_MS + GS_PULSE_OFF_MS)
#define GS_PULSE_TOTAL_MS (GS_PULSE_COUNT * GS_PULSE_PERIOD_MS)

typedef struct {
    bool initialized;
    bool expired;
    bool combo_was_down;
    bool burst_active;
    uint64_t deadline_ms;
    uint64_t last_tick_ms;
    uint64_t burst_start_ms;
} GyroStickPulse;

void gyrostick_pulse_tick(GyroStickPulse *s, uint64_t now_ms,
                         bool raw_button_combo_down);
bool gyrostick_pulse_on(const GyroStickPulse *s, uint64_t now_ms);
unsigned gyrostick_pulse_step(const GyroStickPulse *s, uint64_t now_ms);
#endif
