#include "../core/stick_core.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static GyroStickPad original(void) {
    GyroStickPad p={0};
    p.buttons=0xFEDCBA9876543210ULL;
    p.left_x=1245;p.left_y=-3056;
    p.right_x=100;p.right_y=-200;
    p.attributes=0x12345678U;p.sampling_number=7777;
    return p;
}
static void untouched_except_right(GyroStickPad a,GyroStickPad b) {
    assert(a.buttons==b.buttons);
    assert(a.left_x==b.left_x&&a.left_y==b.left_y);
    assert(a.attributes==b.attributes);
    assert(a.sampling_number==b.sampling_number);
}
int main(void) {
    GyroStickConfig c=gyrostick_default_config();
    GyroStickMotion m={.yaw_rads=1.0f,.pitch_rads=-1.0f,.timestamp_ms=1000,.valid=true};
    GyroStickFilter f={0};
    GyroStickPad p=original(),baseline=p;
    assert(!gyrostick_apply(&p,&m,&c,&f,1010));
    assert(!memcmp(&p,&baseline,sizeof p)); // disabled -> exact passthrough

    c.enabled=true;
    assert(gyrostick_apply(&p,&m,&c,&f,1010));
    untouched_except_right(p,baseline);
    assert(p.right_x==6100&&p.right_y==-6200);

    p=original();m.yaw_rads=9999.0f;m.pitch_rads=-9999.0f;
    gyrostick_reset(&f);
    assert(gyrostick_apply(&p,&m,&c,&f,1010));
    assert(p.right_x==32767&&p.right_y==-32767);

    p=original(); baseline=p;
    assert(!gyrostick_apply(&p,&m,&c,&f,1200)); // expired gyro data
    assert(!memcmp(&p,&baseline,sizeof p));

    m.timestamp_ms=1300;m.valid=false;
    assert(!gyrostick_apply(&p,&m,&c,&f,1300));
    assert(!memcmp(&p,&baseline,sizeof p));

    m.valid=true;m.yaw_rads=NAN;
    assert(!gyrostick_apply(&p,&m,&c,&f,1310));
    assert(!memcmp(&p,&baseline,sizeof p));

    m.yaw_rads=0.001f;m.pitch_rads=-0.001f;m.timestamp_ms=1400;
    gyrostick_reset(&f);p=original();
    assert(gyrostick_apply(&p,&m,&c,&f,1400));
    assert(p.right_x==100&&p.right_y==-200); // deadzone

    // Original input is always pristine, even after a derived copy is modified.
    GyroStickPad live=original(),copy=live;
    m.yaw_rads=0.5f;m.pitch_rads=0.2f;
    gyrostick_reset(&f);
    assert(gyrostick_apply(&copy,&m,&c,&f,1410));
    assert(!memcmp(&live,&baseline,sizeof live));
    untouched_except_right(copy,live);

    // Zero physical stick can be overridden instead of added.
    c.combine_physical=false;c.smoothing=1.0f;
    gyrostick_reset(&f);copy=original();
    assert(gyrostick_apply(&copy,&m,&c,&f,1420));
    assert(copy.right_x==3000&&copy.right_y==1200);

    puts("PASS: default disabled, bounds, stale, invalid, deadzone, copy isolation, left/buttons, merge/override");
    return 0;
}
