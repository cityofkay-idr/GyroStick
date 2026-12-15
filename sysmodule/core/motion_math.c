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
// C1 continuous micro curve, identity above the configured range.
static float micro_curve(float t,uint32_t percent,uint32_t range) {
    const float k=range/100.0f;
    if(percent==100 || t>=k || t<=0)return t;
    const float u=1.0f-t/k;
    return t*(1.0f-(1.0f-percent/100.0f)*u*u);
}
static void shape_micro(float *x,float *y,uint32_t percent,uint32_t range) {
    const float mag=hypotf(*x,*y);
    if(mag>0.000001f && percent!=100) {
        const float t=mag/32767.0f,scale=micro_curve(t,percent,range)/t;
        *x*=scale;*y*=scale;
    }
}
void gs_math_reset(GsMotionMath *m) {if(m) memset(m,0,sizeof(*m));}
void gs_math_restart_motion(GsMotionMath *m) {
    if(!m)return;
    const bool calibrated=m->calibration_state==2;
    const bool precision=m->precision_kernel;
    const float bias[3]={m->gyro_bias[0],m->gyro_bias[1],m->gyro_bias[2]};
    const float yaw_sign=m->yaw_reference_sign;
    const bool yaw_valid=m->yaw_reference_valid;
    gs_math_reset(m);
    m->precision_kernel=precision;
    if(calibrated) {
        for(int k=0;k<3;k++)m->gyro_bias[k]=bias[k];
        m->calibration_state=2;
        m->yaw_reference_sign=yaw_sign;
        m->yaw_reference_valid=yaw_valid;
    }
}
bool gs_math_push(GsMotionMath *m,const GsMotion *v) {
    if(!m||!v||!v->valid||(!isfinite(v->wx))||(!isfinite(v->wy))||
       !isfinite(v->wz)||!isfinite(v->ax)||!isfinite(v->ay)||!isfinite(v->az)||
       fabsf(v->wx)>40||fabsf(v->wy)>40||fabsf(v->wz)>40||
       (m->count && (v->timestamp_ms<m->latest_ms ||
        (m->precision_kernel && v->report_id ?
         v->report_id<=m->samples[(m->next+GS_MOTION_BUFFER-1)%GS_MOTION_BUFFER].report_id :
         v->timestamp_ms==m->latest_ms)))) return false;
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
           v->timestamp_ms-prev_ms>(m->precision_kernel?50U:250U)) {
            memcpy(m->gravity_ref,acc,sizeof(acc));
            m->gravity_norm=magnitude;
            m->gravity_valid=true;
        } else {
            const float delta=m->precision_kernel && v->sensor_dt_s>0 && v->sensor_dt_s<=0.05f?
                v->sensor_dt_s:(float)(v->timestamp_ms-prev_ms)/1000.0f;
            const int steps=(int)ceilf(delta/0.02f);
            const float subdt=delta/(float)(steps>0?steps:1);
            for(int n=0;n<steps;n++) {
                const float gx=m->gravity_ref[0],gy=m->gravity_ref[1],
                            gz=m->gravity_ref[2];
                // Reference vector in the device coordinate frame: dg=-w x g.
                const float wx=v->wx-(m->precision_kernel?m->gyro_bias[0]:0);
                const float wy=v->wy-(m->precision_kernel?m->gyro_bias[1]:0);
                const float wz=v->wz-(m->precision_kernel?m->gyro_bias[2]:0);
                m->gravity_ref[0]=gx-subdt*(wy*gz-wz*gy);
                m->gravity_ref[1]=gy-subdt*(wz*gx-wx*gz);
                m->gravity_ref[2]=gz-subdt*(wx*gy-wy*gx);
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
    // Save linear acceleration against the matching sample timestamp,
    // instead of using the latest gravity estimate for an older delayed frame.
    GsMotion *stored=&m->samples[(m->next+GS_MOTION_BUFFER-1)%GS_MOTION_BUFFER];
    if(m->gravity_valid && m->gravity_norm>0.15f) {
        const float inv=1.0f/m->gravity_norm;
        for(unsigned axis=0;axis<3;axis++)
            stored->linear_g[axis]=(acc[axis]-m->gravity_ref[axis])*inv;
        stored->linear_valid=true;
    } else {
        memset(stored->linear_g,0,sizeof(stored->linear_g));
        stored->linear_valid=false;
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
    // Stick targets always use the normalized precision core; mouse isolated.
    m->precision_kernel=config->target_stick!=GS_TARGET_MOUSE;
    const float physical_mag=hypotf((float)px,(float)py);
    m->last_output_radius=physical_mag;
    m->last_input_mrad=0;
    m->diag_mapped_x=m->diag_mapped_y=m->diag_filtered_x=m->diag_filtered_y=m->diag_cut_x=m->diag_cut_y=0;

    const float engage=(float)config->stick_gate;
    const float release=engage*0.60f; // hysteresis prevents jitter at the border

    const bool owns=gs_stick_owns(m->stick_active,physical_mag,engage);
    if(owns || m->stick_active) {
        if(owns) {
            m->stick_active=true;
            // Only the original stick operates. Gyro is not calculated or mixed.
            m->mode=1;
            if(m->rate_filter.valid)gs_p_reset(&m->rate_filter);
            m->precision_accel=0;
            m->filtering=false;
            m->smoothed_x=m->smoothed_y=0;
            m->last_calc_ms=0;
            m->previous_sample_ms=0;m->previous_report_id=0;
            m->lateral_filtered=0;
            m->lateral_last_calc_ms=0;
            m->lateral_filtered_y=0;
            m->lateral_last_calc_y_ms=0;
            m->lateral_velocity[0]=m->lateral_velocity[1]=0;
            m->lateral_last_sample_ms=0;m->lateral_last_report_id=0;
            const float gain=(float)config->stick_gain_pct/100.0f;
            float sx=(float)px*gain,sy=(float)py*gain;
            const uint32_t ad=config->st_sync?config->anti_deadzone:config->st_anti_deadzone;
            const uint32_t shape=config->st_sync?config->deadzone_shape:config->st_shape;
            if(ad || config->st_micro_pct!=100) {
                // At engage start at the common floor. Hysteresis retains
                // minimum output until release, without any time delay.
                const float mag=hypotf((float)px,(float)py);
                const float t=mag>release?maxf(1.0f/32767.0f,
                    clamp((mag-engage)/(32767.0f-engage),0,1)):0;
                const float scale=mag>0.000001f?t*32767.0f/mag:0;
                sx*=scale;sy*=scale;
                shape_micro(&sx,&sy,config->st_micro_pct,20);
                gs_p_compensate(&sx,&sy,ad,config->anti_deadzone_buffer,shape);
            }
            m->last_pre_x=sx;m->last_pre_y=sy;
            *ox=clamp_stick(sx);*oy=clamp_stick(sy);
            m->last_output_radius=hypotf((float)*ox,(float)*oy);
            return true; // physical stick speed works without any gyro stream
        }
        m->stick_active=false;
        m->filtering=false; // no stale velocity / EMA tail from before stick use
        m->last_calc_ms=0;
        m->previous_sample_ms=0;m->previous_report_id=0;
        m->lateral_filtered=m->lateral_filtered_y=0;
        m->lateral_last_calc_ms=m->lateral_last_calc_y_ms=0;
        m->lateral_velocity[0]=m->lateral_velocity[1]=0;
        m->lateral_last_sample_ms=0;m->lateral_last_report_id=0;
    }
    // After the stick is released, only gyroscope commands the output.
    // Tiny stick noise below takeover threshold is intentionally ignored.
    const uint64_t freshness_ms=m->precision_kernel?50:120;
    if(!m->count || now<m->latest_ms || now-m->latest_ms>freshness_ms) {
        m->mode=0;
        if(m->rate_filter.valid)gs_p_reset(&m->rate_filter);
        m->precision_accel=0;m->previous_report_id=0;m->previous_sample_ms=0;
        m->filtering=false;
        m->smoothed_x=m->smoothed_y=0;
        m->lateral_filtered=m->lateral_filtered_y=0;
        m->lateral_last_calc_ms=m->lateral_last_calc_y_ms=0;
        m->lateral_velocity[0]=m->lateral_velocity[1]=0;
        m->lateral_last_sample_ms=0;m->lateral_last_report_id=0;
        return false; // no gyro: keep native physical input as fail-safe
    }
    // No artificial input delay: newest accepted report.
    const GsMotion *sample=&m->samples[(m->next+GS_MOTION_BUFFER-1)%GS_MOTION_BUFFER];
    // Gyro rates in rad/s. Accelerometer is measured but not integrated
    // into cursor movement: linear acceleration integration would drift.
    // Preserve very slow rotation. A tiny input should be rejected by ONE
    // configurable sensor noise gate only, never attenuated a second time
    // by the output anti-deadzone mapping.
    const float wx=sample->wx-m->gyro_bias[0];
    const float wy=sample->wy-m->gyro_bias[1];
    const float wz=sample->wz-m->gyro_bias[2];
    float horizontal=wy;
    // Adaptive (player-space) and gravity-aligned (world-space) options.
    // Preserve the original local Y->camera-X mapping as mode 0.
    // World gravity resolves yaw/roll according to console posture.
    if(config->orientation_mode && m->gravity_valid &&
       m->gravity_norm>0.15f) {
        const float gy=m->gravity_ref[1]/m->gravity_norm;
        const float gz=m->gravity_ref[2]/m->gravity_norm;
        const float yz=hypotf(gy,gz);
        if(yz>0.20f) {
            if(!m->yaw_reference_valid) {
                const float dominant=fabsf(gy)>fabsf(gz)?gy:gz;
                m->yaw_reference_sign=dominant<0?-1.0f:1.0f;
                m->yaw_reference_valid=true;
            }
            const float world_yaw=(wy*gy+wz*gz)/yz;
            const float magnitude=hypotf(wy,wz);
            horizontal=m->yaw_reference_sign*(config->orientation_mode==1
                ?copysignf(minf(fabsf(world_yaw)*1.8f,magnitude),world_yaw)
                :world_yaw);
        }
    }
    float x=horizontal*(config->invert_x?-1.0f:1.0f);
    float y=wx*(config->invert_y?-1.0f:1.0f);
    if(m->precision_kernel && config->target_stick!=GS_TARGET_MOUSE) {
        // Filter actual angular velocity once per sensor report, before
        // applying the noise threshold, gain or game response.
        m->last_input_mrad=hypotf(x,y)*1000.0f;
        const float dt=sample->sensor_dt_s>0?sample->sensor_dt_s:
            m->previous_sample_ms && sample->timestamp_ms>m->previous_sample_ms?
            (float)(sample->timestamp_ms-m->previous_sample_ms)/1000.0f:0.005f;
        const uint64_t report_id=sample->report_id?sample->report_id:sample->timestamp_ms;
        const float dead=config->deadzone_mrad/1000.0f;
        m->diag_mapped_x=x;m->diag_mapped_y=y;
        gs_p_filter_report(&m->rate_filter,sample->timestamp_ms,report_id,dt,
                    config->smoothing_ms/1000.0f,5.0f*GS_RAD_PER_DEG,dead,&x,&y);
        const float mag=hypotf(x,y);
        m->diag_filtered_x=x;m->diag_filtered_y=y;
        gs_p_soft_cutoff(&x,&y,dead);
        m->diag_cut_x=x;m->diag_cut_y=y;
        if(!m->previous_report_id || report_id!=m->previous_report_id) {
            m->precision_accel=m->previous_report_id && dt>0 && dt<=0.05f?
                gs_p_clamp(hypotf(x-m->previous_x,y-m->previous_y)/(dt*4320.0f*GS_RAD_PER_DEG),0,1):0;
            m->previous_x=x;m->previous_y=y;m->previous_sample_ms=sample->timestamp_ms;
            m->previous_report_id=report_id;
        }
        const float gx=(float)config->sense_x,gy=(float)config->sense_y;
        // Explicit physical breakpoints: zero boost is the linear default.
        const float fast=gs_p_clamp((mag-36.0f*GS_RAD_PER_DEG)/(270.0f*GS_RAD_PER_DEG),0,1.5f);
        const float boost=(1+config->accel_boost/100.0f*m->precision_accel)*
                          (1+config->gyro_speed_curve_pct/100.0f*fast);
        m->smoothed_x=x*gx*boost;m->smoothed_y=y*gy*boost;
        m->filtering=true;m->last_calc_ms=now;
    } else {
        const float mag=hypotf(x,y);
        // Isolated mouse compatibility path: rates are raw turns/s.
        m->last_input_mrad=mag*GS_TAU*1000.0f;
        const float dead=(float)config->deadzone_mrad/1000.0f;
        // Sensor threshold in rad/s. The output game threshold is separate.
        if(mag<=dead || mag<=0.000001f) {
            x=y=0;
        } else {
            const float scale=(mag-0.5f*dead)/mag; // unchanged mouse response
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

        const float angular_speed=hypotf(horizontal,wx);
        const float fast=clamp((angular_speed-0.10f)/0.75f,0.0f,1.50f);
        boost*=1.0f+((float)config->gyro_speed_curve_pct/100.0f)*fast;
        const float gx=(float)config->sense_x,gy=(float)config->sense_y;
        const float vx=x*gx*boost;
        const float vy=y*gy*boost;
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

    }

    // Two independent accelerometer-based translation *gestures*.
    // A 6-axis IMU can detect acceleration and approximate short velocity
    // impulses; it cannot provide accurate absolute position or travel in cm.
    // linear_g[] belongs to the actual chosen sensor sample (supports delay).
    const bool enabled_x=config->lateral_on && config->lateral_gain>0;
    const bool enabled_y=config->lateral_y_on && config->lateral_gain_y>0;
    const bool enabled_any=enabled_x||enabled_y;
    const bool fresh_linear=sample->linear_valid;
    float wanted[2]={0,0};
    float input_g[2]={0,0};
    if(enabled_any && fresh_linear) {
        const unsigned axes[2]={config->lateral_axis,config->lateral_axis_y};
        const unsigned deadzones[2]={config->lateral_deadzone_mg,
                                      config->lateral_deadzone_y_mg};
        const bool inverted[2]={config->lateral_invert!=0,
                                config->lateral_invert_y!=0};
        const bool enabled[2]={enabled_x,enabled_y};
        for(unsigned k=0;k<2;k++) {
            if(!enabled[k])continue;
            const float raw=sample->linear_g[axes[k]]*(inverted[k]?-1.0f:1.0f);
            const float dead=(float)deadzones[k]/1000.0f;
            if(fabsf(raw)>dead)
                input_g[k]=copysignf(fabsf(raw)-dead,raw);
        }

        if(config->lateral_mode==1) {
            // Leaky integration models short hand-translation velocity.
            // Update ONCE per new sensor timestamp, not once per HID tick.
            // Decay stops ongoing drift at rest; never integrate position.
            const uint64_t report=sample->report_id?sample->report_id:sample->timestamp_ms;
            if(m->precision_kernel ? report!=m->lateral_last_report_id :
               sample->timestamp_ms!=m->lateral_last_sample_ms) {
                float dt=0;
                if(m->precision_kernel && m->lateral_last_report_id && sample->sensor_dt_s>0 &&
                   sample->sensor_dt_s<=0.05f)dt=sample->sensor_dt_s;
                else if(m->lateral_last_sample_ms &&
                   sample->timestamp_ms>m->lateral_last_sample_ms) {
                    dt=(float)(sample->timestamp_ms-m->lateral_last_sample_ms)/1000.0f;
                }
                if(dt>0.12f) {
                    // After a sensor gap the old gesture is no longer valid.
                    m->lateral_velocity[0]=m->lateral_velocity[1]=0;
                    dt=0;
                }
                const float decay=expf(-dt/0.18f);
                for(unsigned k=0;k<2;k++){
                    m->lateral_velocity[k]=clamp(
                        m->lateral_velocity[k]*decay+9.80665f*input_g[k]*dt,
                        -1.0f,1.0f);
                    if(fabsf(m->lateral_velocity[k])<0.003f &&
                       fabsf(input_g[k])<0.00001f)
                        m->lateral_velocity[k]=0;
                }
                m->lateral_last_sample_ms=sample->timestamp_ms;
                m->lateral_last_report_id=report;
            }
            wanted[0]=enabled_x?m->lateral_velocity[0]*(float)config->lateral_gain:0;
            wanted[1]=enabled_y?m->lateral_velocity[1]*(float)config->lateral_gain_y:0;
        } else {
            m->lateral_velocity[0]=m->lateral_velocity[1]=0;
            m->lateral_last_sample_ms=0;m->lateral_last_report_id=0;
            wanted[0]=input_g[0]*(float)config->lateral_gain;
            wanted[1]=input_g[1]*(float)config->lateral_gain_y;
        }
    } else {
        m->lateral_velocity[0]=m->lateral_velocity[1]=0;
        m->lateral_last_sample_ms=0;m->lateral_last_report_id=0;
    }

    // Maintain independent noise/smoothing state for X and Y.
    // In acceleration mode, the instant acceleration returns to the quiet
    // region, drop the EMA tail so the cursor never creeps at rest.
    const bool channels[2]={enabled_x,enabled_y};
    const unsigned times[2]={config->lateral_smoothing_ms,
                              config->lateral_smoothing_y_ms};
    float *filtered[2]={&m->lateral_filtered,&m->lateral_filtered_y};
    uint64_t *last[2]={&m->lateral_last_calc_ms,
                        &m->lateral_last_calc_y_ms};
    for(unsigned k=0;k<2;k++) {
        if(!channels[k] || !fresh_linear ||
           (config->lateral_mode==0 && input_g[k]==0)) {
            *filtered[k]=0;
            *last[k]=0;
            continue;
        }
        const uint64_t key=m->precision_kernel?(sample->report_id?sample->report_id:sample->timestamp_ms):now;
        if(times[k]==0 || !*last[k]) {
            *filtered[k]=wanted[k];
        } else if(!m->precision_kernel || key!=*last[k]) {
            const float dt=m->precision_kernel?
                (sample->sensor_dt_s>0&&sample->sensor_dt_s<=0.05f?sample->sensor_dt_s*1000.0f:5.0f):
                (float)(now>=*last[k]?now-*last[k]:0);
            const float alpha=clamp(
                1.0f-expf(-dt/(float)times[k]),0.0f,1.0f);
            *filtered[k]+=(wanted[k]-*filtered[k])*alpha;
        }
        *last[k]=key;
    }
    m->mode=3;
    // First combine gyroscope and gesture movement in the right-stick
    // coordinate plane, then compensate the game deadzone ONCE.
    // Otherwise an accelerometer-only gesture may still be lost inside
    // the game stick deadzone (the previous AD affected gyro only).
    float output_x=m->smoothed_x+m->lateral_filtered;
    float output_y=m->smoothed_y+m->lateral_filtered_y;
    m->last_pre_x=output_x;
    m->last_pre_y=output_y;
    if(m->precision_kernel)gs_p_compensate(&output_x,&output_y,config->anti_deadzone,config->anti_deadzone_buffer,config->deadzone_shape);
    // Gyro/gesture mode is exclusive. Never mix with physical stick.
    *ox=clamp_stick(output_x);
    *oy=clamp_stick(output_y);
    m->last_output_radius=minf(32767.0f,hypotf((float)*ox,(float)*oy));
    return true;
}
