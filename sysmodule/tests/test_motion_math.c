/* Current precision core regression; historical ABI tests remain in git history. */
#include "../core/motion_math.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static GyroStickSettings config(void) {
    GyroStickSettings c=gs_default_settings();
    c.sense_x=c.sense_y=10000;c.cursor_sense_x=5000;c.cursor_sense_y=6000;
    c.smoothing_ms=c.deadzone_mrad=0;c.invert_x=c.invert_y=0;
    c.st_sync=0;c.stick_gain_pct=100;c.st_micro_pct=100;
    gs_seal_settings(&c);return c;
}
static void init(GsMotionMath *m) {gs_math_reset(m);m->precision_kernel=true;}
static void sample(GsMotionMath *m,uint64_t t,float wx,float wy,float wz,float ax,float ay,float az) {
    GsMotion v={.timestamp_ms=t,.wx=wx,.wy=wy,.wz=wz,.ax=ax,.ay=ay,.az=az,
        .valid=true,.sensor_dt_s=.005f};
    assert(gs_math_push(m,&v));
}
static void apply(GsMotionMath *m,const GyroStickSettings *c,uint64_t t,int px,int py,int *x,int *y) {
    assert(gs_math_apply(m,c,t,px,py,x,y));assert(abs(*x)<=32767&&abs(*y)<=32767);
}
int main(void) {
    GsMotionMath m;GyroStickSettings c=config();int x,y;
    init(&m);sample(&m,5,.1f,.2f,0,0,0,1);
    apply(&m,&c,5,0,0,&x,&y);assert(x==2000&&y==1000);
    c.invert_x=1;c.invert_y=1;gs_seal_settings(&c);init(&m);
    sample(&m,5,.1f,.2f,0,0,0,1);apply(&m,&c,5,0,0,&x,&y);assert(x==-2000&&y==-1000);
    c=config();c.sense_x=GS_GAIN_MAX;gs_seal_settings(&c);init(&m);
    sample(&m,5,0,1,0,0,0,1);apply(&m,&c,5,0,0,&x,&y);assert(x==32767&&y==0);
    c=config();c.anti_deadzone=10000;c.deadzone_shape=1;gs_seal_settings(&c);init(&m);
    sample(&m,5,.0001f,.3f,0,0,0,1);apply(&m,&c,5,0,0,&x,&y);
    assert(x>10000&&y>0&&y<6);
    sample(&m,10,0,0,0,0,0,1);apply(&m,&c,10,0,0,&x,&y);assert(x==0&&y==0);
    c=config();c.st_sync=1;c.anti_deadzone=10000;c.st_micro_pct=25;
    gs_seal_settings(&c);init(&m);
    int previous=0;
    for(int i=800;i<=32767;i+=100){
        apply(&m,&c,5,i,0,&x,&y);assert(x>=10000&&x>=previous&&y==0);previous=x;
    }
    apply(&m,&c,5,32767,0,&x,&y);assert(x==32767);
    c=config();c.orientation_mode=2;gs_seal_settings(&c);init(&m);
    sample(&m,5,0,0,.2f,0,0,1);apply(&m,&c,5,0,0,&x,&y);assert(x==2000&&y==0);
    c=config();c.lateral_on=c.lateral_y_on=1;c.lateral_axis=0;c.lateral_axis_y=1;
    c.lateral_gain=c.lateral_gain_y=10000;c.lateral_deadzone_mg=c.lateral_deadzone_y_mg=0;
    c.lateral_smoothing_ms=c.lateral_smoothing_y_ms=0;gs_seal_settings(&c);init(&m);
    sample(&m,5,0,0,0,0,0,1);apply(&m,&c,5,0,0,&x,&y);assert(x==0&&y==0);
    sample(&m,10,0,0,0,.2f,.1f,1);apply(&m,&c,10,0,0,&x,&y);assert(x>1500&&y>750);
    apply(&m,&c,10,10000,-1000,&x,&y);assert(x==10000&&y==-1000);
    c.lateral_mode=1;gs_seal_settings(&c);init(&m);
    sample(&m,5,0,0,0,0,0,1);apply(&m,&c,5,0,0,&x,&y);
    sample(&m,10,0,0,0,.2f,.1f,1);apply(&m,&c,10,0,0,&x,&y);
    const int a=x,b=y;apply(&m,&c,11,0,0,&x,&y);assert(x==a&&y==b&&x>0&&y>0);
    GsMotion bad={.timestamp_ms=15,.wy=NAN,.az=1,.valid=true};assert(!gs_math_push(&m,&bad));
    assert(!gs_math_apply(&m,&c,100,12,-3,&x,&y)&&x==12&&y==-3);
    /* Frozen mouse numerical route (raw turns/s, not stick rad/s). */
    c=config();c.target_stick=GS_TARGET_MOUSE;c.sense_x=c.sense_y=1000;
    c.deadzone_mrad=15;gs_seal_settings(&c);gs_math_reset(&m);
    sample(&m,5,0,.1f,0,0,0,1);apply(&m,&c,5,0,0,&x,&y);assert(x==93&&y==0);
    puts("PASS current core: axes, saturation, vector AD, ST, orientation, gestures, invalid input, mouse");
    return 0;
}
