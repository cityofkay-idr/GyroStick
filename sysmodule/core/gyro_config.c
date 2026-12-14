#include "gyro_config.h"
#include <stddef.h>
#include <string.h>

static uint32_t fnv1a(const unsigned char *p,size_t n) {
    uint32_t hash=UINT32_C(2166136261);
    for(size_t i=0;i<n;i++) {hash^=p[i];hash*=UINT32_C(16777619);}
    return hash;
}
uint32_t gs_cursor_sensitivity(uint32_t base,uint32_t ratio) {
    uint64_t v=(uint64_t)base*ratio/100u;
    return v<1000u?1000u:v>2000000u?2000000u:(uint32_t)v;
}
// Historical baseline for migration of fields absent from old profiles.
static GyroStickSettings gs_legacy_defaults(void) {
    GyroStickSettings s={0};
    s.magic=GS_CONFIG_MAGIC;s.version=GS_CONFIG_VERSION;s.bytes=sizeof(s);
    s.generation=1;s.active=0;s.source=0;
    // High-gain defaults compensate for titles with slow analog camera curves.
    s.sense_x=220000;s.sense_y=220000;
    s.gyro_speed_curve_pct=100;
    s.lateral_on=0;
    s.lateral_gain=70000;
    s.lateral_deadzone_mg=90;
    s.lateral_axis=0;
    s.lateral_invert=0;
    s.lateral_smoothing_ms=35;
    s.deadzone_mrad=3;s.smoothing_ms=12;s.delay_ms=0;
    s.anti_deadzone=4800;s.anti_deadzone_buffer=250;
    s.deadzone_shape=1;s.orientation_mode=0;s.calibrate_nonce=0;
    s.lateral_y_on=0;s.lateral_axis_y=2;s.lateral_gain_y=70000;
    s.lateral_deadzone_y_mg=90;s.lateral_invert_y=0;
    s.lateral_smoothing_y_ms=35;s.lateral_mode=0;
    s.cross_enabled=0;s.cross_x_to_y=100;s.cross_y_to_x=100;
    s.cursor_enabled=0;s.cursor_button=0;
    s.cursor_gain_x_pct=75;s.cursor_gain_y_pct=75;
    s.cursor_fast_pct=0;s.cursor_anti_deadzone=4800;s.diagnostics_on=0;
    s.stick_gate=800;
    s.stick_gain_pct=100;s.stick_release_ms=0;s.accel_boost=0;
    s.invert_x=0;s.invert_y=1;
    s.target_stick=GS_STICK_RIGHT;
    s.mouse_gain_pct=100;s.mouse_button=0;s.mouse_toggle=0;s.mouse_left_button=1;
    s.auto_calibrate=1;s.cursor_stick_gain_pct=s.stick_gain_pct;s.cursor_shape=s.deadzone_shape;
    s.st_shape=1;s.st_micro_pct=s.gs_micro_pct=s.cursor_st_micro_pct=100;
    s.gs_micro_range=s.cursor_micro_range=20;s.cursor_micro_pct=30;
    s.slow_gain=0;s.slow_transition_deg=10;
    s.cursor_slow_gain=30000;s.cursor_slow_transition_deg=10;
    s.mouse_clutch_button=GS_CLUTCH_LEFT;
    gs_seal_settings(&s);
    return s;
}
GyroStickSettings gs_default_settings(void) {
    GyroStickSettings s=gs_legacy_defaults();
    // Astroneer: user-tested defaults, without changing the motion algorithm.
    s.sense_x=600400;s.sense_y=600400;
    s.gyro_speed_curve_pct=105;
    s.deadzone_mrad=15;s.smoothing_ms=10;
    s.anti_deadzone=9840;s.anti_deadzone_buffer=200;
    s.stick_gate=800;s.stick_gain_pct=120;s.accel_boost=20;
    // X displayed as OFF in the UI; preserve the user's actual old X ON/Y OFF.
    s.invert_x=1;s.invert_y=0;
    s.cursor_enabled=1;s.cursor_button=0;
    s.cursor_gain_x_pct=110;s.cursor_gain_y_pct=70;
    s.cursor_fast_pct=90;s.cursor_anti_deadzone=9800;
    s.cursor_stick_gain_pct=150;s.cursor_shape=1;
    s.mouse_button=1;s.mouse_left_button=0;
    gs_seal_settings(&s);
    return s;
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
       s->sense_x>=1000 && s->sense_x<=2000000 &&
       s->sense_y>=1000 && s->sense_y<=2000000 &&
       s->gyro_speed_curve_pct<=300 &&
       s->lateral_on<=1 && s->lateral_gain<=400000 &&
       s->lateral_deadzone_mg<=400 && s->lateral_axis<=2 &&
       s->lateral_invert<=1 && s->lateral_smoothing_ms<=200 &&
       s->deadzone_mrad<=300 && s->smoothing_ms<=200 && s->delay_ms<=100 &&
       s->anti_deadzone<=32000 && s->anti_deadzone_buffer<=4000 &&
       s->deadzone_shape<=1 && s->orientation_mode<=2 &&
       s->lateral_y_on<=1 && s->lateral_axis_y<=2 &&
       s->lateral_gain_y<=400000 && s->lateral_deadzone_y_mg<=400 &&
       s->lateral_invert_y<=1 && s->lateral_smoothing_y_ms<=200 &&
       s->lateral_mode<=1 && s->cross_enabled<=1 &&
       s->cross_x_to_y<=200 && s->cross_y_to_x<=200 &&
       s->cursor_enabled<=1 && s->cursor_button<=5 &&
       s->cursor_gain_x_pct>=10 && s->cursor_gain_x_pct<=400 &&
       s->cursor_gain_y_pct>=10 && s->cursor_gain_y_pct<=400 &&
       s->cursor_fast_pct<=300 && s->cursor_anti_deadzone<=32000 &&
       s->diagnostics_on<=1 &&
       s->stick_gate>=300 && s->stick_gate<=10300 &&
       s->stick_gain_pct>=50 && s->stick_gain_pct<=250 &&
       s->stick_release_ms<=200 && s->accel_boost<=100 &&
       s->invert_x<=1 && s->invert_y<=1 && s->target_stick<=GS_TARGET_MOUSE &&
       s->mouse_gain_pct>=25 && s->mouse_gain_pct<=GS_MOUSE_GAIN_MAX &&
       s->mouse_button<=GS_MOUSE_BUTTON_OFF && s->mouse_left_button<=GS_MOUSE_BUTTON_OFF &&
       (s->mouse_button==GS_MOUSE_BUTTON_OFF || s->mouse_button!=s->mouse_left_button) && s->mouse_toggle<=1 &&
       s->hud_stick<=1 && s->hud_clock<=1 && s->auto_calibrate<=1 &&
       s->cursor_stick_gain_pct>=50 && s->cursor_stick_gain_pct<=250 && s->cursor_shape<=1 &&
       s->st_anti_deadzone<=32000 && s->st_shape<=1 && s->st_sync<=1 &&
       s->cursor_st_anti_deadzone<=32000 && s->st_micro_pct>=5 && s->st_micro_pct<=100 &&
       s->cursor_st_micro_pct>=5 && s->cursor_st_micro_pct<=100 &&
       s->gs_micro_pct>=5 && s->gs_micro_pct<=100 && s->cursor_micro_pct>=5 && s->cursor_micro_pct<=100 &&
       s->gs_micro_range>=5 && s->gs_micro_range<=60 && s->cursor_micro_range>=5 && s->cursor_micro_range<=60 &&
       s->slow_gain<=2000000 && s->cursor_slow_gain<=2000000 &&
       s->slow_transition_deg>=1 && s->slow_transition_deg<=90 &&
       s->cursor_slow_transition_deg>=1 && s->cursor_slow_transition_deg<=90 &&
       s->mouse_clutch_button<=GS_CLUTCH_OFF &&
       !gs_mouse_clutch_conflict(s->mouse_clutch_button,s->mouse_button) &&
       !gs_mouse_clutch_conflict(s->mouse_clutch_button,s->mouse_left_button) &&
       s->checksum==fnv1a((const unsigned char*)s,offsetof(GyroStickSettings,checksum));
}
// Preserve v4/v5 saved user settings during the v6 format upgrade.
// v4 had 25 data words + checksum (104 bytes); v5 had 29 data words +
// checksum (120 bytes). Appended v6 fields start after the v5 prefix.
bool gs_upgrade_v4_settings(const void *old_data,uint32_t bytes,GyroStickSettings *output) {
    if(!old_data||!output||bytes!=GS_LEGACY_V4_FIELDS*sizeof(uint32_t))return false;
    uint32_t v4[GS_LEGACY_V4_FIELDS];
    memcpy(v4,old_data,sizeof(v4));
    if(v4[0]!=GS_CONFIG_MAGIC || v4[1]!=4 ||
       v4[2]!=sizeof(v4) ||
       v4[GS_LEGACY_V4_FIELDS-1]!=fnv1a((const unsigned char*)v4,sizeof(v4)-4))
        return false;
    GyroStickSettings upgraded=gs_legacy_defaults();
    memcpy(&upgraded,v4,offsetof(GyroStickSettings,anti_deadzone_buffer));
    upgraded.cursor_stick_gain_pct=upgraded.stick_gain_pct;
    upgraded.cursor_shape=upgraded.deadzone_shape;
    upgraded.version=GS_CONFIG_VERSION;
    upgraded.bytes=sizeof(upgraded);
    gs_seal_settings(&upgraded);
    if(!gs_validate_settings(&upgraded))return false;
    *output=upgraded;
    return true;
}
// v5 contained the exact v6 prefix up to the new lateral_y_on word.
// Keep all saved v5 values; only the new translation controls use defaults.
bool gs_upgrade_v5_settings(const void *old_data,uint32_t bytes,GyroStickSettings *output) {
    if(!old_data||!output||bytes!=GS_LEGACY_V5_FIELDS*sizeof(uint32_t))return false;
    uint32_t v5[GS_LEGACY_V5_FIELDS];
    memcpy(v5,old_data,sizeof(v5));
    if(v5[0]!=GS_CONFIG_MAGIC || v5[1]!=5 ||
       v5[2]!=sizeof(v5) ||
       v5[GS_LEGACY_V5_FIELDS-1]!=fnv1a((const unsigned char*)v5,sizeof(v5)-4))
        return false;
    GyroStickSettings upgraded=gs_legacy_defaults();
    // Last v5 data field is calibrate_nonce; its checksum is discarded.
    memcpy(&upgraded,v5,offsetof(GyroStickSettings,lateral_y_on));
    upgraded.cursor_stick_gain_pct=upgraded.stick_gain_pct;
    upgraded.cursor_shape=upgraded.deadzone_shape;
    upgraded.version=GS_CONFIG_VERSION;
    upgraded.bytes=sizeof(upgraded);
    gs_seal_settings(&upgraded);
    if(!gs_validate_settings(&upgraded))return false;
    *output=upgraded;
    return true;
}
// Last v6 data word is lateral_mode. Preserve the entire validated
// configuration and initialize only new cursor and cross-axis controls.
bool gs_upgrade_v6_settings(const void *old_data,uint32_t bytes,GyroStickSettings *output) {
    if(!old_data||!output||bytes!=GS_LEGACY_V6_FIELDS*sizeof(uint32_t))return false;
    uint32_t old[GS_LEGACY_V6_FIELDS];
    memcpy(old,old_data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC || old[1]!=6 ||
       old[2]!=sizeof(old) ||
       old[GS_LEGACY_V6_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4))
        return false;
    GyroStickSettings upgraded=gs_legacy_defaults();
    memcpy(&upgraded,old,offsetof(GyroStickSettings,cross_enabled));
    upgraded.cursor_stick_gain_pct=upgraded.stick_gain_pct;
    upgraded.cursor_shape=upgraded.deadzone_shape;
    upgraded.version=GS_CONFIG_VERSION;
    upgraded.bytes=sizeof(upgraded);
    gs_seal_settings(&upgraded);
    if(!gs_validate_settings(&upgraded))return false;
    *output=upgraded;
    return true;
}
bool gs_upgrade_v7_settings(const void *old_data,uint32_t bytes,GyroStickSettings *output) {
    if(!old_data||!output||bytes!=GS_LEGACY_V7_FIELDS*sizeof(uint32_t))return false;
    uint32_t old[GS_LEGACY_V7_FIELDS];
    memcpy(old,old_data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC || old[1]!=7 || old[2]!=sizeof(old) ||
       old[GS_LEGACY_V7_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4))
        return false;
    GyroStickSettings upgraded=gs_legacy_defaults();
    memcpy(&upgraded,old,offsetof(GyroStickSettings,diagnostics_on));
    upgraded.cursor_stick_gain_pct=upgraded.stick_gain_pct;
    upgraded.cursor_shape=upgraded.deadzone_shape;
    upgraded.version=GS_CONFIG_VERSION;
    upgraded.bytes=sizeof(upgraded);
    gs_seal_settings(&upgraded);
    if(!gs_validate_settings(&upgraded))return false;
    *output=upgraded;
    return true;
}
// v8's final data word is diagnostics_on. Preserve every saved parameter.
bool gs_upgrade_v8_settings(const void *old_data,uint32_t bytes,GyroStickSettings *output) {
    if(!old_data||!output||bytes!=GS_LEGACY_V8_FIELDS*sizeof(uint32_t))return false;
    uint32_t old[GS_LEGACY_V8_FIELDS];
    memcpy(old,old_data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC || old[1]!=8 || old[2]!=sizeof(old) ||
       old[GS_LEGACY_V8_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4))
        return false;
    GyroStickSettings upgraded=gs_legacy_defaults();
    memcpy(&upgraded,old,offsetof(GyroStickSettings,target_stick));
    upgraded.cursor_stick_gain_pct=upgraded.stick_gain_pct;
    upgraded.cursor_shape=upgraded.deadzone_shape;
    upgraded.version=GS_CONFIG_VERSION;
    upgraded.bytes=sizeof(upgraded);
    gs_seal_settings(&upgraded);
    if(!gs_validate_settings(&upgraded))return false;
    *output=upgraded;
    return true;
}
bool gs_upgrade_v9_settings(const void *old_data,uint32_t bytes,GyroStickSettings *output) {
    if(!old_data||!output||bytes!=GS_LEGACY_V9_FIELDS*sizeof(uint32_t))return false;
    uint32_t old[GS_LEGACY_V9_FIELDS];
    memcpy(old,old_data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC || old[1]!=9 || old[2]!=sizeof(old) ||
       old[GS_LEGACY_V9_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4) ||
       old[GS_LEGACY_V9_FIELDS-2]>GS_STICK_LEFT) return false;
    GyroStickSettings upgraded=gs_legacy_defaults();
    memcpy(&upgraded,old,offsetof(GyroStickSettings,mouse_gain_pct));
    upgraded.cursor_stick_gain_pct=upgraded.stick_gain_pct;
    upgraded.cursor_shape=upgraded.deadzone_shape;
    upgraded.version=GS_CONFIG_VERSION;
    upgraded.bytes=sizeof(upgraded);
    gs_seal_settings(&upgraded);
    if(!gs_validate_settings(&upgraded))return false;
    *output=upgraded;
    return true;
}
bool gs_upgrade_v10_settings(const void *data,uint32_t bytes,GyroStickSettings *output) {
    if(!data||!output||bytes!=GS_LEGACY_V10_FIELDS*4)return false;
    uint32_t old[GS_LEGACY_V10_FIELDS];
    memcpy(old,data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC||old[1]!=10||old[2]!=sizeof(old)||
       old[GS_LEGACY_V10_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4))return false;
    GyroStickSettings s=gs_legacy_defaults();
    memcpy(&s,old,offsetof(GyroStickSettings,hud_stick));
    s.version=GS_CONFIG_VERSION;s.bytes=sizeof(s);
    s.cursor_stick_gain_pct=s.stick_gain_pct;s.cursor_shape=s.deadzone_shape;
    if(s.mouse_button>3 || s.mouse_gain_pct<25 || s.mouse_gain_pct>400)return false;
    s.mouse_gain_pct=(s.mouse_gain_pct+1)/3;
    if(s.mouse_gain_pct<25)s.mouse_gain_pct=25;
    s.mouse_left_button=s.mouse_button==1?0:1;
    gs_seal_settings(&s);
    if(!gs_validate_settings(&s))return false;
    *output=s;return true;
}
bool gs_upgrade_v11_settings(const void *data,uint32_t bytes,GyroStickSettings *output) {
    if(!data||!output||bytes!=GS_LEGACY_V11_FIELDS*4)return false;
    uint32_t old[GS_LEGACY_V11_FIELDS];
    memcpy(old,data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC||old[1]!=11||old[2]!=sizeof(old)||
       old[GS_LEGACY_V11_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4))return false;
    GyroStickSettings s=gs_legacy_defaults();
    memcpy(&s,old,offsetof(GyroStickSettings,mouse_left_button));
    if(s.mouse_button>3 || s.mouse_gain_pct<25 || s.mouse_gain_pct>400)return false;
    s.mouse_gain_pct=(s.mouse_gain_pct+1)/3;
    if(s.mouse_gain_pct<25)s.mouse_gain_pct=25;
    s.mouse_left_button=s.mouse_button==1?0:1;
    s.version=GS_CONFIG_VERSION;s.bytes=sizeof(s);
    gs_seal_settings(&s);
    if(!gs_validate_settings(&s))return false;
    *output=s;return true;
}
bool gs_upgrade_v12_settings(const void *data,uint32_t bytes,GyroStickSettings *output) {
    if(!data||!output||bytes!=GS_LEGACY_V12_FIELDS*4)return false;
    uint32_t old[GS_LEGACY_V12_FIELDS];memcpy(old,data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC||old[1]!=12||old[2]!=sizeof(old)||
       old[GS_LEGACY_V12_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4))return false;
    GyroStickSettings s=gs_legacy_defaults();
    memcpy(&s,old,offsetof(GyroStickSettings,st_anti_deadzone));
    if(s.mouse_gain_pct<25||s.mouse_gain_pct>1200)return false;
    s.mouse_gain_pct=(s.mouse_gain_pct+1)/3;
    if(s.mouse_gain_pct<25)s.mouse_gain_pct=25;
    s.version=GS_CONFIG_VERSION;s.bytes=sizeof(s);gs_seal_settings(&s);
    if(!gs_validate_settings(&s))return false;
    *output=s;return true;
}
bool gs_upgrade_v13_settings(const void *data,uint32_t bytes,GyroStickSettings *output) {
    if(!data||!output||bytes!=GS_LEGACY_V13_FIELDS*4)return false;
    uint32_t old[GS_LEGACY_V13_FIELDS];memcpy(old,data,sizeof(old));
    if(old[0]!=GS_CONFIG_MAGIC||old[1]!=13||old[2]!=sizeof(old)||
       old[GS_LEGACY_V13_FIELDS-1]!=fnv1a((const unsigned char*)old,sizeof(old)-4))return false;
    GyroStickSettings s=gs_legacy_defaults();
    memcpy(&s,old,offsetof(GyroStickSettings,slow_gain));
    // The former output-based % curve has no exact physical-speed equivalent.
    s.slow_gain=s.gs_micro_pct==100?0:30000;
    s.cursor_slow_gain=s.cursor_micro_pct==100?0:30000;
    s.version=GS_CONFIG_VERSION;s.bytes=sizeof(s);gs_seal_settings(&s);
    if(!gs_validate_settings(&s))return false;
    *output=s;return true;
}
void gs_effective_settings(const GyroStickSettings *in,bool held,GyroStickSettings *out) {
    *out=*in;out->delay_ms=0;out->cross_enabled=0;
    if(held && in->cursor_enabled) {
        out->sense_x=gs_cursor_sensitivity(in->sense_x,in->cursor_gain_x_pct);
        out->sense_y=gs_cursor_sensitivity(in->sense_y,in->cursor_gain_y_pct);
        out->gyro_speed_curve_pct=in->cursor_fast_pct;out->accel_boost=0;
        out->anti_deadzone=in->cursor_anti_deadzone;out->deadzone_shape=in->cursor_shape;
        out->stick_gain_pct=in->cursor_stick_gain_pct;
        out->gs_micro_pct=in->cursor_micro_pct;out->gs_micro_range=in->cursor_micro_range;
        out->slow_gain=in->cursor_slow_gain;out->slow_transition_deg=in->cursor_slow_transition_deg;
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
void gs_seal_test(GsTestCommand *s) {
    if(s)s->checksum=fnv1a((const unsigned char*)s,offsetof(GsTestCommand,checksum));
}
bool gs_validate_test(const GsTestCommand *s,uint32_t now) {
    return s && s->magic==GS_CONFIG_MAGIC && s->target<=GS_STICK_LEFT && s->value<=32767 &&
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
        s->live_test<=1 && s->live_saturated<=1 && s->live_micro<=100 && s->live_st_micro<=100 &&
        s->live_slow_gain<=2000000 && s->live_slow_transition_deg<=90 && s->live_mouse_clutch<=1 &&
        s->checksum==fnv1a((const unsigned char*)s,offsetof(GyroStickStatus,checksum));
}
