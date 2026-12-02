#include "../core/motion_math.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
int main(void) {
    GyroStickSettings c=gs_default_settings();
    GsMotionMath m={0};
    GsMotion gyro={.timestamp_ms=1000,.wx=0,.wy=0.20f,.wz=0,
                   .ax=0,.ay=0,.az=9.8f,.valid=true};
    int x=0,y=0;
    c.smoothing_ms=0;c.anti_deadzone=0;c.deadzone_mrad=0;gs_seal_settings(&c);
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&c,1000,0,0,&x,&y));
    assert(x==4800 && y==0);
    assert(gs_math_apply(&m,&c,1000,19000,200,&x,&y));
    assert(x==19000 && y==200); // big physical stick wins
    assert(gs_math_apply(&m,&c,1000,100,200,&x,&y));
    assert(x>100 && y==200); // add fine aim
    gyro.timestamp_ms=1010;gyro.wx=.15f;gyro.wy=0;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&c,1010,0,0,&x,&y));
    assert(x==0 && y==-3600); // vertical response
    assert(!gs_math_apply(&m,&c,1200,24,-75,&x,&y));
    assert(x==24 && y==-75); // stale input restores physical stick
    gs_math_reset(&m);
    assert(!gs_math_apply(&m,&c,1500,50,60,&x,&y));
    gyro.timestamp_ms=2000;gyro.wy=0.3f;gyro.wx=0;
    assert(gs_math_push(&m,&gyro));
    c.delay_ms=60;gs_seal_settings(&c);
    assert(!gs_math_apply(&m,&c,2000,0,0,&x,&y));
    assert(gs_math_apply(&m,&c,2060,0,0,&x,&y));
    assert(x==7200);
    gyro.timestamp_ms=2080;gyro.wy=NAN;
    assert(!gs_math_push(&m,&gyro));
    puts("PASS gyro: native yaw/pitch, additive stick, gate, stale, delay, invalid");
}
