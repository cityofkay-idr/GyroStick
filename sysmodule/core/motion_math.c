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
// Exclusive arbitration: real stick first, gyro only when real stick is centered.
// There is no sum and no proportional cross-fade between the two inputs.
bool gs_math_apply(GsMotionMath *m,const GyroStickSettings *config,
                   uint64_t now,int px,int py,int *ox,int *oy) {
    if(!ox || !oy) return false;
    *ox=px; *oy=py;
    if(!m || !gs_validate_settings(config)) {
        if(m)gs_math_reset(m);
        return false;
    }
    const float physical_mag=hypotf((float)px,(float)py);
    const float engage=(float)config->stick_gate;
    const float release=engage*0.60f; // hysteresis prevents jitter at the border

    if(physical_mag>=engage) {
        m->stick_active=true;
        m->gyro_resume_at_ms=0;
    }
    if(m->stick_active) {
        bool released=false;
        if(physical_mag>release) {
            m->gyro_resume_at_ms=0;
        } else if(config->stick_release_ms==0) {
            released=true; // immediate gyro takeover by default
        } else {
            if(!m->gyro_resume_at_ms)
                m->gyro_resume_at_ms=now;
            if(now>=m->gyro_resume_at_ms &&
               now-m->gyro_resume_at_ms>=config->stick_release_ms)
                released=true;
        }
        if(!released) {
            // Only the original stick operates. Gyro is not calculated or mixed.
            m->mode=physical_mag>release?1U:2U;
            m->filtering=false;
            m->smoothed_x=m->smoothed_y=0;
            m->last_calc_ms=0;
            m->previous_sample_ms=0;
            const float gain=(float)config->stick_gain_pct/100.0f;
            *ox=clamp_stick((float)px*gain);
            *oy=clamp_stick((float)py*gain);
            return true; // physical stick speed works without any gyro stream
        }
        m->stick_active=false;
        m->gyro_resume_at_ms=0;
        m->filtering=false; // no stale velocity / EMA tail from before stick use
        m->last_calc_ms=0;
        m->previous_sample_ms=0;
    }
    // After the stick is released, only gyroscope commands the output.
    // Tiny stick noise below takeover threshold is intentionally ignored.
    if(!m->count || now<m->latest_ms || now-m->latest_ms>120) {
        m->mode=0;
        m->filtering=false;
        m->smoothed_x=m->smoothed_y=0;
        return false; // no gyro: keep native physical input as fail-safe
    }
    const uint64_t target=now>=config->delay_ms?now-config->delay_ms:0;
    const GsMotion *sample=NULL;
    for(unsigned n=0;n<m->count;n++) {
        unsigned idx=(m->next+GS_MOTION_BUFFER-1-n)%GS_MOTION_BUFFER;
        const GsMotion *candidate=&m->samples[idx];
        if(candidate->timestamp_ms<=target) {
            sample=candidate;
            break;
        }
    }
    if(!sample || target-sample->timestamp_ms>120) {
        m->mode=0;
        m->filtering=false;
        m->smoothed_x=m->smoothed_y=0;
        return false;
    }
    // Gyro rates in rad/s. Accelerometer is measured but not integrated
    // into cursor movement: linear acceleration integration would drift.
    float x=sample->wy*(config->invert_x?-1.0f:1.0f);
    float y=sample->wx*(config->invert_y?-1.0f:1.0f);
    float mag=hypotf(x,y);
    const float dead=(float)config->deadzone_mrad/1000.0f;
    if(mag>dead && mag>0.00001f) {
        const float scale=(mag-dead)/mag;
        x*=scale; y*=scale;
    } else {
        x=0; y=0;
    }
    float boost=1.0f;
    if(m->previous_sample_ms && sample->timestamp_ms>m->previous_sample_ms) {
        const float dt=(float)(sample->timestamp_ms-m->previous_sample_ms)/1000.0f;
        if(dt>0.004f && dt<0.25f) {
            const float ang_accel=hypotf(x-m->previous_x,y-m->previous_y)/dt;
            boost+=((float)config->accel_boost/100.0f)*clamp(ang_accel/12.0f,0.0f,1.0f);
        }
    }
    m->previous_x=x;
    m->previous_y=y;
    m->previous_sample_ms=sample->timestamp_ms;

    float vx=x*(float)config->sense_x*boost;
    float vy=y*(float)config->sense_y*boost;
    const float speed=hypotf(x,y);
    // The gyro deadzone must be truly quiet, including immediately after
    // a fast turn. Never allow an EMA tail to move the view at rest.
    if(speed<=0.00001f) {
        m->smoothed_x=0;
        m->smoothed_y=0;
        m->filtering=false;
        m->last_calc_ms=now;
        m->mode=3;
        *ox=0;
        *oy=0;
        return true;
    }
    if(speed>0.00001f) {
        const float ramp=clamp(speed/0.06f,0.0f,1.0f);
        vx+=(x/speed)*(float)config->anti_deadzone*ramp;
        vy+=(y/speed)*(float)config->anti_deadzone*ramp;
    }
    if(!m->filtering || config->smoothing_ms==0) {
        m->smoothed_x=vx; m->smoothed_y=vy;
        m->filtering=true;
    } else {
        const uint64_t dt=now>=m->last_calc_ms?now-m->last_calc_ms:0;
        const float a=clamp(1.0f-expf(-(float)dt/(float)config->smoothing_ms),
                            0.0f,1.0f);
        m->smoothed_x+=(vx-m->smoothed_x)*a;
        m->smoothed_y+=(vy-m->smoothed_y)*a;
    }
    m->last_calc_ms=now;
    m->mode=3;
    // Gyro mode is exclusive. NEVER add to real stick, even in the deadzone.
    *ox=clamp_stick(m->smoothed_x);
    *oy=clamp_stick(m->smoothed_y);
    return true;
}
