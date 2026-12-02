#include "../core/safety.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    GyroStickSafety s={0};
    assert(!gyrostick_safety_allowed(&s));
    gyrostick_safety_tick(&s,1000,false,false);
    assert(!gyrostick_safety_allowed(&s));
    assert(s.deadline_ms==601000);
    gyrostick_safety_tick(&s,2000,true,false);
    gyrostick_safety_tick(&s,3499,true,false);
    assert(!gyrostick_safety_allowed(&s));
    gyrostick_safety_tick(&s,3500,true,false);
    assert(gyrostick_safety_allowed(&s));
    // Kill requires consecutive physical button hold, not an old timestamp.
    gyrostick_safety_tick(&s,4000,false,true);
    gyrostick_safety_tick(&s,4400,false,false);
    gyrostick_safety_tick(&s,5000,false,true);
    gyrostick_safety_tick(&s,5799,false,true);
    assert(gyrostick_safety_allowed(&s));
    gyrostick_safety_tick(&s,5800,false,true);
    assert(s.killed && !gyrostick_safety_allowed(&s));
    gyrostick_safety_tick(&s,7000,true,false);
    gyrostick_safety_tick(&s,11000,true,false);
    assert(!gyrostick_safety_allowed(&s)); // latched until reboot
    GyroStickSafety t={0};
    gyrostick_safety_tick(&t,100,true,false);
    gyrostick_safety_tick(&t,1700,true,false);
    assert(gyrostick_safety_allowed(&t));
    gyrostick_safety_tick(&t,600100,true,false);
    assert(t.expired && !gyrostick_safety_allowed(&t));
    gyrostick_safety_tick(&t,600500,true,false);
    assert(!gyrostick_safety_allowed(&t));
    GyroStickSafety u={0};
    gyrostick_safety_tick(&u,0,true,true); // kill priority
    gyrostick_safety_tick(&u,1500,true,true);
    assert(u.killed && !gyrostick_safety_allowed(&u));
    puts("PASS safety: activation hold, physical kill, latch, hard 10-min deadline, priority");
}
