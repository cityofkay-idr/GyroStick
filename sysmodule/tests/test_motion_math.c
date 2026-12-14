#include "../core/motion_math.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void seal(GyroStickSettings *c) { gs_seal_settings(c); assert(gs_validate_settings(c)); }

// Preserve the exact baseline for every historical mathematical assertion.
// The user preset is tested independently below.
static GyroStickSettings regression_settings(void) {
    GyroStickSettings c=gs_default_settings();
    c.sense_x=c.sense_y=220000;c.gyro_speed_curve_pct=100;
    c.deadzone_mrad=3;c.smoothing_ms=12;c.anti_deadzone=4800;
    c.anti_deadzone_buffer=250;c.stick_gain_pct=100;c.accel_boost=0;
    c.invert_x=0;c.invert_y=1;c.cursor_enabled=0;
    c.cursor_gain_x_pct=c.cursor_gain_y_pct=75;
    c.cursor_fast_pct=0;c.cursor_anti_deadzone=4800;
    seal(&c);
    return c;
}
int main(void) {
    GyroStickSettings cfg=regression_settings();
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
    cfg=regression_settings();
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

    // Explicitly test the optional circular AD shape; actual gameplay
    // defaults to the independently gated per-axis shape.
    gs_math_reset(&m);
    cfg.deadzone_shape=0;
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

    // Full-range anti-deadzone 32000: a very small gyro signal should
    // escape a very large game stick deadzone, still bounded to 32767.
    gs_math_reset(&m);
    cfg=regression_settings();
    cfg.anti_deadzone=32000;
    cfg.anti_deadzone_buffer=300;
    cfg.deadzone_shape=0;
    cfg.gyro_speed_curve_pct=0;
    cfg.smoothing_ms=0;
    cfg.sense_x=24000;
    cfg.sense_y=24000;
    cfg.deadzone_mrad=0;
    seal(&cfg);
    gyro.timestamp_ms=1400000;
    gyro.wx=0;gyro.wy=0.004f;gyro.wz=0;
    gyro.ax=0;gyro.ay=9.8f;gyro.az=0;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1400000,0,0,&x,&y));
    assert(x>=32300 && x<=32767 && y==0);

    // Explicit zero stays zero even with the largest possible AD margin.
    gyro.timestamp_ms=1400010;gyro.wy=0;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1400010,0,0,&x,&y));
    assert(x==0 && y==0);

    // Per-axis AD avoids a circular assumption for games with separate
    // X/Y stick gates; no Y command if there is no Y gyro signal.
    gs_math_reset(&m);
    cfg.deadzone_shape=1;
    cfg.anti_deadzone=18000;
    cfg.anti_deadzone_buffer=400;
    seal(&cfg);
    gyro.timestamp_ms=1500000;
    gyro.wx=0;gyro.wy=0.004f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1500000,0,0,&x,&y));
    assert(x>=18400 && x<32767 && y==0);
    gyro.timestamp_ms=1500010;gyro.wx=0.004f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1500010,0,0,&x,&y));
    assert(x>=18400 && y<=-18400);

    // Adaptive player-space: yaw can use controller Z rotation when the
    // device lies flat, while original local-space mapping cannot.
    gs_math_reset(&m);
    cfg.deadzone_shape=0;
    cfg.anti_deadzone=0;
    cfg.anti_deadzone_buffer=0;
    cfg.orientation_mode=1;
    cfg.sense_x=24000;cfg.sense_y=24000;
    seal(&cfg);
    gyro.timestamp_ms=1600000;
    gyro.wx=0;gyro.wy=0;gyro.wz=0.20f;
    gyro.ax=0;gyro.ay=0;gyro.az=9.8f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1600000,0,0,&x,&y));
    assert(x>=4700 && x<=4900 && y==0);
    cfg.orientation_mode=2;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1600000,0,0,&x,&y));
    assert(x>=4700 && x<=4900 && y==0);
    cfg.orientation_mode=0;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,1600000,0,0,&x,&y));
    assert(x==0 && y==0);
    // Upright device: adaptive uses original local Y gyro axis.
    gs_math_reset(&m);
    cfg.orientation_mode=1;
    seal(&cfg);
    gyro.timestamp_ms=1610000;
    gyro.wy=0.20f;gyro.wz=0;
    gyro.ay=9.8f;gyro.az=0;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1610000,0,0,&x,&y));
    assert(x>=4700 && x<=4900 && y==0);

    // Manual calibration samples must be stable; movement resets collection.
    gs_math_reset(&m);
    cfg.orientation_mode=0;
    cfg.deadzone_mrad=0;
    cfg.sense_x=220000;
    seal(&cfg);
    gs_math_request_calibration(&m);
    assert(m.calibration_state==1);
    for(unsigned i=0;i<17;i++) {
        gyro.timestamp_ms=1700000+i*10;
        gyro.wy=0.006f;gyro.wx=0.001f;gyro.wz=0.002f;
        gyro.ay=9.8f;gyro.az=0;
        assert(gs_math_push(&m,&gyro));
        assert(gs_math_apply(&m,&cfg,gyro.timestamp_ms,0,0,&x,&y));
        assert(x==0 && y==0);
    }
    gyro.timestamp_ms+=10;
    gyro.wy=0.15f; // not stationary: restart bias estimate
    assert(gs_math_push(&m,&gyro));
    assert(m.calibration_samples==0 && m.calibration_state==1);
    for(unsigned i=0;i<40;i++) {
        gyro.timestamp_ms=1710000+i*10;
        gyro.wy=0.006f;gyro.wx=0.001f;gyro.wz=0.002f;
        assert(gs_math_push(&m,&gyro));
    }
    assert(m.calibration_state==2);
    assert(fabsf(m.gyro_bias[1]-0.006f)<0.00001f);
    assert(gs_math_apply(&m,&cfg,1710390,0,0,&x,&y));
    assert(x==0 && y==0); // detected sensor bias is removed
    gyro.timestamp_ms=1710400;gyro.wy=0.016f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,1710400,0,0,&x,&y));
    assert(x>0 && y==0); // actual motion beyond calibrated bias
    gs_math_restart_motion(&m);
    assert(m.calibration_state==2 &&
           fabsf(m.gyro_bias[1]-0.006f)<0.00001f);
    assert(m.count==0 && !m.filtering); // no stale gyro motion

    // v0.10: two independent translations from gravity-compensated linear
    // acceleration, without needing any rotation of the console.
    gs_math_reset(&m);
    cfg=regression_settings();
    cfg.lateral_on=1;
    cfg.lateral_axis=0;       // side to side follows accelerometer X
    cfg.lateral_invert=0;
    cfg.lateral_gain=70000;
    cfg.lateral_deadzone_mg=50;
    cfg.lateral_smoothing_ms=0;
    cfg.lateral_y_on=1;
    cfg.lateral_axis_y=1;     // forward/backward on raw sensor Y
    cfg.lateral_invert_y=0;
    cfg.lateral_gain_y=70000;
    cfg.lateral_deadzone_y_mg=50;
    cfg.lateral_smoothing_y_ms=0;
    cfg.lateral_mode=0;
    cfg.anti_deadzone=0;
    cfg.smoothing_ms=0;
    seal(&cfg);
    GsMotion translation={.timestamp_ms=1800000,.wx=0,.wy=0,.wz=0,
                          .ax=0,.ay=0,.az=9.8f,.valid=true};
    assert(gs_math_push(&m,&translation));
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y==0);
    translation.timestamp_ms=1800010;
    translation.ax=1.96f;translation.ay=1.96f; // simultaneous X and Y hand gesture
    assert(gs_math_push(&m,&translation));
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x>8000 && y>8000);

    // Full priority for the real stick must suppress BOTH translations.
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,15000,-2000,&x,&y));
    assert(x==15000 && y==-2000 && m.mode==1);
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x>8000 && y>8000 && m.mode==3);

    // Y can be used without X. Inversion and noise gate are independent.
    cfg.lateral_on=0;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y>8000);
    cfg.lateral_invert_y=1;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y<(-8000));
    cfg.lateral_deadzone_y_mg=400;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y==0);

    // The SAME game deadzone compensation must work with gesture-only
    // input, not just gyroscope rotation.
    cfg.lateral_deadzone_y_mg=50;
    cfg.lateral_y_on=1;
    cfg.lateral_invert_y=0;
    cfg.anti_deadzone=15000;
    cfg.anti_deadzone_buffer=200;
    cfg.deadzone_shape=0;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y>=15200 && y<32767);

    // Damped velocity gesture accumulates new samples ONCE. It should
    // not integrate twice if the game reads HID several times per sample.
    gs_math_reset(&m);
    cfg.lateral_invert_y=0;
    cfg.lateral_deadzone_y_mg=50;
    cfg.lateral_mode=1;
    seal(&cfg);
    translation.timestamp_ms=1900000;
    translation.ax=0;translation.ay=0;
    assert(gs_math_push(&m,&translation));
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y==0);
    translation.timestamp_ms=1900010;
    translation.ay=1.96f;
    assert(gs_math_push(&m,&translation));
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y>100);
    const int pulse_y=y;
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(y==pulse_y); // no repeated integration for an old sample
    translation.timestamp_ms=1900020;translation.ay=0;
    assert(gs_math_push(&m,&translation));
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y>=0 && y<pulse_y); // short decaying pulse
    cfg.lateral_y_on=0;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,translation.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y==0);

    // Cross-axis correction: constant leakage during horizontal yaw
    // should be removed by a user-calibrated X->Y coefficient.
    gs_math_reset(&m);
    cfg=regression_settings();
    cfg.deadzone_mrad=0;
    cfg.anti_deadzone=0;
    cfg.smoothing_ms=0;
    cfg.gyro_speed_curve_pct=0;
    cfg.sense_x=24000;cfg.sense_y=24000;
    cfg.lateral_on=0;cfg.lateral_y_on=0;
    cfg.orientation_mode=0;
    cfg.invert_x=0;cfg.invert_y=0;
    seal(&cfg);
    gyro.timestamp_ms=2000000;
    gyro.wx=0.02f;gyro.wy=0.20f;gyro.wz=0;
    gyro.ax=0;gyro.ay=0;gyro.az=9.8f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,2000000,0,0,&x,&y));
    assert(x==4800 && y==480); // 10% leakage observed
    cfg.cross_enabled=1;
    cfg.cross_x_to_y=110; // subtract 10% of gyro X from output Y
    cfg.cross_y_to_x=100;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,2000000,0,0,&x,&y));
    assert(x==4800 && y==0);
    // Reverting the checkbox must give the exact original signal.
    cfg.cross_enabled=0;
    seal(&cfg);
    assert(gs_math_apply(&m,&cfg,2000000,0,0,&x,&y));
    assert(x==4800 && y==480);

    // Cursor-specific reduction in gain and zero fast acceleration is
    // represented through a local settings snapshot, as HID does on ZL.
    GyroStickSettings cursor=cfg;
    cursor.sense_x=12000;
    cursor.sense_y=12000;
    cursor.gyro_speed_curve_pct=0;
    cursor.accel_boost=0;
    cursor.anti_deadzone=3600;
    cursor.deadzone_shape=0;
    gs_seal_settings(&cursor);
    assert(gs_validate_settings(&cursor));
    assert(gs_math_apply(&m,&cursor,2000000,0,0,&x,&y));
    assert(x>3500 && x<7000 && y>0);
    // Physical stick still takes full priority during cursor hold.
    assert(gs_math_apply(&m,&cursor,2000000,15000,2000,&x,&y));
    assert(x==15000 && y==2000 && m.mode==1);

    // User's actual Astroneer settings, including old X ON/Y OFF mapping.
    cfg=gs_default_settings();gs_math_reset(&m);
    gyro.timestamp_ms=2100000;gyro.wx=0;gyro.wy=0.010f;gyro.wz=0;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,gyro.timestamp_ms,0,0,&x,&y));
    assert(x==0 && y==0);
    gyro.timestamp_ms+=10;gyro.wy=0.020f;
    assert(gs_math_push(&m,&gyro));
    assert(gs_math_apply(&m,&cfg,gyro.timestamp_ms,0,0,&x,&y));
    assert(x<=-10040 && y==0);
    assert(gs_math_apply(&m,&cfg,gyro.timestamp_ms,10000,-5000,&x,&y));
    assert(m.mode==1 && x==12000 && y==-6000);
    puts("PASS Astroneer math: noise gate, X direction, compensation and physical gain");

    puts("Prepared v0.10 tests: 2-axis acceleration, independent controls, physical stick takeover, velocity impulses and old gyro regressions");
    // Exercise monotonic precision response and shared physical compensation.
    GyroStickSettings precision=gs_default_settings();
    precision.st_sync=1;precision.anti_deadzone=10000;precision.anti_deadzone_buffer=0;
    precision.stick_gain_pct=100;
    precision.st_micro_pct=25;precision.slow_gain=25000;precision.slow_transition_deg=10;
    precision.sense_x=100000;precision.sense_y=100000;precision.smoothing_ms=0;
    precision.gyro_speed_curve_pct=precision.accel_boost=0;
    precision.invert_x=0;precision.invert_y=0;precision.deadzone_mrad=15;seal(&precision);
    GsMotionMath pm={0};int xx,yy,prev=0;
    for(int i=800;i<=32767;i+=50){
        assert(gs_math_apply(&pm,&precision,2000000,i,0,&xx,&yy));
        assert(xx>=10000&&xx>=prev&&xx<=32767&&yy==0);prev=xx;
    }
    assert(gs_math_apply(&pm,&precision,2000000,32767,0,&xx,&yy)&&xx==32767);
    gs_math_reset(&pm);GsMotion small={.timestamp_ms=2000010,.wy=.01501f,.az=1,.valid=true};
    assert(gs_math_push(&pm,&small));assert(gs_math_apply(&pm,&precision,small.timestamp_ms,0,0,&xx,&yy));
    assert(xx>=10000&&xx<=10002&&yy==0);
    prev=xx;
    for(int i=1;i<=100;i++){small.timestamp_ms+=10;small.wy=.015f+i*.003f;
        assert(gs_math_push(&pm,&small));assert(gs_math_apply(&pm,&precision,small.timestamp_ms,0,0,&xx,&yy));
        assert(xx>=prev&&xx<=32767);prev=xx;}
    // Actual angular-rate threshold independent of the normal gain.
    GyroStickSettings slow=gs_default_settings();slow.anti_deadzone=0;slow.anti_deadzone_buffer=0;
    slow.smoothing_ms=slow.deadzone_mrad=slow.gyro_speed_curve_pct=slow.accel_boost=0;
    slow.sense_x=slow.sense_y=100000;slow.slow_gain=10000;slow.slow_transition_deg=10;slow.invert_x=slow.invert_y=0;seal(&slow);
    gs_math_reset(&pm);small.timestamp_ms+=10;small.wy=.01f;
    assert(gs_math_push(&pm,&small)&&gs_math_apply(&pm,&slow,small.timestamp_ms,0,0,&xx,&yy));
    assert(xx>=100&&xx<150);
    slow.slow_gain=30000;seal(&slow);
    int old_x=xx;assert(gs_math_apply(&pm,&slow,small.timestamp_ms,0,0,&xx,&yy)&&xx>old_x);
    small.timestamp_ms+=10;small.wy=.2f;assert(gs_math_push(&pm,&small));
    assert(gs_math_apply(&pm,&slow,small.timestamp_ms,0,0,&xx,&yy)&&xx==20000);
    slow.slow_gain=10000;seal(&slow);
    assert(gs_math_apply(&pm,&slow,small.timestamp_ms,0,0,&xx,&yy)&&xx==20000);
    puts("PASS precision curve: physical speed transition, continuous onset, monotonic response, shared ST compensation, saturation");
    return 0;
}
