/* Host-only integration regression for the actual C core, not a mock.
 * Run only when compilation has been approved. */
#include "../core/motion_math.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static GyroStickSettings config(void) {
    GyroStickSettings c=gs_default_settings();
    c.sense_x=c.sense_y=100000;
    c.smoothing_ms=20;c.deadzone_mrad=0;
    c.anti_deadzone=c.anti_deadzone_buffer=0;
    c.cursor_anti_deadzone=0;
    c.cursor_sense_x=c.cursor_sense_y=50000;
    c.gyro_speed_curve_pct=c.cursor_fast_pct=c.accel_boost=0;
    c.invert_x=c.invert_y=c.orientation_mode=0;
    c.lateral_on=c.lateral_y_on=0;
    c.stick_gain_pct=100;c.cursor_stick_gain_pct=150;
    c.st_sync=0;c.st_anti_deadzone=0;c.st_micro_pct=100;
    c.cursor_st_anti_deadzone=0;c.cursor_st_micro_pct=100;
    c.cursor_enabled=1;
    gs_seal_settings(&c);assert(gs_validate_settings(&c));
    return c;
}
static void init(GsMotionMath *m) {
    gs_math_reset(m);m->precision_kernel=true;
}
static void feed(GsMotionMath *m,uint64_t t,float x,float y,float dt) {
    GsMotion v={.timestamp_ms=t,.wy=x*GS_RAD_PER_DEG,
        .wx=y*GS_RAD_PER_DEG,.az=1,.valid=true,.sensor_dt_s=dt};
    assert(gs_math_push(m,&v));
}
static void apply(GsMotionMath *m,const GyroStickSettings *c,uint64_t t,int px,int py,int *x,int *y) {
    assert(gs_math_apply(m,c,t,px,py,x,y));
    assert(*x>=-32767&&*x<=32767&&*y>=-32767&&*y<=32767);
}
int main(void) {
    GyroStickSettings c=config(),extra;
    GsMotionMath m,other;
    int x,y,u,v;
    init(&m);init(&other);
    /* Filter step: 2.5 -> 4.9 deg/s must not generate >4.9. */
    for(uint64_t t=5;t<=20;t+=5) {
        feed(&m,t,2.5f,0,.005f);apply(&m,&c,t,0,0,&x,&y);
    }
    feed(&m,25,4.9f,0,.005f);apply(&m,&c,25,0,0,&x,&y);
    assert(m.rate_filter.x<=4.9f*GS_RAD_PER_DEG+1e-6f);
    assert(m.rate_filter.x>=2.5f*GS_RAD_PER_DEG-1e-6f);
    /* Repeated calls consume no new history and cannot alter command. */
    const int first=x;const unsigned count=m.rate_filter.count;
    for(uint64_t t=25;t<30;t++) {
        apply(&m,&c,t,0,0,&x,&y);assert(x==first&&y==0&&m.rate_filter.count==count);
    }
    feed(&m,30,-4.9f,0,.005f);apply(&m,&c,30,0,0,&x,&y);assert(x<0&&y==0);
    for(uint64_t t=35;t<=50;t+=5) {
        feed(&m,t,0,0,.005f);apply(&m,&c,t,0,0,&x,&y);
    }
    assert(x==0&&y==0);
    /* Noise, exact zero, and useful rate above corrected physical threshold. */
    c.deadzone_mrad=15;gs_seal_settings(&c);init(&m);
    for(uint64_t t=5;t<=100;t+=5) {
        feed(&m,t,(t/5)%2?.1f:-.1f,.05f,.005f);
        apply(&m,&c,t,0,0,&x,&y);assert(x==0&&y==0);
    }
    for(uint64_t t=105;t<=150;t+=5) {
        feed(&m,t,1.5f,0,.005f);apply(&m,&c,t,0,0,&x,&y);
    }
    assert(x>0&&y==0);
    /* Ordinary and ZL use same filtered input, different gains.
       Toggle twice on the same report; no extra filter sample. */
    c=config();c.smoothing_ms=0;gs_seal_settings(&c);init(&m);
    feed(&m,100,6,0,.005f);apply(&m,&c,100,0,0,&x,&y);
    assert(abs(x-10472)<=1);
    gs_effective_settings(&c,true,&extra);
    apply(&m,&extra,100,0,0,&u,&v);assert(abs(2*u-x)<=2&&v==0);
    apply(&m,&c,100,0,0,&u,&v);assert(u==x&&v==0);
    /* Physical stick preempts gyro in both modes; release recovers without
       adding the residual physical stick. */
    apply(&m,&extra,100,12000,-2000,&u,&v);
    assert(m.mode==1&&u==18000&&v==-3000);
    /* The same predicate guards calibration: entry, hold, exact release. */
    assert(!gs_stick_owns(false,799,800));
    assert(gs_stick_owns(false,800,800));
    assert(gs_stick_owns(true,481,800));
    assert(!gs_stick_owns(true,480,800));
    apply(&m,&extra,100,700,0,&u,&v);
    assert(m.mode==1&&u==1050&&v==0);
    apply(&m,&c,100,480,0,&u,&v);assert(m.mode==3&&u==x&&v==0);
    feed(&m,135,6,0,.035f);apply(&m,&c,135,0,0,&u,&v);assert(m.mode==3&&u==x);
    /* No stale command after a gap: physical input survives. */
    assert(!gs_math_apply(&m,&c,186,11,-7,&u,&v)&&u==11&&v==-7);
    feed(&m,190,0,0,.005f);apply(&m,&c,190,0,0,&u,&v);assert(u==0&&v==0);
    /* No second use of the same hardware report. */
    GsMotion duplicate={.timestamp_ms=190,.wy=1,.az=1,.valid=true};
    assert(!gs_math_push(&m,&duplicate));
    /* Distinct hardware reports can arrive within the same wall millisecond. */
    c=config();c.smoothing_ms=20;gs_seal_settings(&c);init(&m);
    GsMotion same_ms={.timestamp_ms=200,.wy=.01f,.az=1,.valid=true,.sensor_dt_s=.0005f,.report_id=1};
    assert(gs_math_push(&m,&same_ms));apply(&m,&c,200,0,0,&x,&y);
    same_ms.report_id=2;same_ms.wy=.02f;
    assert(gs_math_push(&m,&same_ms));apply(&m,&c,200,0,0,&u,&v);
    assert(m.rate_filter.count==2&&u>x&&v==0);
    assert(!gs_math_push(&m,&same_ms));
    apply(&m,&c,200,0,0,&x,&y);assert(x==u&&m.rate_filter.count==2);
    same_ms.report_id=1;assert(!gs_math_push(&m,&same_ms));
    /* Bias removal and restart retain accepted bias, not stale motion. */
    init(&m);m.gyro_bias[1]=.02f;m.calibration_state=2;
    gs_math_restart_motion(&m);assert(m.precision_kernel&&m.calibration_state==2&&m.count==0);
    GsMotion stationary={.timestamp_ms=200,.wy=.02f,.az=1,.valid=true,.sensor_dt_s=.005f};
    assert(gs_math_push(&m,&stationary));apply(&m,&c,200,0,0,&u,&v);assert(u==0&&v==0);
    /* Frequency of apply() is independent of the sensor report cadence. */
    c=config();init(&m);init(&other);
    for(uint64_t t=5;t<=200;t+=5) {
        const float rate=(float)(t%70)*.06f;
        feed(&m,t,rate,rate*.1f,.005f);feed(&other,t,rate,rate*.1f,.005f);
        apply(&m,&c,t,0,0,&x,&y);
        for(uint64_t j=t;j<t+5;j++)apply(&other,&c,j,0,0,&u,&v);
        assert(u==x&&v==y);
    }
    /* Very slow equal-angle motion with no software noise gate is conserved
       in the stick command (not necessarily in a game's private transfer curve). */
    c=config();c.smoothing_ms=0;c.deadzone_mrad=0;gs_seal_settings(&c);init(&m);
    double left=0,right=0;
    for(uint64_t t=5;t<=5000;t+=5) {
        feed(&m,t,t<=4000?-.5f:2.0f,0,.005f);apply(&m,&c,t,0,0,&x,&y);
        if(t<=4000)left+=x*.005;else right+=x*.005;
    }
    assert(fabs(left+right)<5 && left<-3400 && right>3400);
    /* With 200 ms smoothing, reversal above the actual noise threshold
       must not continue moving in the opposite direction. */
    c=config();c.deadzone_mrad=2;c.smoothing_ms=200;gs_seal_settings(&c);init(&m);
    for(uint64_t t=5;t<=200;t+=5){feed(&m,t,-.5f,0,.005f);apply(&m,&c,t,0,0,&x,&y);}
    assert(x<0);
    feed(&m,205,.5f,0,.005f);apply(&m,&c,205,0,0,&x,&y);assert(x>0&&y==0);
    feed(&m,210,-.5f,0,.005f);apply(&m,&c,210,0,0,&u,&v);assert(u==-x&&v==0);
    /* Continuous unit slope once above the soft threshold. */
    float sx=.003f,sy=0;gs_p_soft_cutoff(&sx,&sy,.002f);assert(fabsf(sx-.001f)<1e-7f);
    sx=.004f;gs_p_soft_cutoff(&sx,&sy,.002f);assert(fabsf(sx-.002f)<1e-7f);
    /* Actual mode selection + math application with nonzero game AD.
       A change to ordinary AD must not silently affect held-button AD. */
    c=config();c.deadzone_mrad=0;c.smoothing_ms=0;
    c.sense_x=c.cursor_sense_x=100000;
    c.st_sync=1;c.anti_deadzone=0;c.cursor_anti_deadzone=13000;
    gs_seal_settings(&c);init(&m);
    GsMotion ad_input={.timestamp_ms=100,.wy=.01f,.az=1,.valid=true,.sensor_dt_s=.005f};
    assert(gs_math_push(&m,&ad_input));
    gs_effective_settings(&c,false,&extra);apply(&m,&extra,100,0,0,&x,&y);assert(x==1000&&y==0);
    gs_effective_settings(&c,true,&extra);apply(&m,&extra,100,0,0,&u,&v);assert(u>=13602&&u<=13604&&v==0);
    const int held_output=u;
    c.anti_deadzone=16000;gs_seal_settings(&c);
    gs_effective_settings(&c,false,&extra);apply(&m,&extra,100,0,0,&x,&y);assert(x>=16511&&x<=16513&&y==0);
    gs_effective_settings(&c,true,&extra);apply(&m,&extra,100,0,0,&u,&v);assert(u==held_output&&v==0);
    c.cursor_anti_deadzone=16000;gs_seal_settings(&c);
    gs_effective_settings(&c,true,&extra);apply(&m,&extra,100,0,0,&u,&v);assert(u==x&&v==0);
    // Physical stick uses the active compensation when synchronized.
    gs_effective_settings(&c,true,&extra);apply(&m,&extra,100,1000,0,&u,&v);assert(u>=16000&&v==0);
    c.st_sync=0;c.cursor_st_anti_deadzone=0;gs_seal_settings(&c);
    gs_effective_settings(&c,true,&extra);apply(&m,&extra,100,1000,0,&u,&v);assert(u==1500&&v==0);
    /* Ownership is independent of the response curve. Changing micro 100 to
       99 or AD 0 to 1 must not silently subtract the takeover threshold. */
    c=config();c.stick_gain_pct=100;c.st_sync=0;c.st_micro_pct=100;
    c.st_anti_deadzone=0;c.anti_deadzone_buffer=0;gs_seal_settings(&c);init(&m);
    apply(&m,&c,100,1000,0,&x,&y);assert(x==1000&&y==0);
    c.st_micro_pct=99;gs_seal_settings(&c);apply(&m,&c,100,1000,0,&u,&v);
    assert(u>=990&&u<=1000&&v==0);
    c.st_micro_pct=100;c.st_anti_deadzone=1;gs_seal_settings(&c);
    apply(&m,&c,100,1000,0,&u,&v);assert(u>=1000&&u<=1001&&v==0);
    c.st_anti_deadzone=13500;gs_seal_settings(&c);
    apply(&m,&c,100,1000,0,&u,&v);assert(u==14088&&v==0);
    puts("PASS physical-stick curve continuity and measured 13500 compensation");
    puts("PASS GS/ZL/ST independent game compensation and mode selection");
    puts("PASS slow equal-angle motion, actual-noise reversal and soft threshold");
    puts("PASS actual C pipeline: filtering, stop, reversal, noise, ZL, ST, stale, bias and tick cadence");
    return 0;
}
