#include "motion_math.h"
#include <math.h>
#include <string.h>
#include <limits.h>

static float minf(float a,float b){return a<b?a:b;}
static float maxf(float a,float b){return a>b?a:b;}
static float clamp(float x,float a,float b){return minf(b,maxf(a,x));}
static int32_t clamp_stick(float v) {
    return (int32_t)lroundf(clamp(v,-32767.0f,32767.0f));
}
void gs_math_reset(GsMotionMath *m) {if(m) memset(m,0,sizeof(*m));}
bool gs_math_push(GsMotionMath *m,const GsMotion *v) {
    if(!m||!v||!v->valid||(!isfinite(v->wx))||(!isfinite(v->wy))||
       !isfinite(v->wz)||!isfinite(v->ax)||!isfinite(v->ay)||!isfinite(v->az)||
       fabsf(v->wx)>40||fabsf(v->wy)>40||fabsf(v->wz)>40||
       (m->count && v->timestamp_ms<=m->latest_ms)) return false;
    m->samples[m->next]=*v;
    m->next=(m->next+1)%GS_MOTION_BUFFER;
    if(m->count<GS_MOTION_BUFFER)m->count++;
    m->latest_ms=v->timestamp_ms;
    return true;
}
bool gs_math_apply(GsMotionMath *m,const GyroStickSettings *config,
                   uint64_t now,int px,int py,int *ox,int *oy) {
    if(!ox||!oy)return false;
    *ox=px;*oy=py;
    if(!m||!gs_validate_settings(config)||!m->count ||
       now<m->latest_ms||now-m->latest_ms>120) {
        if(m) {m->filtering=false;m->smoothed_x=0;m->smoothed_y=0;}
        return false;
    }
    uint64_t target=now>config->delay_ms?now-config->delay_ms:0;
    const GsMotion *s=NULL;
    for(unsigned n=0;n<m->count;n++) {
        unsigned idx=(m->next+GS_MOTION_BUFFER-1-n)%GS_MOTION_BUFFER;
        const GsMotion *candidate=&m->samples[idx];
        if(candidate->timestamp_ms<=target) {s=candidate;break;}
    }
    if(!s||target-s->timestamp_ms>120)return false;
    // In handheld landscape orientation: yaw ~gyro Y, pitch ~gyro X.
    // Inversion can be calibrated using overlay.
    float x=s->wy*(config->invert_x?-1.0f:1.0f);
    float y=s->wx*(config->invert_y?-1.0f:1.0f);
    float mag=sqrtf(x*x+y*y);
    float dead=(float)config->deadzone_mrad/1000.0f;
    if(mag>dead && mag>0.00001f) {
        float rate=mag-dead;
        float scale=rate/mag;
        x*=scale;y*=scale;
    } else x=y=0;
    // Angular acceleration boost: large fast turns can become snappier.
    float boost=1.0f;
    if(m->previous_sample_ms && s->timestamp_ms>m->previous_sample_ms) {
        float dt=(float)(s->timestamp_ms-m->previous_sample_ms)/1000.0f;
        if(dt>0.004f && dt<0.25f) {
            float da=hypotf(x-m->previous_x,y-m->previous_y)/dt;
            boost+=((float)config->accel_boost/100.0f)*clamp(da/12.0f,0.0f,1.0f);
        }
    }
    m->previous_x=x;m->previous_y=y;m->previous_sample_ms=s->timestamp_ms;
    float vx=x*(float)config->sense_x*boost;
    float vy=y*(float)config->sense_y*boost;
    float speed=hypotf(x,y);
    // Anti-deadzone ramps in gradually to pass an in-game controller deadzone.
    float ramp=clamp(speed/0.06f,0.0f,1.0f);
    if(speed>0.00001f) {
        float unit_x=x/speed,unit_y=y/speed;
        vx+=unit_x*(float)config->anti_deadzone*ramp;
        vy+=unit_y*(float)config->anti_deadzone*ramp;
    }
    // The physical stick has priority during big camera turns.
    float stick_mag=hypotf((float)px,(float)py);
    float gate=(float)config->stick_gate;
    float weight=1.0f;
    if(gate>0.0f) {
        const float fade_start=gate*0.65f;
        if(stick_mag>=gate) weight=0.0f;
        else if(stick_mag>fade_start)
            weight=(gate-stick_mag)/(gate-fade_start);
    }
    vx*=weight;vy*=weight;
    if(!m->filtering || config->smoothing_ms==0) {
        m->smoothed_x=vx;m->smoothed_y=vy;m->filtering=true;
    } else {
        uint64_t dt=now>=m->last_calc_ms?now-m->last_calc_ms:0;
        float a=1.0f-expf(-(float)dt/(float)config->smoothing_ms);
        a=clamp(a,0.0f,1.0f);
        m->smoothed_x+=(vx-m->smoothed_x)*a;
        m->smoothed_y+=(vy-m->smoothed_y)*a;
    }
    m->last_calc_ms=now;
    *ox=clamp_stick((float)px+m->smoothed_x);
    *oy=clamp_stick((float)py+m->smoothed_y);
    return true;
}
