#ifndef GS_PRECISION_MATH_H
#define GS_PRECISION_MATH_H
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

// Gyro input: Switch HID turns/s; internal stick kernel: rad/s.
// Mouse intentionally retains its former numerical path until separately approved.
#define GS_TAU 6.2831853071795864769f
#define GS_RAD_PER_DEG 0.0174532925199432958f
#define GS_FILTER_MAX 400u
typedef struct {
    float x,y,dt;
} GsFilterPoint;
typedef struct {
    GsFilterPoint history[GS_FILTER_MAX];
    unsigned head,count;
    uint64_t stamp,report_id;
    float x,y;
    bool valid;
} GsRateFilter;
static inline float gs_p_clamp(float x,float lo,float hi) {
    return fminf(hi,fmaxf(lo,x));
}
static inline void gs_p_reset(GsRateFilter *f) { memset(f,0,sizeof(*f)); }
// Adapted from JoyShockMapper GetSmoothedGyro (MIT, Julian Smart),
// commit 980dc52c09fbdfb3378b04a8a1895ea3157c29e1.
// Time-weighted history handles irregular reports; only new reports enter it.
// GyroStick modification: normalized convex blend, intentional reversal guard.
// Small movements averaged; large movements use the immediate component.
static inline void gs_p_filter_report(GsRateFilter *f,uint64_t stamp,uint64_t report_id,float dt,float window,
                              float threshold,float reverse_threshold,float *x,float *y) {
    if(f->valid && report_id==f->report_id){*x=f->x;*y=f->y;return;}
    if(f->valid && (report_id<f->report_id || stamp<f->stamp || stamp-f->stamp>50))gs_p_reset(f);
    if(!isfinite(dt)||dt<=0||dt>0.05f) {gs_p_reset(f);dt=0.005f;}
    dt=fmaxf(dt,0.0005f);
    const float len=hypotf(*x,*y);
    const float immediate=window<=0||threshold<=0?1.0f:
        gs_p_clamp((len-threshold*0.5f)/(threshold*0.5f),0,1);
    const float residual=1-immediate;
    // At high speed bypass averaging and discard old slow movement.
    if(immediate>=1.0f) {
        f->head=f->count=0;
    } else {
        // A deliberate reversal should not inherit opposite-direction history.
        // Do not use this shortcut for sub-threshold noise.
        if(f->valid && len>reverse_threshold && (*x*f->x+*y*f->y)<0)
            f->head=f->count=0;
        GsFilterPoint *point=&f->history[f->head];
        point->x=*x;point->y=*y;point->dt=dt;
        f->head=(f->head+1)%GS_FILTER_MAX;
        if(f->count<GS_FILTER_MAX)++f->count;
        float sum_x=0,sum_y=0,total=0;
        for(unsigned i=0;i<f->count && total<window;i++){
            const GsFilterPoint *p=&f->history[(f->head+GS_FILTER_MAX-1-i)%GS_FILTER_MAX];
            const float w=fminf(p->dt,window-total);
            sum_x+=p->x*w;sum_y+=p->y*w;total+=w;
        }
        // Convex combination of the instantaneous and averaged vectors.
        // Unlike storing an independently weighted residual, this cannot
        // amplify a step above the maximum vector norm in the window.
        if(total>0) {
            *x=*x*immediate+residual*sum_x/total;
            *y=*y*immediate+residual*sum_y/total;
        }
    }
    f->stamp=stamp;f->report_id=report_id;f->valid=true;f->x=*x;f->y=*y;
}
// Compatibility entry for host cases with a unique millisecond stamp.
static inline void gs_p_filter(GsRateFilter *f,uint64_t stamp,float dt,float window,
                               float threshold,float *x,float *y) {
    gs_p_filter_report(f,stamp,stamp,dt,window,threshold,threshold*0.5f,x,y);
}
// Precision stick: continuous radial soft threshold, unit slope beyond it.
// A zero threshold gives a fully linear rate response; use measured noise.
static inline void gs_p_soft_cutoff(float *x,float *y,float cutoff) {
    const float n=hypotf(*x,*y);
    if(n<=cutoff || n<=1e-9f){*x=*y=0;return;}
    const float gain=(n-cutoff)/n;*x*=gain;*y*=gain;
}
// Legacy reference cutoff retained for independent regression comparisons.
static inline void gs_p_cutoff(float *x,float *y,float cutoff,float recovery) {
    const float n=hypotf(*x,*y);
    if(n<=cutoff || n<=1e-9f){*x=*y=0;return;}
    if(recovery>cutoff){
        const float f=gs_p_clamp((n-cutoff)/(recovery-cutoff),0,1);
        *x*=f;*y*=f;
    }
}
// Adapted from pinned GamepadMotionHelpers player/world-space transforms
// (MIT, GamepadMotion.hpp in the generated source). The library returns
// pitch X, negative gravity yaw Y; GyroStick uses screen X=positive gravity
// yaw and screen Y=pitch to preserve the ordinary upright convention.
// Gravity is normalized by its actual vector length, never by a projected
// Y/Z length. No discrete fallback at a particular tilt angle.
static inline void gs_p_orient(float wx,float wy,float wz,float gx,float gy,float gz,
                               unsigned mode,float *x,float *y) {
    *x=wy;*y=wx;
    const float n=hypotf(gx,hypotf(gy,gz));
    if(!mode || !isfinite(n) || n<=0.15f)return;
    gx/=n;gy/=n;gz/=n;
    if(mode==1) {
        const float yaw=gy*wy+gz*wz;
        *x=copysignf(fminf(fabsf(yaw)*1.41f,hypotf(wy,wz)),yaw);
        return;
    }
    *x=gx*wx+gy*wy+gz*wz;
    // Project local pitch axis onto the plane perpendicular to gravity.
    const float px=1-gx*gx,py=-gx*gy,pz=-gx*gz;
    const float plen=hypotf(px,hypotf(py,pz));
    const float side=gs_p_clamp((fmaxf(fabsf(gy),fabsf(gz))-.125f)/.125f,0,1);
    *y=plen>1e-6f?side*(px*wx+py*wy+pz*wz)/plen:0;
}
// Circle (L2) or square (Linf) boundary. Scale the vector as a whole.
// This is an approximation for games with independent per-axis transfer curves,
// not an inverse of an arbitrary game response.
static inline void gs_p_compensate(float *x,float *y,uint32_t ad,uint32_t buffer,uint32_t shape) {
    const float peak=fmaxf(fabsf(*x),fabsf(*y));
    // Do not magnify a command which would round to (0,0) without AD.
    if(ad && peak<0.5f){*x=*y=0;return;}
    // With AD disabled, the inner-zone shape cannot affect saturation.
    const float n=(ad&&shape)?peak:hypotf(*x,*y);
    if(n<=1e-6f){*x=*y=0;return;}
    const float floor=ad?fminf(32600.0f,(float)ad+buffer):0;
    const float mapped=floor+(32767-floor)*gs_p_clamp(n/32767,0,1);
    const float scale=mapped/n;
    *x*=scale;*y*=scale;
}
#endif
