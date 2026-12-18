#include "gyro_config.h"
#include <stddef.h>
#include <string.h>

static uint32_t fnv1a(const unsigned char *p,size_t n) {
    uint32_t hash=UINT32_C(2166136261);
    for(size_t i=0;i<n;i++) {hash^=p[i];hash*=UINT32_C(16777619);}
    return hash;
}
// Current schema only. No compatibility conversion.
GyroStickSettings gs_default_settings(void) {
    GyroStickSettings s={0};
    s.magic=GS_CONFIG_MAGIC;s.version=GS_CONFIG_VERSION;s.bytes=sizeof(s);
    s.generation=1;
    // Provisional starting gains in stick units/rad/s; not a tested game preset.
    s.sense_x=s.sense_y=95000;
    s.cursor_sense_x=105000;s.cursor_sense_y=67000;
    s.deadzone_mrad=2;s.smoothing_ms=5;
    // No game-specific compensation or boost until configured.
    s.stick_gate=800;s.stick_gain_pct=100;s.cursor_stick_gain_pct=100;
    s.st_micro_pct=s.cursor_st_micro_pct=100;s.st_sync=1;
    s.invert_x=1;s.cursor_enabled=1;
    s.lateral_gain=s.lateral_gain_y=70000;
    s.lateral_deadzone_mg=s.lateral_deadzone_y_mg=90;
    s.lateral_axis_y=2;s.lateral_smoothing_ms=s.lateral_smoothing_y_ms=35;
    s.target_stick=GS_STICK_RIGHT;
    s.mouse_gain_pct=100;s.mouse_button=1;s.mouse_left_button=0;
    s.mouse_clutch_button=GS_CLUTCH_LEFT;s.auto_calibrate=1;
    gs_seal_settings(&s);return s;
}
void gs_seal_settings(GyroStickSettings *s) {
    if(s)s->checksum=fnv1a((const unsigned char*)s,offsetof(GyroStickSettings,checksum));
}
bool gs_mouse_clutch_conflict(uint32_t clutch,uint32_t click) {
    return (clutch==7&&click==2)||(clutch==8&&click==3);
}
bool gs_validate_settings(const GyroStickSettings *s) {
    return s && s->magic==GS_CONFIG_MAGIC && s->version==GS_CONFIG_VERSION &&
       s->bytes==sizeof(*s) && s->active<=1 && s->source<=2 &&
       s->sense_x>=GS_GAIN_MIN && s->sense_x<=GS_GAIN_MAX &&
       s->sense_y>=GS_GAIN_MIN && s->sense_y<=GS_GAIN_MAX &&
       s->gyro_speed_curve_pct<=300 &&
       s->lateral_on<=1 && s->lateral_gain<=400000 &&
       s->lateral_deadzone_mg<=400 && s->lateral_axis<=2 &&
       s->lateral_invert<=1 && s->lateral_smoothing_ms<=200 &&
       s->deadzone_mrad<=300 && s->smoothing_ms<=200 &&
       s->anti_deadzone<=32000 && s->anti_deadzone_buffer<=4000 &&
       s->deadzone_shape<=1 && s->orientation_mode<=2 &&
       s->lateral_y_on<=1 && s->lateral_axis_y<=2 &&
       s->lateral_gain_y<=400000 && s->lateral_deadzone_y_mg<=400 &&
       s->lateral_invert_y<=1 && s->lateral_smoothing_y_ms<=200 &&
       s->lateral_mode<=1 &&
       s->cursor_enabled<=1 && s->cursor_button<=5 &&
       s->cursor_sense_x>=GS_GAIN_MIN && s->cursor_sense_x<=GS_GAIN_MAX &&
       s->cursor_sense_y>=GS_GAIN_MIN && s->cursor_sense_y<=GS_GAIN_MAX &&
       s->cursor_fast_pct<=300 && s->cursor_anti_deadzone<=32000 &&
       s->diagnostics_on<=1 &&
       s->stick_gate>=300 && s->stick_gate<=10300 &&
       s->stick_gain_pct>=50 && s->stick_gain_pct<=250 &&
       s->accel_boost<=100 &&
       s->invert_x<=1 && s->invert_y<=1 && s->target_stick<=GS_TARGET_MOUSE &&
       s->mouse_gain_pct>=25 && s->mouse_gain_pct<=GS_MOUSE_GAIN_MAX &&
       s->mouse_button<=GS_MOUSE_BUTTON_OFF && s->mouse_left_button<=GS_MOUSE_BUTTON_OFF &&
       (s->mouse_button==GS_MOUSE_BUTTON_OFF || s->mouse_button!=s->mouse_left_button) && s->mouse_toggle<=1 &&
       s->hud_stick<=1 && s->hud_clock<=1 && s->auto_calibrate<=1 &&
       s->cursor_stick_gain_pct>=50 && s->cursor_stick_gain_pct<=250 && s->cursor_shape<=1 &&
       s->st_anti_deadzone<=32000 && s->st_shape<=1 && s->st_sync<=1 &&
       s->cursor_st_anti_deadzone<=32000 && s->st_micro_pct>=5 && s->st_micro_pct<=100 &&
       s->cursor_st_micro_pct>=5 && s->cursor_st_micro_pct<=100 &&
       s->mouse_clutch_button<=GS_CLUTCH_OFF &&
       !gs_mouse_clutch_conflict(s->mouse_clutch_button,s->mouse_button) &&
       !gs_mouse_clutch_conflict(s->mouse_clutch_button,s->mouse_left_button) &&
       s->checksum==fnv1a((const unsigned char*)s,offsetof(GyroStickSettings,checksum));
}
bool gs_motion_settings_changed(const GyroStickSettings *a,const GyroStickSettings *b) {
    // Application preferences, persistence counters and calibration request
    // do not change the numerical response; keep live filter history.
    GyroStickSettings x=*a,y=*b;
    x.generation=y.generation=0;x.checksum=y.checksum=0;
    x.hud_stick=y.hud_stick=0;x.hud_clock=y.hud_clock=0;
    x.diagnostics_on=y.diagnostics_on=0;x.calibrate_nonce=y.calibrate_nonce=0;
    x.auto_calibrate=y.auto_calibrate=0;
    return memcmp(&x,&y,sizeof(x))!=0;
}
void gs_effective_settings(const GyroStickSettings *in,bool held,GyroStickSettings *out) {
    *out=*in;
    if(held && in->cursor_enabled) {
        out->sense_x=in->cursor_sense_x;
        out->sense_y=in->cursor_sense_y;
        out->gyro_speed_curve_pct=in->cursor_fast_pct;out->accel_boost=0;
        out->anti_deadzone=in->cursor_anti_deadzone;out->deadzone_shape=in->cursor_shape;
        out->stick_gain_pct=in->cursor_stick_gain_pct;
        out->st_anti_deadzone=in->cursor_st_anti_deadzone;out->st_micro_pct=in->cursor_st_micro_pct;
    }
    if(out->st_sync){out->st_anti_deadzone=out->anti_deadzone;out->st_shape=out->deadzone_shape;}
    gs_seal_settings(out);
}
uint32_t gs_step_value(uint32_t value,uint32_t step,int direction,uint32_t low,uint32_t high) {
    if(!step)step=1;
    const int64_t v=(int64_t)value+(int64_t)step*(direction<0?-1:direction>0?1:0);
    return v<low?low:v>high?high:(uint32_t)v;
}
uint32_t gs_snap_value(uint32_t offset,uint32_t step,uint32_t low,uint32_t high) {
    if(!step)step=1;
    if(offset>=high-low)return high;
    const uint64_t v=(uint64_t)low+(((uint64_t)offset+step/2)/step)*step;
    return v>high?high:(uint32_t)v;
}
bool gs_test_vector(uint32_t amplitude,uint32_t direction,int32_t *x,int32_t *y) {
    if(!x||!y||amplitude>32767||direction>7)return false;
    static const int8_t dx[8]={1,1,0,-1,-1,-1,0,1},dy[8]={0,1,1,1,0,-1,-1,-1};
    const int32_t r=(int32_t)(direction&1?((uint64_t)amplitude*707107U+500000U)/1000000U:amplitude);
    *x=r*dx[direction];*y=r*dy[direction];return true;
}
void gs_seal_test(GsTestCommand *s) {
    if(s)s->checksum=fnv1a((const unsigned char*)s,offsetof(GsTestCommand,checksum));
}
bool gs_validate_test(const GsTestCommand *s,uint32_t now) {
    return s && s->magic==GS_CONFIG_MAGIC && s->request_id!=0 && s->target<=GS_STICK_LEFT && s->x>=-32767 && s->x<=32767 && s->y>=-32767 && s->y<=32767 &&
        (uint32_t)(now-s->stamp_ms)<=GS_TEST_LEASE_MS &&
        s->checksum==fnv1a((const unsigned char*)s,offsetof(GsTestCommand,checksum));
}
void gs_seal_status(GyroStickStatus *s) {
    if(s)s->checksum=fnv1a((const unsigned char*)s,offsetof(GyroStickStatus,checksum));
}
bool gs_validate_status(const GyroStickStatus *s) {
    return s && s->magic==GS_CONFIG_MAGIC && s->version==GS_STATUS_VERSION &&
        s->active<=1 && s->source_used<=2 && s->fresh<=1 && s->control_mode<=3 &&
        s->calibration_state<=2 && s->gyro_mrad<=40000 &&
        s->virtual_radius<=32767 && s->trace_count<=GS_DIAG_POINTS &&
        s->trace_next<GS_DIAG_POINTS && s->cursor_held<=1 &&
        s->trace_mode<=3 && s->trace_peak_radius<=32767 &&
        s->live_target<=GS_TARGET_MOUSE && s->live_pad<=1 && s->live_sensor<=1 &&
        s->live_key_down<=1 && s->live_mouse_virtual<=1 && s->live_mouse_native<=1 && s->live_mouse_right<=1 &&
        s->live_mouse_activated<=1 && s->live_mouse_left<=1 && s->live_mouse_left_down<=1 &&
        s->live_test<=1 && s->live_saturated<=1 && s->live_st_micro<=100 &&
        s->live_mouse_clutch<=1 &&
        s->checksum==fnv1a((const unsigned char*)s,offsetof(GyroStickStatus,checksum));
}
