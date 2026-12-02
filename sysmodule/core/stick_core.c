#include "stick_core.h"
#include <math.h>
#include <string.h>

static float clampf(float x,float a,float b) {return x<a?a:x>b?b:x;}
static int32_t clampi(float x,int32_t limit) {
    x=clampf(x,-(float)limit,(float)limit);
    return (int32_t)lroundf(x);
}
GyroStickConfig gyrostick_default_config(void) {
    GyroStickConfig c={0};
    c.enabled=false;
    c.sensitivity=6000.0f;
    c.angular_deadzone=0.015f;
    c.smoothing=0.35f;
    c.stick_limit=32767;
    c.max_age_ms=150;
    c.combine_physical=true;
    return c;
}
void gyrostick_reset(GyroStickFilter *f) {if(f) memset(f,0,sizeof(*f));}

bool gyrostick_apply(GyroStickPad *copy,const GyroStickMotion *motion,
    const GyroStickConfig *config,GyroStickFilter *filter,uint64_t now_ms) {
    if(!copy||!config||!filter||!motion) return false;
    if(!config->enabled||!motion->valid||now_ms<motion->timestamp_ms||
       now_ms-motion->timestamp_ms>config->max_age_ms ||
       !isfinite(motion->yaw_rads)||!isfinite(motion->pitch_rads)||
       !isfinite(config->sensitivity)||!isfinite(config->angular_deadzone)||
       !isfinite(config->smoothing)||config->sensitivity<0 ||
       config->angular_deadzone<0 || config->stick_limit<1||
       config->stick_limit>32767 ||config->smoothing<0||config->smoothing>1) {
       gyrostick_reset(filter);
       return false;
    }
    float x=fabsf(motion->yaw_rads)<config->angular_deadzone?0.0f:motion->yaw_rads*config->sensitivity;
    float y=fabsf(motion->pitch_rads)<config->angular_deadzone?0.0f:motion->pitch_rads*config->sensitivity;
    x=clampf(x,-(float)config->stick_limit,(float)config->stick_limit);
    y=clampf(y,-(float)config->stick_limit,(float)config->stick_limit);
    if(!filter->has_filter) {filter->x=x;filter->y=y;filter->has_filter=true;}
    else {
        filter->x+=config->smoothing*(x-filter->x);
        filter->y+=config->smoothing*(y-filter->y);
    }
    float base_x=config->combine_physical?(float)copy->right_x:0.0f;
    float base_y=config->combine_physical?(float)copy->right_y:0.0f;
    copy->right_x=clampi(base_x+filter->x,config->stick_limit);
    copy->right_y=clampi(base_y+filter->y,config->stick_limit);
    return true;
}
