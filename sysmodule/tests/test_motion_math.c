#include "../core/motion_math.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void seal(GyroStickSettings *c) { gs_seal_settings(c); assert(gs_validate_settings(c)); }

int main(void) {
    GyroStickSettings cfg=gs_default_settings();
    GsMotionMath m={0};
    GsMotion gyro={.timestamp_ms=1000,.wx=0.0f,.wy=0.20f,
                   .wz=0.0f,.ax=0,.ay=0,.az=9.8f,.valid=true};
    int x=0,y=0;
    cfg.smoothing_ms=0;
    cfg.anti_deadzone=0;
    cfg.deadzone_mrad=0;
    cfg.stick_release_ms=0;
    seal(&cfg);
    assert(gs_math_push(&m,&gyro));

    // Gyro alone is exclusive, 0.20rad/s * 24000 = 4800.
    assert(gs_math_apply(&m,&cfg,1000,0,0,&x,&y));
    assert(m.mode==3 && x==4800 && y==0);

    // Real stick immediately takes complete control, even while gyro moves.
    assert(gs_math_apply(&m,&cfg,1000,19000,200,&x,&y));
    assert(m.mode==1 && x==19000 && y==200);

    // Move near the threshold: hysteresis keeps physical stick in control.
    assert(gs_math_apply(&m,&cfg,1000,600,0,&x,&y));
    assert(m.mode==1 && x==600 && y==0);

    // Release stick: gyro takes over immediately, WITHOUT adding native noise.
    assert(gs_math_apply(&m,&cfg,1000,100,0,&x,&y));
    assert(m.mode==3 && x==4800 && y==0);

    // Independent physical stick speed; no gyro is added even with high motion.
    cfg.stick_gain_pct=150;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1000,12000,-2000,&x,&y));
    assert(m.mode==1 && x==18000 && y==-3000);

    // Adjust gyro speed independently; physical gain stays unchanged.
    cfg.sense_x=40000;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1000,100,0,&x,&y));
    assert(m.mode==3 && x==8000 && y==0);

    // Small hand tremor below gyro deadzone must not move the cursor.
    cfg.deadzone_mrad=300;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1000,100,30,&x,&y));
    assert(m.mode==3 && x==0 && y==0);

    // Real stick still moves when gyro data stops: independent path.
    gs_math_reset(&m);
    assert(gs_math_apply(&m,&cfg,1200,10000,-1000,&x,&y));
    assert(m.mode==1 && x==15000 && y==-1500);

    // Adjustable release pause is optional, default zero, not forced.
    cfg.stick_release_ms=70;
    cfg.deadzone_mrad=0;
    cfg.stick_gain_pct=100;
    cfg.sense_x=24000;
    seal(&cfg);
    gs_math_reset(&m);
    gyro.timestamp_ms=2000;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,2000,10000,0,&x,&y));
    assert(m.mode==1 && x==10000);
    assert(gs_math_apply(&m,&cfg,2010,0,0,&x,&y));
    assert(m.mode==2 && x==0);
    assert(gs_math_apply(&m,&cfg,2079,0,0,&x,&y));
    assert(m.mode==2 && x==0);
    assert(gs_math_apply(&m,&cfg,2080,0,0,&x,&y));
    assert(m.mode==3 && x==4800);

    // After a stale gyro sample, output returns to native input.
    assert(!gs_math_apply(&m,&cfg,2200,24,-75,&x,&y));
    assert(m.mode==0 && x==24 && y==-75);

    // Delay uses the corresponding older sample and preserves stick priority.
    gs_math_reset(&m);
    cfg.delay_ms=60;
    cfg.stick_release_ms=0;
    seal(&cfg);
    gyro.timestamp_ms=3000;
    gyro.wy=0.3f;
    assert(gs_math_push(&m,&gyro));
    assert(!gs_math_apply(&m,&cfg,3000,0,0,&x,&y));
    assert(gs_math_apply(&m,&cfg,3060,0,0,&x,&y));
    assert(m.mode==3 && x==7200 && y==0);
    assert(gs_math_apply(&m,&cfg,3060,20000,0,&x,&y));
    assert(m.mode==1 && x==20000);

    // No ten-minute timeout: motion still works far into the same session.
    gs_math_reset(&m);
    cfg.delay_ms=0;
    seal(&cfg);
    gyro.timestamp_ms=701000;
    gyro.wy=0.25f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,701000,0,0,&x,&y));
    assert(m.mode==3 && x==6000);

    gyro.timestamp_ms=701010;
    gyro.wy=NAN;
    assert(!gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,701010,0,0,&x,&y));
    assert(x==6000);

    // Deadzone must immediately stop output even with an active EMA filter.
    gs_math_reset(&m);
    cfg.smoothing_ms=40;
    cfg.deadzone_mrad=50;
    seal(&cfg);
    gyro.timestamp_ms=800000;
    gyro.wy=0.3f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,800000,0,0,&x,&y));
    assert(x>0);
    gyro.timestamp_ms=800010;
    gyro.wy=0.01f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,800010,0,0,&x,&y));
    assert(m.mode==3 && x==0 && y==0); // no smoothing tail

    puts("PASS: exclusive stick/gyro, immediate return, speed independence, hysteresis, deadzones, delay, no timer");
    return 0;
}
