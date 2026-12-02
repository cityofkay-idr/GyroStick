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
    cfg.sense_x=24000;
    cfg.sense_y=24000;
    cfg.gyro_speed_curve_pct=0;
    cfg.lateral_on=0;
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

    // Extra high sensitivity has a safe output ceiling at physical stick range.
    gs_math_reset(&m);
    cfg.smoothing_ms=0; cfg.deadzone_mrad=0;
    cfg.gyro_speed_curve_pct=0;
    cfg.lateral_on=0;
    cfg.sense_x=1000000;
    seal(&cfg);
    gyro.timestamp_ms=900000;
    gyro.wy=0.50f;
    gyro.wx=0;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,900000,0,0,&x,&y));
    assert(x==32767 && y==0);

    // Nonlinear fast-turn gain makes turns quicker without touching stick speed.
    gs_math_reset(&m);
    cfg.sense_x=24000;
    cfg.gyro_speed_curve_pct=200;
    seal(&cfg);
    gyro.timestamp_ms=910000;
    gyro.wy=0.30f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,910000,0,0,&x,&y));
    assert(x>7200 && x<32767); // base 7200, dynamic fast boost

    // Sideways translation: acceleration changes with no angular rotation.
    // Gravity baseline is automatically removed and normalized to g.
    gs_math_reset(&m);
    cfg.gyro_speed_curve_pct=0;
    cfg.lateral_on=1;
    cfg.lateral_axis=0;
    cfg.lateral_invert=0;
    cfg.lateral_gain=70000;
    cfg.lateral_deadzone_mg=50;
    cfg.lateral_smoothing_ms=0;
    seal(&cfg);
    GsMotion lateral={.timestamp_ms=1000000,.wx=0,.wy=0,.wz=0,
                      .ax=0,.ay=0,.az=9.8f,.valid=true};
    assert(gs_math_push(&m,&lateral));
    assert(gs_math_apply(&m,&cfg,1000000,0,0,&x,&y));
    assert(x==0 && y==0);
    lateral.timestamp_ms=1000010;
    lateral.ax=1.96f; // 0.2g sideways push, no console rotation
    assert(gs_math_push(&m,&lateral));
    assert(gs_math_apply(&m,&cfg,1000010,0,0,&x,&y));
    assert(x>8000 && y==0);
    const int lateral_x=x;
    assert(gs_math_apply(&m,&cfg,1000010,12000,300,&x,&y));
    assert(m.mode==1 && x==12000 && y==300); // physical stick ALWAYS wins
    assert(gs_math_apply(&m,&cfg,1000010,0,0,&x,&y));
    assert(m.mode==3 && x==lateral_x && y==0); // immediate handoff

    // Inversion of lateral sense and deadzone independent of gyro deadzone.
    cfg.lateral_invert=1;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1000010,0,0,&x,&y));
    assert(x<0 && y==0);
    cfg.lateral_deadzone_mg=400;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1000010,0,0,&x,&y));
    assert(x==0 && y==0);

    // No accelerometer integration: settling back to gravity gives zero,
    // and a constant position does not indefinitely rotate the camera.
    cfg.lateral_deadzone_mg=50;
    cfg.lateral_invert=0;
    seal(&cfg);
    lateral.timestamp_ms=1000020;
    lateral.ax=0;
    assert(gs_math_push(&m,&lateral));
    assert(gs_math_apply(&m,&cfg,1000020,0,0,&x,&y));
    assert(x==0 && y==0);

    // Separately selectable axis for side movement in detached Joy-Con mode.
    gs_math_reset(&m);
    cfg.lateral_axis=1;
    seal(&cfg);
    lateral.timestamp_ms=1100000;
    lateral.ay=0;
    assert(gs_math_push(&m,&lateral));
    lateral.timestamp_ms=1100010;
    lateral.ay=1.96f;
    assert(gs_math_push(&m,&lateral));
    assert(gs_math_apply(&m,&cfg,1100010,0,0,&x,&y));
    assert(x>8000 && y==0);

    // Pure device rotation changes the gravity vector but must not look
    // like sideways translation. At 1rad/s for 100ms, gravity tilts by 0.1rad.
    gs_math_reset(&m);
    cfg.lateral_axis=0;cfg.lateral_invert=0;
    cfg.lateral_deadzone_mg=50;cfg.lateral_gain=70000;
    cfg.lateral_smoothing_ms=0;
    cfg.sense_x=1000;cfg.sense_y=1000;
    cfg.gyro_speed_curve_pct=0;
    seal(&cfg);
    lateral.timestamp_ms=1200000;
    lateral.wx=0;lateral.wy=0;lateral.wz=0;
    lateral.ax=0;lateral.ay=0;lateral.az=9.8f;
    assert(gs_math_push(&m,&lateral));
    assert(gs_math_apply(&m,&cfg,1200000,0,0,&x,&y));
    lateral.timestamp_ms=1200100;
    lateral.wy=1.0f;
    lateral.ax=-9.8f*sinf(0.1f);
    lateral.az=9.8f*cosf(0.1f);
    assert(gs_math_push(&m,&lateral));
    assert(gs_math_apply(&m,&cfg,1200100,0,0,&x,&y));
    assert(m.mode==3 && x>0 && x<1800);
    assert(fabsf(m.lateral_filtered)<10.0f); // no false sideways nudge

    // v0.8 micro-aim: an extremely slow real turn should not vanish
    // behind either the sensor deadzone or the game's stick deadzone.
    gs_math_reset(&m);
    cfg=gs_default_settings();
    assert(cfg.deadzone_mrad==3 && cfg.anti_deadzone==4800 &&
           cfg.lateral_on==0 && cfg.smoothing_ms==12);
    cfg.sense_x=220000;
    cfg.sense_y=220000;
    seal(&cfg);
    gyro.timestamp_ms=1300000;
    gyro.wx=0;gyro.wy=0.002f; // below default 3 mrad/s noise gate
    gyro.ax=0;gyro.ay=0;gyro.az=9.8f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1300000,0,0,&x,&y));
    assert(x==0 && y==0);
    gyro.timestamp_ms=1300010;
    gyro.wy=0.004f; // 0.229 degrees/second, should be detectable
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1300010,0,0,&x,&y));
    assert(m.mode==3 && x>=4800 && x<6000 && y==0);
    const int micro_output=x;
    gyro.timestamp_ms=1300020;
    gyro.wy=0.009f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1300020,0,0,&x,&y));
    assert(m.mode==3 && x>micro_output && y==0);
    // A small reversal should change direction promptly, not sit in
    // a long smoothing tail after the old direction.
    gyro.timestamp_ms=1300030;
    gyro.wy=-0.009f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1300030,0,0,&x,&y));
    assert(x<0 && y==0);

    // Releasing the console / falling below the sensor gate must stop now.
    gyro.timestamp_ms=1300040;
    gyro.wy=0;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1300040,0,0,&x,&y));
    assert(x==0 && y==0);

    // The anti-deadzone value must be applied after EMA filtering, not
    // multiplied by a tiny angular-speed ramp that returns it below the
    // game's deadzone. With zero output compensation micro output is tiny.
    gs_math_reset(&m);
    cfg.anti_deadzone=0;
    seal(&cfg);
    gyro.timestamp_ms=1310000;
    gyro.wy=0.004f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1310000,0,0,&x,&y));
    assert(x>0 && x<1500);
    cfg.anti_deadzone=12800; // user-selectable for games with large deadzone
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1310000,0,0,&x,&y));
    assert(x>=12800 && x<14000);

    // Both axes use the same radial minimum (not doubled on diagonals).
    gs_math_reset(&m);
    cfg.anti_deadzone=4800;
    cfg.sense_x=220000;cfg.sense_y=220000;
    seal(&cfg);
    gyro.timestamp_ms=1320000;
    gyro.wy=0.004f;gyro.wx=0.004f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1320000,0,0,&x,&y));
    assert(x>0 && y<0);
    const float radial=hypotf((float)x,(float)y);
    assert(radial>=4800.0f && radial<7500.0f);

    // Physical stick exclusivity is preserved even when micro-aim is active.
    assert(gs_math_apply(&m,&cfg,1320000,15000,1000,&x,&y));
    assert(m.mode==1 && x==15000 && y==1000);
    assert(gs_math_apply(&m,&cfg,1320000,0,0,&x,&y));
    assert(m.mode==3 && x>0 && y<0);

    puts("PASS: micro-aim at 0.004rad/s, game anti-deadzone, instant stop, diagonal scaling, exclusive physical stick, older motion tests");
    return 0;
}
