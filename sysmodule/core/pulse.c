#include "pulse.h"
#include <stddef.h>
#include <stdint.h>

// All state transitions take place on the single HID owner worker thread.
void gyrostick_pulse_tick(GyroStickPulse *s, uint64_t now, bool combo) {
    if(!s) return;
    if(!s->initialized) {
        s->initialized=true;
        s->deadline_ms=now>UINT64_MAX-GS_TEST_WINDOW_MS ?
            UINT64_MAX : now+GS_TEST_WINDOW_MS;
        s->last_tick_ms=now;
    }
    if(now<s->last_tick_ms || now>=s->deadline_ms) {
        s->expired=true;
        s->burst_active=false;
        s->combo_was_down=combo;
        return;
    }
    s->last_tick_ms=now;
    if(s->expired) return;

    const bool pressed=combo && !s->combo_was_down;
    s->combo_was_down=combo;

    if(s->burst_active && now-s->burst_start_ms>=GS_PULSE_TOTAL_MS)
        s->burst_active=false;
    if(pressed && !s->burst_active) {
        s->burst_start_ms=now;
        s->burst_active=true;
    }
}
bool gyrostick_pulse_on(const GyroStickPulse *s,uint64_t now) {
    if(!s || !s->initialized || s->expired || !s->burst_active ||
       now<s->burst_start_ms || now>=s->deadline_ms) return false;
    const uint64_t elapsed=now-s->burst_start_ms;
    if(elapsed>=GS_PULSE_TOTAL_MS) return false;
    return elapsed%GS_PULSE_PERIOD_MS<GS_PULSE_ON_MS;
}
unsigned gyrostick_pulse_step(const GyroStickPulse *s,uint64_t now) {
    if(!gyrostick_pulse_on(s,now)) return 0;
    return (unsigned)((now-s->burst_start_ms)/GS_PULSE_PERIOD_MS)+1;
}
