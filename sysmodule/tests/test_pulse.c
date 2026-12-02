#include "../core/pulse.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    GyroStickPulse s={0};
    assert(!gyrostick_pulse_on(&s,0));
    gyrostick_pulse_tick(&s,1000,false);
    assert(s.deadline_ms==601000);
    assert(!gyrostick_pulse_on(&s,1000));
    gyrostick_pulse_tick(&s,2000,true); // press once
    for(unsigned i=0;i<GS_PULSE_COUNT;i++) {
        const uint64_t start=2000+i*GS_PULSE_PERIOD_MS;
        gyrostick_pulse_tick(&s,start,true);
        assert(gyrostick_pulse_on(&s,start));
        assert(gyrostick_pulse_step(&s,start)==i+1);
        gyrostick_pulse_tick(&s,start+GS_PULSE_ON_MS-1,true);
        assert(gyrostick_pulse_on(&s,start+GS_PULSE_ON_MS-1));
        gyrostick_pulse_tick(&s,start+GS_PULSE_ON_MS,true);
        assert(!gyrostick_pulse_on(&s,start+GS_PULSE_ON_MS));
    }
    gyrostick_pulse_tick(&s,2000+GS_PULSE_TOTAL_MS,true);
    assert(!s.burst_active && !gyrostick_pulse_on(&s,2000+GS_PULSE_TOTAL_MS));
    gyrostick_pulse_tick(&s,4000,true); // still held: cannot repeat
    assert(!s.burst_active);
    gyrostick_pulse_tick(&s,4010,false); // release
    gyrostick_pulse_tick(&s,4020,true); // new press
    assert(gyrostick_pulse_on(&s,4020));
    gyrostick_pulse_tick(&s,4040,false); // releasing mid-burst does not abort
    assert(gyrostick_pulse_on(&s,4040));
    gyrostick_pulse_tick(&s,601000,false);
    assert(s.expired && !gyrostick_pulse_on(&s,601000));
    gyrostick_pulse_tick(&s,602000,true);
    assert(!s.burst_active && !gyrostick_pulse_on(&s,602000));
    GyroStickPulse rewind={0};
    gyrostick_pulse_tick(&rewind,1000,true);
    gyrostick_pulse_tick(&rewind,900,false);
    assert(rewind.expired && !gyrostick_pulse_on(&rewind,900));

    puts("PASS: exact ten pulses, 70ms on/off, release-to-rearm, repeat, 10-minute cutoff, clock regression");
    return 0;
}
}
