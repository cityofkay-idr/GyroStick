#include "gyro_config.h"
#include <stddef.h>

static uint32_t fnv1a(const unsigned char *p,size_t n) {
    uint32_t hash=UINT32_C(2166136261);
    for(size_t i=0;i<n;i++) {hash^=p[i];hash*=UINT32_C(16777619);}
    return hash;
}
GyroStickSettings gs_default_settings(void) {
    GyroStickSettings s={0};
    s.magic=GS_CONFIG_MAGIC;s.version=GS_CONFIG_VERSION;s.bytes=sizeof(s);
    s.generation=1;s.active=0;s.source=0;
    s.sense_x=24000;s.sense_y=24000;
    s.deadzone_mrad=18;s.smoothing_ms=35;s.delay_ms=0;
    s.anti_deadzone=1800;s.stick_gate=800;
    s.stick_gain_pct=100;s.stick_release_ms=70;s.accel_boost=0;
    s.invert_x=0;s.invert_y=1;
    gs_seal_settings(&s);
    return s;
}
void gs_seal_settings(GyroStickSettings *s) {
    if(s)s->checksum=fnv1a((const unsigned char*)s,offsetof(GyroStickSettings,checksum));
}
bool gs_validate_settings(const GyroStickSettings *s) {
    return s && s->magic==GS_CONFIG_MAGIC && s->version==GS_CONFIG_VERSION &&
       s->bytes==sizeof(*s) && s->active<=1 && s->source<=2 &&
       s->sense_x>=100 && s->sense_x<=100000 &&
       s->sense_y>=100 && s->sense_y<=100000 &&
       s->deadzone_mrad<=300 && s->smoothing_ms<=200 && s->delay_ms<=100 &&
       s->anti_deadzone<=8000 && s->stick_gate>=300 && s->stick_gate<=10300 &&
       s->stick_gain_pct>=50 && s->stick_gain_pct<=250 &&
       s->stick_release_ms<=200 && s->accel_boost<=100 &&
       s->invert_x<=1 && s->invert_y<=1 &&
       s->checksum==fnv1a((const unsigned char*)s,offsetof(GyroStickSettings,checksum));
}
void gs_seal_status(GyroStickStatus *s) {
    if(s)s->checksum=fnv1a((const unsigned char*)s,offsetof(GyroStickStatus,checksum));
}
bool gs_validate_status(const GyroStickStatus *s) {
    return s && s->magic==GS_CONFIG_MAGIC && s->version==GS_CONFIG_VERSION &&
        s->active<=1 && s->source_used<=2 && s->fresh<=1 && s->control_mode<=3 &&
        s->checksum==fnv1a((const unsigned char*)s,offsetof(GyroStickStatus,checksum));
}
