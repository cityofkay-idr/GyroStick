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
    const uint64_t prev_ms=m->latest_ms;
    m->samples[m->next]=*v;
    m->next=(m->next+1)%GS_MOTION_BUFFER;
    if(m->count<GS_MOTION_BUFFER)m->count++;
    // Integrate gyro orientation to predict how gravity rotates in sensor
    // coordinates. Then slowly correct from accelerometer; this separates
    // sideways acceleration from deliberate console tilt much better than
    // a simple accelerometer low-pass (which would mistake turns for strafes).
    // Does not reconstruct true sideways displacement.
    const float acc[3]={v->ax,v->ay,v->az};
    const float magnitude=sqrtf(acc[0]*acc[0]+acc[1]*acc[1]+acc[2]*acc[2]);
    if(magnitude>0.15f && magnitude<40.0f) {
        if(!m->gravity_valid || !prev_ms ||
           v->timestamp_ms-prev_ms>250) {
            memcpy(m->gravity_ref,acc,sizeof(acc));
            m->gravity_norm=magnitude;
            m->gravity_valid=true;
        } else {
            const float delta=(float)(v->timestamp_ms-prev_ms)/1000.0f;
            const int steps=(int)ceilf(delta/0.02f);
            const float subdt=delta/(float)(steps>0?steps:1);
            for(int n=0;n<steps;n++) {
                const float gx=m->gravity_ref[0],gy=m->gravity_ref[1],
                            gz=m->gravity_ref[2];
                // Reference vector in the device coordinate frame: dg=-w x g.
                m->gravity_ref[0]=gx-subdt*(v->wy*gz-v->wz*gy);
                m->gravity_ref[1]=gy-subdt*(v->wz*gx-v->wx*gz);
                m->gravity_ref[2]=gz-subdt*(v->wx*gy-v->wy*gx);
            }
            const float correction=clamp(delta/1.8f,0.0f,0.12f);
            for(unsigned i=0;i<3;i++)
                m->gravity_ref[i]+=(acc[i]-m->gravity_ref[i])*correction;
            // Keep the reference at ~1g, not at the transient impact norm.
            const float norm=sqrtf(
                m->gravity_ref[0]*m->gravity_ref[0]+
                m->gravity_ref[1]*m->gravity_ref[1]+
                m->gravity_ref[2]*m->gravity_ref[2]);
            if(norm>0.15f) {
                const float factor=m->gravity_norm/norm;
                for(unsigned i=0;i<3;i++)
                    m->gravity_ref[i]*=factor;
            }
            const float gravity_alpha=clamp(delta/3.0f,0.0f,0.03f);
            m->gravity_norm+=(magnitude-m->gravity_norm)*gravity_alpha;
        }
    }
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
            m->lateral_filtered=0;
            m->lateral_last_calc_ms=0;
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
        m->lateral_filtered=0;
        m->lateral_last_calc_ms=0;
    }
    // After the stick is released, only gyroscope commands the output.
    // Tiny stick noise below takeover threshold is intentionally ignored.
    if(!m->count || now<m->latest_ms || now-m->latest_ms>120) {
        m->mode=0;
        m->filtering=false;
        m->smoothed_x=m->smoothed_y=0;
        m->lateral_filtered=0;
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
        m->lateral_filtered=0;
        return false;
    }
    // Gyro rates in rad/s. Accelerometer is measured but not integrated
    // into cursor movement: linear acceleration integration would drift.
    // Preserve very slow rotation. A tiny input should be rejected by ONE
    // configurable sensor noise gate only, never attenuated a second time
    // by the output anti-deadzone mapping.
    float x=sample->wy*(config->invert_x?-1.0f:1.0f);
    float y=sample->wx*(config->invert_y?-1.0f:1.0f);
    const float mag=hypotf(x,y);
    const float dead=(float)config->deadzone_mrad/1000.0f;
    // Sensor threshold in rad/s. The output game threshold is separate.
    if(mag<=dead || mag<=0.000001f) {
        x=y=0;
    } else {
        // Only half of the noise gate is deducted after recognition. The old
        // code deducted the whole threshold and lost sub-degree aim again.
        const float scale=(mag-0.5f*dead)/mag;
        x*=scale;
        y*=scale;
    }

    float boost=1.0f;
    if(m->previous_sample_ms && sample->timestamp_ms>m->previous_sample_ms) {
        const float dt=(float)(sample->timestamp_ms-m->previous_sample_ms)/1000.0f;
        if(dt>0.004f && dt<0.25f) {
            const float da=hypotf(x-m->previous_x,y-m->previous_y)/dt;
            boost+=((float)config->accel_boost/100.0f)*clamp(da/12.0f,0.0f,1.0f);
        }
    }
    m->previous_x=x;
    m->previous_y=y;
    m->previous_sample_ms=sample->timestamp_ms;

    const float angular_speed=hypotf(sample->wx,sample->wy);
    const float fast=clamp((angular_speed-0.10f)/0.75f,0.0f,1.50f);
    boost*=1.0f+((float)config->gyro_speed_curve_pct/100.0f)*fast;
    const float vx=x*(float)config->sense_x*boost;
    const float vy=y*(float)config->sense_y*boost;
    const float speed=hypotf(x,y);

    // Adapt smoothing to use much less delay at the speeds needed for
    // pixel-precise aim. At rest, STOP immediately: no EMA afterglow.
    // Output anti-deadzone MUST be applied AFTER filtering, because fading
    // the minimum output itself would put it back inside a game's deadzone.
    if(speed<=0.000001f) {
        m->smoothed_x=m->smoothed_y=0;
        m->filtering=false;
    } else {
        if(!m->filtering || config->smoothing_ms==0) {
            m->smoothed_x=vx;
            m->smoothed_y=vy;
            m->filtering=true;
        } else {
            const uint64_t dt=now>=m->last_calc_ms?now-m->last_calc_ms:0;
            float tau=(float)config->smoothing_ms;
            if(angular_speed<0.05f) tau=minf(tau,8.0f);
            const float alpha=clamp(1.0f-expf(-(float)dt/tau),0.0f,1.0f);
            m->smoothed_x+=(vx-m->smoothed_x)*alpha;
            m->smoothed_y+=(vy-m->smoothed_y)*alpha;
        }
    }
    m->last_calc_ms=now;

    // Radial *output* anti-deadzone. Any true gyro movement above the
    // sensor noise gate starts ABOVE the game's analog-stick deadzone.
    // The slider must be calibrated for each game: set to the minimum
    // value at which a very slow turn reliably moves the camera.
    // Mapping keeps the stick's full-speed limit at 32767 and preserves
    // fine gradation after the game's own deadzone.
    float gyro_out_x=m->smoothed_x;
    float gyro_out_y=m->smoothed_y;
    const float base_mag=hypotf(gyro_out_x,gyro_out_y);
    if(base_mag>0.000001f && config->anti_deadzone>0) {
        const float floor=(float)config->anti_deadzone;
        const float frac=clamp(base_mag/32767.0f,0.0f,1.0f);
        const float mapped=floor+(32767.0f-floor)*frac;
        gyro_out_x*=mapped/base_mag;
        gyro_out_y*=mapped/base_mag;
    }

    // Sideways *translation* acceleration, distinct from angular velocity.
    // Remove the gravity baseline, normalize to g, then apply a deadzone
    // and a leak-free response filter. Constant speed/position cannot
    // be reconstructed from just a 6-axis IMU.
    float sideways=0.0f;
    if(config->lateral_on && config->lateral_gain &&
       m->gravity_valid && m->gravity_norm>0.15f) {
        const unsigned axis=config->lateral_axis;
        const float acc[3]={sample->ax,sample->ay,sample->az};
        float horizontal_g=(acc[axis]-m->gravity_ref[axis])/m->gravity_norm;
        if(config->lateral_invert)horizontal_g=-horizontal_g;
        const float dz=(float)config->lateral_deadzone_mg/1000.0f;
        if(fabsf(horizontal_g)>dz) {
            const float signed_g=copysignf(fabsf(horizontal_g)-dz,horizontal_g);
            const float wanted=signed_g*(float)config->lateral_gain;
            if(config->lateral_smoothing_ms==0 || !m->lateral_last_calc_ms)
                m->lateral_filtered=wanted;
            else {
                const uint64_t dt=now>=m->lateral_last_calc_ms ?
                                  now-m->lateral_last_calc_ms:0;
                const float alpha=clamp(
                    1.0f-expf(-(float)dt/(float)config->lateral_smoothing_ms),
                    0.0f,1.0f);
                m->lateral_filtered+=(wanted-m->lateral_filtered)*alpha;
            }
            sideways=m->lateral_filtered;
            m->lateral_last_calc_ms=now;
        } else {
            m->lateral_filtered=0; // genuinely stable near rest
            m->lateral_last_calc_ms=0;
        }
    } else {
        m->lateral_filtered=0;
        m->lateral_last_calc_ms=0;
    }
    m->mode=3;
    // Gyro mode is exclusive. NEVER add to real stick, even in the deadzone.
    *ox=clamp_stick(gyro_out_x+sideways);
    *oy=clamp_stick(gyro_out_y);
    return true;
}
