#include "../core/gyro_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned fnv1a_test(const unsigned char *data,size_t count) {
    unsigned h=2166136261u;
    for(size_t i=0;i<count;i++){h^=data[i];h*=16777619u;}
    return h;
}
int main(void) {
  GyroStickSettings s=gs_default_settings();
  assert(sizeof(s)==GS_SETTINGS_FIELDS*4);
  assert(gs_validate_settings(&s) && !s.active && s.source==0);
  assert(s.stick_release_ms==0 && s.stick_gain_pct==100 && GS_CONFIG_VERSION==5);
  assert(s.sense_x>100000 && s.lateral_on==0 && s.lateral_gain>0);
  assert(s.deadzone_mrad==3 && s.anti_deadzone==4800 && s.smoothing_ms==12);
  assert(s.anti_deadzone_buffer==250 && s.orientation_mode==0 &&
         s.deadzone_shape==0 && s.calibrate_nonce==0);
  s.anti_deadzone=32000;gs_seal_settings(&s);assert(gs_validate_settings(&s));
  s.anti_deadzone=32001;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.anti_deadzone_buffer=4001;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.deadzone_shape=2;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.orientation_mode=3;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s=gs_default_settings();
  s.lateral_axis=3;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  s=gs_default_settings();
  s.active=1;s.generation++;gs_seal_settings(&s);
  assert(gs_validate_settings(&s));
  unsigned char raw[sizeof(s)];
  memcpy(raw,&s,sizeof(s));
  raw[20]^=1;
  GyroStickSettings corrupted;memcpy(&corrupted,raw,sizeof(s));
  assert(!gs_validate_settings(&corrupted));
  s.deadzone_mrad=301;gs_seal_settings(&s);assert(!gs_validate_settings(&s));
  // Verify migration of a real v4 layout (25 words + original checksum).
  GyroStickSettings saved=gs_default_settings();
  saved.sense_x=358000;
  saved.anti_deadzone=13000;
  saved.invert_x=1;
  saved.generation=42;
  uint32_t legacy[GS_LEGACY_V4_FIELDS]={0};
  memcpy(legacy,&saved,sizeof(legacy)-4);
  legacy[1]=4;
  legacy[2]=sizeof(legacy);
  legacy[GS_LEGACY_V4_FIELDS-1]=fnv1a_test(
      (const unsigned char *)legacy,sizeof(legacy)-4);
  GyroStickSettings upgraded={0};
  assert(gs_upgrade_v4_settings(legacy,sizeof(legacy),&upgraded));
  assert(gs_validate_settings(&upgraded) && upgraded.generation==42);
  assert(upgraded.sense_x==358000 && upgraded.anti_deadzone==13000);
  assert(upgraded.invert_x==1 && upgraded.orientation_mode==0);
  legacy[7]^=1;
  assert(!gs_upgrade_v4_settings(legacy,sizeof(legacy),&upgraded));
  assert(!gs_upgrade_v4_settings(legacy,0,&upgraded));

  GyroStickStatus st={0};
  st.magic=GS_CONFIG_MAGIC;st.version=GS_CONFIG_VERSION;
  gs_seal_status(&st);assert(gs_validate_status(&st));
  st.active=2;gs_seal_status(&st);assert(!gs_validate_status(&st));
  puts("PASS config: defaults, generation, corruption, range, status");
}
